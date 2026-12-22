#include "controller.h"
#include "nand_db.h"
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

    /* Dead / disconnected NAND bus */
    const uint8_t dead_zero[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    ufid_nand_decode(dead_zero, sizeof(dead_zero), &info);
    assert(!info.valid);

    const uint8_t dead_ff[] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    ufid_nand_decode(dead_ff, sizeof(dead_ff), &info);
    assert(!info.valid);
}

static void test_external_tsv_and_fdfdb_json(void) {
    /* 1. TSV loader on shipped data/nand_db.tsv */
    ufid_nand_db_t tsv_db;
    ufid_nand_db_init(&tsv_db);
    int loaded = ufid_nand_db_load_file(&tsv_db, "data/nand_db.tsv");
    assert(loaded >= 40);

    const uint8_t ymtc[] = { 0x9B, 0xC5, 0x58, 0x71, 0x30, 0x00 };
    ufid_nand_info_t info;
    ufid_nand_decode_ex(ymtc, sizeof(ymtc), &tsv_db, &info);
    assert(info.valid);
    assert(strcmp(info.source, "external-db") == 0);
    assert(strstr(info.part_guess, "YMN09TC1B1HC6C") != NULL);
    ufid_nand_db_free(&tsv_db);

    /* 2. iTXTech/fdfdb JSON parser (including fid override & nested fields) */
    const char *sample_fdfdb =
        "{\n"
        "  \"Kioxia\": {\n"
        "    \"TH58LJT0T24BA8C\": {\n"
        "      \"id\": [\"983E99B37AF2\"],\n"
        "      \"l\": \"BiCS4 96L\",\n"
        "      \"c\": \"3D TLC\",\n"
        "      \"t\": [\"SM3281\", \"PS2251-17\"],\n"
        "      \"d\": 4,\n"
        "      \"e\": 2,\n"
        "      \"m\": \"512Gb die\"\n"
        "    },\n"
        "    \"OVERRIDE_TEST\": {\n"
        "      \"id\": [\"112233445566\"],\n"
        "      \"fid\": [\"98AA11223344\"],\n"
        "      \"c\": \"QLC\",\n"
        "      \"l\": \"BiCS5\"\n"
        "    }\n"
        "  }\n"
        "}\n";

    ufid_nand_db_t json_db;
    ufid_nand_db_init(&json_db);
    int jn = ufid_nand_db_parse_fdfdb_json(&json_db, sample_fdfdb, strlen(sample_fdfdb));
    assert(jn == 2);

    const uint8_t bics4[] = { 0x98, 0x3E, 0x99, 0xB3, 0x7A, 0xF2 };
    ufid_nand_decode_ex(bics4, sizeof(bics4), &json_db, &info);
    assert(info.valid);
    assert(strcmp(info.source, "external-db") == 0);
    assert(strcmp(info.manufacturer, "Kioxia") == 0);
    assert(strstr(info.technology, "BiCS4 96L") != NULL);
    assert(strstr(info.density_hint, "4-die") != NULL);
    assert(strcmp(info.part_guess, "TH58LJT0T24BA8C") == 0);

    /* fid must have replaced id */
    const uint8_t old_id[] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };
    assert(ufid_nand_db_lookup(&json_db, old_id, sizeof(old_id)) == NULL);
    const uint8_t fid_id[] = { 0x98, 0xAA, 0x11, 0x22, 0x33, 0x44 };
    const ufid_nand_db_entry_t *e = ufid_nand_db_lookup(&json_db, fid_id, sizeof(fid_id));
    assert(e != NULL && strcmp(e->part_name, "OVERRIDE_TEST") == 0);
    ufid_nand_db_free(&json_db);
}

static void test_phison_and_smi_parsers(void) {
    /* 1. Phison 06 05 vendor info block */
    uint8_t pinfo[512];
    memset(pinfo, 0, sizeof(pinfo));
    pinfo[0x94]  = 1;
    pinfo[0x95]  = 12;
    pinfo[0x96]  = 53;
    pinfo[0x97]  = 19;
    pinfo[0x98]  = 7;
    pinfo[0x99]  = 24;
    pinfo[0x17A] = 0x01;
    pinfo[0x17E] = 0x23;
    pinfo[0x17F] = 0x07;

    char fw[128];
    assert(ufid_phison_parse_info(pinfo, sizeof(pinfo), fw, sizeof(fw)) == 0);
    assert(strstr(fw, "0x2307") != NULL);
    assert(strstr(fw, "1.12.53") != NULL);
    assert(strstr(fw, "2019-07-24") != NULL);

    /* 2. Phison 06 56 flash ID block (slot 0 empty, slot 1 populated with SanDisk BiCS3) */
    uint8_t pfid[512];
    memset(pfid, 0, sizeof(pfid));
    const uint8_t sd_id[6] = { 0x45, 0x3E, 0x98, 0xB3, 0x76, 0x72 };
    memcpy(pfid + 16, sd_id, 6);

    uint8_t out_id[16];
    size_t out_len = 0;
    assert(ufid_phison_parse_flash_id(pfid, sizeof(pfid), out_id, sizeof(out_id), &out_len) == 0);
    assert(out_len == 6 && memcmp(out_id, sd_id, 6) == 0);

    /* 3. SMI F0 06 flash ID block (valid Micron ID at offset 0) */
    uint8_t smi_buf[530];
    memset(smi_buf, 0, sizeof(smi_buf));
    const uint8_t micron_id[6] = { 0x2C, 0xA4, 0x08, 0x32, 0xA1, 0x00 };
    memcpy(smi_buf, micron_id, 6);
    assert(ufid_smi_parse_flash_id(smi_buf, sizeof(smi_buf), out_id, sizeof(out_id), &out_len) == 0);
    assert(out_len == 6 && memcmp(out_id, micron_id, 6) == 0);

    /* 4. SMI silent/dead NAND bus (all 0x00 returns 1) */
    memset(smi_buf, 0x00, sizeof(smi_buf));
    assert(ufid_smi_parse_flash_id(smi_buf, sizeof(smi_buf), out_id, sizeof(out_id), &out_len) == 1);
    assert(out_len == 6 && out_id[0] == 0x00);

    /* 5. Driver registry check */
    assert(ufid_controller_driver_count() >= 2);
    assert(ufid_controller_find_driver("smi") != NULL);
    assert(ufid_controller_find_driver("phison") != NULL);
    assert(ufid_controller_find_driver("nonexistent") == NULL);
}

static void test_scsi_sense_decoder(void) {
    ufid_sense_t sense;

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

    uint8_t desc[8] = { 0x72, 0x03, 0x11, 0x00, 0, 0, 0, 0 };
    ufid_scsi_decode_sense(desc, sizeof(desc), &sense);
    assert(sense.valid);
    assert(sense.sense_key == 0x03);
    assert(strstr(sense.description, "Unrecovered read error") != NULL);
}

static void test_controller_and_rom_mode_diagnosis(void) {
    /* 1. Silicon Motion SM3259AA Mask-ROM */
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
    assert(smi.controller.vendor_probe_supported);
    assert(strcmp(smi.controller.driver_name, "smi") == 0);
    assert(smi.diagnosis.health == UFID_HEALTH_ROM_MODE);

    /* 2. Healthy SanDisk Cruzer Blade */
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
    test_external_tsv_and_fdfdb_json();
    test_phison_and_smi_parsers();
    test_scsi_sense_decoder();
    test_controller_and_rom_mode_diagnosis();
    test_json_escaping();
    printf("All usb-flash-id v%s unit tests passed!\n", UFID_VERSION);
    return 0;
}
