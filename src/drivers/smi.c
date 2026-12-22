#include "controller.h"
#include "nand_id.h"
#include "scsi.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/*
 * Strictly read-only Silicon Motion (SMI) SM325x / SM326x / SM328x vendor SCSI driver.
 *
 * Uses documented read-only SMI inquiry/Flash-ID CDBs:
 *   Primary:  F0 06 00 00 00 00 00 00 00 00 00 01  (530 B, SG_DXFER_FROM_DEV)
 *   Fallback: F0 20 00 00 00 00 00 00 00 00 00 01  (512 B, SG_DXFER_FROM_DEV)
 *
 * Strictly opens O_RDONLY | O_NONBLOCK and never performs data-out / write transfers.
 */

static bool smi_match(const ufid_device_t *dev) {
    if (!dev) return false;
    if (dev->usb.vid == 0x090c) return true;
    const uint8_t *inq = dev->scsi.inquiry_ok ? dev->scsi.inquiry_raw : dev->block.sysfs_inquiry;
    size_t len         = dev->scsi.inquiry_ok ? dev->scsi.inquiry_len : dev->block.sysfs_inquiry_len;
    return len >= 8 && inq[5] == 's' && inq[6] == 'm' && inq[7] == 'i';
}

int ufid_smi_parse_flash_id(const uint8_t *buf, size_t len,
                            uint8_t *id_out, size_t id_cap, size_t *id_len_out) {
    if (!buf || len < 6 || !id_out || id_cap < 6 || !id_len_out) {
        return -1;
    }

    /*
     * SMI Flash ID responses place JEDEC NAND Flash IDs at CE slot boundaries
     * (commonly offset 0x00 with 8- or 16-byte stride per CE channel, or offset 0x00..0x05).
     * Check offset 0 first, then 8-byte/16-byte CE slots for a known JEDEC manufacturer ID.
     */
    size_t max_off = len >= 128 ? 128 : len;
    for (size_t off = 0; off + 6 <= max_off; off += 8) {
        const uint8_t *p = buf + off;
        if (ufid_nand_is_known_mfr(p[0]) && !(p[1] == 0x00 && p[2] == 0x00)) {
            size_t take = 6;
            if (take > id_cap) take = id_cap;
            memcpy(id_out, p, take);
            *id_len_out = take;
            return 0;
        }
    }

    /*
     * If all bytes in the first 6 bytes are 0x00 or 0xFF, report that explicitly
     * (indicates controller responded, but NAND flash did not answer on the bus!).
     */
    bool all_zero = true, all_ff = true;
    for (size_t i = 0; i < 6; i++) {
        if (buf[i] != 0x00) all_zero = false;
        if (buf[i] != 0xFF) all_ff   = false;
    }
    if (all_zero || all_ff) {
        memcpy(id_out, buf, 6);
        *id_len_out = 6;
        return 1; /* Special return: bus silent / dead NAND */
    }

    return -1;
}

static int try_smi_cdb(int fd, const uint8_t *cdb, uint8_t cdb_len,
                       const char *cdb_label,
                       uint8_t *buf, size_t buf_len,
                       ufid_vendor_probe_t *vp) {
    uint8_t sense[UFID_MAX_SENSE];
    size_t  sense_len = 0;
    uint8_t status    = 0;

    snprintf(vp->cdb_used, sizeof(vp->cdb_used), "%s", cdb_label);
    memset(buf, 0, buf_len);

    if (ufid_sg_io_readonly(fd, cdb, cdb_len, buf, buf_len,
                            sense, sizeof(sense), &sense_len,
                            &status, 4000) != 0) {
        snprintf(vp->error_msg, sizeof(vp->error_msg), "SG_IO ioctl failed: %s", strerror(errno));
        return -1;
    }
    if (status != 0) {
        if (sense_len > 0) {
            ufid_scsi_decode_sense(sense, sense_len, &vp->sense);
        }
        snprintf(vp->error_msg, sizeof(vp->error_msg),
                 "SCSI status 0x%02X on SMI %s", status, cdb_label);
        return -1;
    }
    return 0;
}

static int smi_probe(ufid_device_t *dev, const ufid_nand_db_t *ext_db) {
    if (!dev || !dev->block.has_block) return -1;

    const char *node = dev->block.sg_node[0] ? dev->block.sg_node : dev->block.dev_node;
    if (!node || !node[0]) return -1;

    ufid_vendor_probe_t *vp = &dev->vendor_probe;
    vp->attempted = true;
    snprintf(vp->driver, sizeof(vp->driver), "smi");

    int fd = open(node, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        snprintf(vp->error_msg, sizeof(vp->error_msg), "open(%s): %s", node, strerror(errno));
        return -1;
    }

    uint8_t buf[530];
    size_t  resp_len = 0;
    bool    cmd_ok   = false;

    const uint8_t cdb_f006[12] = { 0xF0, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01 };
    if (try_smi_cdb(fd, cdb_f006, sizeof(cdb_f006), "F0 06 00 00 00 00 00 00 00 00 00 01",
                    buf, 530, vp) == 0) {
        cmd_ok   = true;
        resp_len = 530;
    } else {
        const uint8_t cdb_f020[12] = { 0xF0, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01 };
        if (try_smi_cdb(fd, cdb_f020, sizeof(cdb_f020), "F0 20 00 00 00 00 00 00 00 00 00 01",
                        buf, 512, vp) == 0) {
            cmd_ok   = true;
            resp_len = 512;
        }
    }

    close(fd);

    if (!cmd_ok) {
        return -1;
    }

    size_t copy_len = resp_len > sizeof(vp->raw_response) ? sizeof(vp->raw_response) : resp_len;
    memcpy(vp->raw_response, buf, copy_len);
    vp->raw_response_len = copy_len;

    uint8_t nand_id[UFID_MAX_NAND_ID];
    size_t  nand_len = 0;
    int prc = ufid_smi_parse_flash_id(buf, resp_len, nand_id, sizeof(nand_id), &nand_len);
    if (prc == 0) {
        ufid_nand_decode_ex(nand_id, nand_len, ext_db, &dev->nand);
        vp->ok = true;
        snprintf(vp->firmware_info, sizeof(vp->firmware_info),
                 "SMI Flash-ID response (%zu B, NAND responsive)", resp_len);
        return 0;
    } else if (prc == 1) {
        ufid_nand_decode_ex(nand_id, nand_len, ext_db, &dev->nand);
        vp->ok = true;
        snprintf(vp->firmware_info, sizeof(vp->firmware_info),
                 "SMI controller responded (%zu B), but NAND Flash ID is all 0x%02X (NAND unresponsive)",
                 resp_len, nand_id[0]);
        return 0;
    }

    snprintf(vp->error_msg, sizeof(vp->error_msg),
             "SMI command returned %zu B without a recognized JEDEC NAND ID (inspect with --raw)",
             resp_len);
    return -1;
}

const ufid_controller_driver_t g_ufid_driver_smi = {
    .name        = "smi",
    .description = "Silicon Motion SM325x/SM326x/SM328x read-only Flash ID (F0 06 / F0 20)",
    .match       = smi_match,
    .probe       = smi_probe
};
