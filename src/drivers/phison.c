#include "controller.h"
#include "nand_id.h"
#include "scsi.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/*
 * Strictly read-only Phison PS2251-xx / PS23xx vendor SCSI probe driver.
 *
 * Documented read-only vendor CDBs (Psychson / DriveCom / veryflashy):
 *   1. 06 05 00 00 00 00 00 00 80 00 00 00  -> Read Vendor Info (512..528 B)
 *   2. 06 56 00 00 00 00 00 00 00 00 00 00  -> Read Flash ID block (512 B)
 *
 * Strictly opens O_RDONLY | O_NONBLOCK and uses SG_DXFER_FROM_DEV only.
 */

static bool phison_match(const ufid_device_t *dev) {
    if (!dev) return false;
    return dev->usb.vid == 0x13fe || dev->usb.vid == 0x0d7d;
}

int ufid_phison_parse_info(const uint8_t *buf, size_t len, char *fw_out, size_t fw_cap) {
    if (!buf || len < 0x180 || !fw_out || fw_cap == 0) {
        return -1;
    }

    /*
     * Standard Phison 0x06 0x05 info block layout:
     *   0x94..0x96: Firmware version bytes (major, minor, patch)
     *   0x97..0x99: Firmware build date (YY, MM, DD)
     *   0x17E..0x17F: Chip ID (big-endian, e.g. 0x23 0x03 -> PS2303 / PS2251-03)
     *   0x17A: Run mode marker (e.g. 0x00=ROM/boot, 0x01=normal, etc.)
     */
    uint16_t chip_id = (uint16_t)(((uint16_t)buf[0x17E] << 8) | buf[0x17F]);
    uint8_t  fw_maj  = buf[0x94];
    uint8_t  fw_min  = buf[0x95];
    uint8_t  fw_pat  = buf[0x96];
    uint8_t  fw_yy   = buf[0x97];
    uint8_t  fw_mm   = buf[0x98];
    uint8_t  fw_dd   = buf[0x99];
    uint8_t  mode    = buf[0x17A];

    if (chip_id == 0x0000 || chip_id == 0xFFFF) {
        return -1;
    }

    snprintf(fw_out, fw_cap,
             "Phison Chip=0x%04X FW=%u.%02u.%02u Date=20%02u-%02u-%02u Mode=0x%02X",
             chip_id, fw_maj, fw_min, fw_pat, fw_yy, fw_mm, fw_dd, mode);
    return 0;
}

int ufid_phison_parse_flash_id(const uint8_t *buf, size_t len,
                               uint8_t *id_out, size_t id_cap, size_t *id_len_out) {
    if (!buf || len < 6 || !id_out || id_cap < 6 || !id_len_out) {
        return -1;
    }

    /*
     * Phison 0x06 0x56 returns a 512-byte flash ID table where each CE slot
     * occupies 16 bytes (first 6..8 bytes = JEDEC NAND Flash ID).
     * Scan CE slots starting at offset 0 for the first populated known manufacturer ID.
     */
    size_t max_slots = len / 16;
    if (max_slots == 0) max_slots = 1;
    if (max_slots > 16) max_slots = 16;

    for (size_t slot = 0; slot < max_slots; slot++) {
        const uint8_t *p = buf + slot * 16;
        if (ufid_nand_is_known_mfr(p[0]) && !(p[1] == 0x00 && p[2] == 0x00)) {
            size_t take = 6;
            if (take > id_cap) take = id_cap;
            memcpy(id_out, p, take);
            *id_len_out = take;
            return 0;
        }
    }

    /* Fallback: if slot 0 is non-zero/non-FF, return raw 6 bytes for inspection */
    bool all_zero = true, all_ff = true;
    for (size_t i = 0; i < 6; i++) {
        if (buf[i] != 0x00) all_zero = false;
        if (buf[i] != 0xFF) all_ff   = false;
    }
    if (!all_zero && !all_ff) {
        memcpy(id_out, buf, 6);
        *id_len_out = 6;
        return 0;
    }

    return -1;
}

static int phison_probe(ufid_device_t *dev, const ufid_nand_db_t *ext_db) {
    if (!dev || !dev->block.has_block) return -1;

    const char *node = dev->block.sg_node[0] ? dev->block.sg_node : dev->block.dev_node;
    if (!node || !node[0]) return -1;

    ufid_vendor_probe_t *vp = &dev->vendor_probe;
    vp->attempted = true;
    snprintf(vp->driver, sizeof(vp->driver), "phison");

    int fd = open(node, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        snprintf(vp->error_msg, sizeof(vp->error_msg), "open(%s): %s", node, strerror(errno));
        return -1;
    }

    uint8_t sense[UFID_MAX_SENSE];
    size_t  sense_len = 0;
    uint8_t status    = 0;
    int     rc_overall = -1;

    /* Step 1: Phison Get Vendor Info (06 05 ...) */
    uint8_t info_cdb[12] = { 0x06, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00 };
    uint8_t info_buf[512];
    memset(info_buf, 0, sizeof(info_buf));
    if (ufid_sg_io_readonly(fd, info_cdb, sizeof(info_cdb),
                            info_buf, sizeof(info_buf),
                            sense, sizeof(sense), &sense_len,
                            &status, 4000) == 0 && status == 0) {
        ufid_phison_parse_info(info_buf, sizeof(info_buf),
                               vp->firmware_info, sizeof(vp->firmware_info));
    }

    /* Step 2: Phison Read Flash ID (06 56 ...) */
    uint8_t fid_cdb[12] = { 0x06, 0x56, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    uint8_t fid_buf[512];
    memset(fid_buf, 0, sizeof(fid_buf));
    snprintf(vp->cdb_used, sizeof(vp->cdb_used), "06 56 00 00 00 00 00 00 00 00 00 00");

    if (ufid_sg_io_readonly(fd, fid_cdb, sizeof(fid_cdb),
                            fid_buf, sizeof(fid_buf),
                            sense, sizeof(sense), &sense_len,
                            &status, 5000) == 0) {
        if (status == 0) {
            size_t copy_len = sizeof(fid_buf) > sizeof(vp->raw_response)
                            ? sizeof(vp->raw_response) : sizeof(fid_buf);
            memcpy(vp->raw_response, fid_buf, copy_len);
            vp->raw_response_len = copy_len;

            uint8_t nand_id[UFID_MAX_NAND_ID];
            size_t  nand_len = 0;
            if (ufid_phison_parse_flash_id(fid_buf, sizeof(fid_buf),
                                           nand_id, sizeof(nand_id), &nand_len) == 0) {
                ufid_nand_decode_ex(nand_id, nand_len, ext_db, &dev->nand);
                vp->ok = true;
                rc_overall = 0;
            } else {
                snprintf(vp->error_msg, sizeof(vp->error_msg),
                         "Command succeeded but no valid NAND Flash ID found in response");
            }
        } else {
            if (sense_len > 0) {
                ufid_scsi_decode_sense(sense, sense_len, &vp->sense);
            }
            snprintf(vp->error_msg, sizeof(vp->error_msg),
                     "SCSI status 0x%02X on Phison 06 56", status);
        }
    } else {
        snprintf(vp->error_msg, sizeof(vp->error_msg), "SG_IO ioctl failed: %s", strerror(errno));
    }

    close(fd);
    return rc_overall;
}

const ufid_controller_driver_t g_ufid_driver_phison = {
    .name        = "phison",
    .description = "Phison PS2251-xx / PS23xx read-only info (06 05) & NAND Flash ID (06 56)",
    .match       = phison_match,
    .probe       = phison_probe
};
