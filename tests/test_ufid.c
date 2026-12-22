#include "controller.h"
#include "nand_id.h"
#include "output.h"
#include "scsi.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_nand_hex_parser(void) {
    uint8_t buf[16];
    int n = ufid_nand_parse_hex("98de94937651", buf, sizeof(buf));
    assert(n == 6);
    assert(buf[0] == 0x98 && buf[1] == 0xDE && buf[5] == 0x51);

    n = ufid_nand_parse_hex("0xEC:DE:D5:7A:58:43", buf, sizeof(buf));
    assert(n == 6);
    assert(buf[0] == 0xEC && buf[2] == 0xD5 && buf[5] == 0x43);

    n = ufid_nand_parse_hex("45 3E 98 B3 76 72", buf, sizeof(buf));
    assert(n == 6);
    assert(buf[0] == 0x45 && buf[1] == 0x3E);

    assert(ufid_nand_parse_hex("zzzz", buf, sizeof(buf)) == -1);
    assert(ufid_nand_parse_hex("98d", buf, sizeof(buf)) == -1);
    assert(ufid_nand_parse_hex("", buf, sizeof(buf)) == -1);
}

static void test_nand_decoder(void) {
    ufid_nand_info_t info;

    /* Known Toshiba/Kioxia MLC */
    const uint8_t toshiba[] = { 0x98, 0xDE, 0x94, 0x93, 0x76, 0x51 };
    ufid_nand_decode(toshiba, sizeof(toshiba), &info);
    assert(info.valid);
    assert(strstr(info.manufacturer, "Toshiba") != NULL);
    assert(strstr(info.part_guess, "TC58NVG6DDKTA00") != NULL);
    assert(strcmp(info.source, "builtin-db") == 0);

    /* Unlisted Micron ID falls back to JEDEC heuristic */
    const uint8_t micron_unknown[] = { 0x2C, 0xAA, 0x08, 0x11, 0x22, 0x33 };
    ufid_nand_decode(micron_unknown, sizeof(micron_unknown), &info);
    assert(info.valid);
    assert(strcmp(info.manufacturer, "Micron") == 0);
    assert(strstr(info.technology, "TLC") != NULL);
    assert(strcmp(info.source, "jedec-heuristic") == 0);

    /* Dead / disconnected NAND bus (all 0x00 and all 0xFF) */
    const uint8_t dead_zero[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    ufid_nand_decode(dead_zero, sizeof(dead_zero), &info);
    assert(!info.valid);

    const uint8_t dead_ff[] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    ufid_nand_decode(dead_ff, sizeof(dead_ff), &info);
    assert(!info.valid);
}

static void test_scsi_sense_decoder(void) {
    ufid_sense_t sense;

    /* Fixed format: Not Ready / Medium Not Present (02/3A/00) */
    uint8_t fixed[18];
    memset(fixed, 0, sizeof(fixed));
    fixed[0]  = 0x70;
    fixed[2]  = 0x02;
    fixed[12] = 0x3A;
    fixed[13] = 0x00;
    ufid_scsi_decode_sense(fixed, sizeof(fixed), &sense);
    assert(sense.valid);
    assert(sense.sense_key == 0x02);
    assert(sense.asc == 0x3A && sense.ascq == 0x00);
    assert(strstr(sense.description, "Medium not present") != NULL);

    /* Descriptor format: Medium Error / Unrecovered Read Error (03/11/00) */
    uint8_t desc[8] = { 0x72, 0x03, 0x11, 0x00, 0, 0, 0, 0 };
    ufid_scsi_decode_sense(desc, sizeof(desc), &sense);
    assert(sense.valid);
    assert(sense.sense_key == 0x03);
    assert(strstr(sense.description, "Unrecovered read error") != NULL);
}

static void test_controller_and_rom_mode_diagnosis(void) {
    /* 1. Silicon Motion SM3259AA Mask-ROM (0 B, missing serial, MEMORY BAR) */
    ufid_device_t smi;
    memset(&smi, 0, sizeof(smi));
    smi.usb.vid = 0x090c;
    smi.usb.pid = 0x3259;
    snprintf(smi.usb.manufacturer, sizeof(smi.usb.manufacturer), "Silicon Motion,Inc.");
    snprintf(smi.usb.product, sizeof(smi.usb.product), "SM3259AA MEMORY BAR");
    smi.block.has_block = true;
    snprintf(smi.block.dev_node, sizeof(smi.block.dev_node), "/dev/sda");
    snprintf(smi.block.scsi_vendor, sizeof(smi.block.scsi_vendor), "SMI");
    snprintf(smi.block.scsi_model, sizeof(smi.block.scsi_model), "USB MEMORY BAR");
    smi.block.size_bytes = 0;
    smi.block.iodone_cnt = 0x60;
    smi.block.ioerr_cnt  = 0x5f;

    ufid_analyze_device(&smi);
    assert(smi.controller.likely_rom_mode);
    assert(smi.diagnosis.health == UFID_HEALTH_ROM_MODE);
    assert(strstr(smi.controller.chip_guess, "SM3259AA") != NULL);

    /* 2. Healthy SanDisk Cruzer Blade (0781:5567, 28.7 GiB) */
    ufid_device_t sd;
    memset(&sd, 0, sizeof(sd));
    sd.usb.vid = 0x0781;
    sd.usb.pid = 0x5567;
    snprintf(sd.usb.manufacturer, sizeof(sd.usb.manufacturer), "SanDisk");
    snprintf(sd.usb.product, sizeof(sd.usb.product), "Cruzer Blade");
    snprintf(sd.usb.serial, sizeof(sd.usb.serial), "4C530000210322211224");
    sd.block.has_block    = true;
    sd.block.size_sectors = 60062500ULL;
    sd.block.size_bytes   = sd.block.size_sectors * 512ULL;
    sd.block.iodone_cnt   = 120;
    sd.block.ioerr_cnt    = 0;

    ufid_analyze_device(&sd);
    assert(!sd.controller.likely_rom_mode);
    assert(sd.diagnosis.health == UFID_HEALTH_OK);
    assert(strstr(sd.controller.vendor_family, "SanDisk") != NULL);

    /* 3. Degraded drive with SCSI timeouts */
    ufid_device_t deg = sd;
    deg.block.iotmo_cnt = 3;
    ufid_analyze_device(&deg);
    assert(deg.diagnosis.health == UFID_HEALTH_DEGRADED);
}

static void test_json_escaping(void) {
    char buf[128];
    FILE *fp = fmemopen(buf, sizeof(buf), "w");
    assert(fp != NULL);
    ufid_json_print_escaped(fp, "a\"b\\c\nd\x01");
    fclose(fp);
    assert(strcmp(buf, "\"a\\\"b\\\\c\\nd\\u0001\"") == 0);
}

int main(void) {
    test_nand_hex_parser();
    test_nand_decoder();
    test_scsi_sense_decoder();
    test_controller_and_rom_mode_diagnosis();
    test_json_escaping();
    printf("All usb-flash-id unit tests passed!\n");
    return 0;
}
