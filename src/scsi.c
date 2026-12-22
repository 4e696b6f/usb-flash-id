#include "scsi.h"

#include <errno.h>
#include <fcntl.h>
#include <scsi/sg.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static const char *sense_key_name(uint8_t sk) {
    switch (sk & 0x0F) {
        case 0x0: return "No Sense";
        case 0x1: return "Recovered Error";
        case 0x2: return "Not Ready";
        case 0x3: return "Medium Error";
        case 0x4: return "Hardware Error";
        case 0x5: return "Illegal Request";
        case 0x6: return "Unit Attention";
        case 0x7: return "Data Protect";
        case 0x8: return "Blank Check";
        case 0x9: return "Vendor Specific";
        case 0xA: return "Copy Aborted";
        case 0xB: return "Aborted Command";
        case 0xD: return "Volume Overflow";
        case 0xE: return "Miscompare";
        default:  return "Unknown Sense Key";
    }
}

static const char *asc_ascq_name(uint8_t asc, uint8_t ascq) {
    uint16_t code = (uint16_t)((asc << 8) | ascq);
    switch (code) {
        case 0x0000: return "No additional sense information";
        case 0x0400: return "Logical unit not ready, cause not reportable";
        case 0x0401: return "Logical unit is in process of becoming ready";
        case 0x0402: return "Logical unit not ready, initializing command required";
        case 0x1100: return "Unrecovered read error";
        case 0x2000: return "Invalid command operation code";
        case 0x2100: return "Logical block address out of range";
        case 0x2400: return "Invalid field in CDB";
        case 0x2500: return "Logical unit not supported";
        case 0x2700: return "Write protected";
        case 0x2800: return "Not ready to ready change, medium may have changed";
        case 0x2900: return "Power on, reset, or bus device reset occurred";
        case 0x3A00: return "Medium not present";
        case 0x3A01: return "Medium not present - tray closed";
        case 0x3A02: return "Medium not present - tray open";
        default:     return NULL;
    }
}

void ufid_scsi_decode_sense(const uint8_t *buf, size_t len, ufid_sense_t *out) {
    memset(out, 0, sizeof(*out));
    if (!buf || len < 3) {
        return;
    }

    size_t copy_len = len > sizeof(out->raw) ? sizeof(out->raw) : len;
    memcpy(out->raw, buf, copy_len);
    out->raw_len = copy_len;

    uint8_t rc = buf[0] & 0x7F;
    out->response_code = rc;

    if ((rc == 0x70 || rc == 0x71) && len >= 14) {
        /* Fixed format sense data */
        out->valid     = true;
        out->sense_key = buf[2] & 0x0F;
        out->asc       = buf[12];
        out->ascq      = buf[13];
    } else if ((rc == 0x72 || rc == 0x73) && len >= 4) {
        /* Descriptor format sense data */
        out->valid     = true;
        out->sense_key = buf[1] & 0x0F;
        out->asc       = buf[2];
        out->ascq      = buf[3];
    } else {
        out->valid = false;
        snprintf(out->description, sizeof(out->description),
                 "Unrecognized sense format (response=0x%02x, len=%zu)", rc, len);
        return;
    }

    const char *sk_str = sense_key_name(out->sense_key);
    const char *asc_str = asc_ascq_name(out->asc, out->ascq);
    if (asc_str) {
        snprintf(out->description, sizeof(out->description),
                 "%s - %s (SK=0x%02x ASC=0x%02x ASCQ=0x%02x)",
                 sk_str, asc_str, out->sense_key, out->asc, out->ascq);
    } else {
        snprintf(out->description, sizeof(out->description),
                 "%s (SK=0x%02x ASC=0x%02x ASCQ=0x%02x)",
                 sk_str, out->sense_key, out->asc, out->ascq);
    }
}

int ufid_sg_io_readonly(int fd,
                        const uint8_t *cdb, uint8_t cdb_len,
                        uint8_t *dxfer_buf, size_t dxfer_len,
                        uint8_t *sense_buf, size_t sense_cap, size_t *sense_len_out,
                        uint8_t *scsi_status_out,
                        unsigned int timeout_ms) {
    if (fd < 0 || !cdb || cdb_len == 0 || cdb_len > 16) {
        errno = EINVAL;
        return -1;
    }

    struct sg_io_hdr io;
    memset(&io, 0, sizeof(io));

    /* Strictly read-only: only FROM_DEV or NONE is permitted. */
    io.interface_id    = 'S';
    io.dxfer_direction = (dxfer_buf && dxfer_len > 0) ? SG_DXFER_FROM_DEV : SG_DXFER_NONE;
    io.cmd_len         = cdb_len;
    io.mx_sb_len       = (unsigned char)(sense_cap > 255 ? 255 : sense_cap);
    io.dxfer_len       = (unsigned int)dxfer_len;
    io.dxferp          = dxfer_buf;
    io.cmdp            = (unsigned char *)cdb;
    io.sbp             = sense_buf;
    io.timeout         = timeout_ms > 0 ? timeout_ms : 5000;

    if (sense_buf && sense_cap > 0) {
        memset(sense_buf, 0, sense_cap);
    }

    if (ioctl(fd, SG_IO, &io) < 0) {
        return -1;
    }

    if (sense_len_out) {
        *sense_len_out = io.sb_len_wr;
    }
    if (scsi_status_out) {
        *scsi_status_out = io.status;
    }
    return 0;
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |
           ((uint32_t)p[3]);
}

void ufid_scsi_probe(ufid_device_t *dev) {
    if (!dev || !dev->block.has_block) {
        return;
    }

    const char *node = dev->block.sg_node[0] ? dev->block.sg_node : dev->block.dev_node;
    if (!node || node[0] == '\0') {
        return;
    }

    dev->scsi.attempted = true;

    int fd = open(node, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        dev->scsi.permitted  = false;
        dev->scsi.open_errno = errno;
        return;
    }

    dev->scsi.permitted  = true;
    dev->scsi.open_errno = 0;

    uint8_t sense[UFID_MAX_SENSE];
    size_t  sense_len = 0;
    uint8_t status    = 0;

    /* 1. Standard INQUIRY (0x12, 36 bytes) */
    uint8_t inq_cdb[6] = { 0x12, 0x00, 0x00, 0x00, 36, 0x00 };
    uint8_t inq_buf[36];
    memset(inq_buf, 0, sizeof(inq_buf));
    if (ufid_sg_io_readonly(fd, inq_cdb, sizeof(inq_cdb),
                            inq_buf, sizeof(inq_buf),
                            sense, sizeof(sense), &sense_len,
                            &status, 3000) == 0 && status == 0) {
        dev->scsi.inquiry_ok  = true;
        dev->scsi.inquiry_len = sizeof(inq_buf);
        memcpy(dev->scsi.inquiry_raw, inq_buf, sizeof(inq_buf));
    }

    /* 2. TEST UNIT READY (0x00) */
    uint8_t tur_cdb[6] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    dev->scsi.tur_attempted = true;
    if (ufid_sg_io_readonly(fd, tur_cdb, sizeof(tur_cdb),
                            NULL, 0,
                            sense, sizeof(sense), &sense_len,
                            &status, 3000) == 0) {
        dev->scsi.tur_ready = (status == 0);
        if (sense_len > 0) {
            ufid_scsi_decode_sense(sense, sense_len, &dev->scsi.tur_sense);
        }
    }

    /* 3. READ CAPACITY(10) (0x25) */
    uint8_t cap_cdb[10] = { 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    uint8_t cap_buf[8];
    memset(cap_buf, 0, sizeof(cap_buf));
    dev->scsi.capacity_attempted = true;
    if (ufid_sg_io_readonly(fd, cap_cdb, sizeof(cap_cdb),
                            cap_buf, sizeof(cap_buf),
                            sense, sizeof(sense), &sense_len,
                            &status, 3000) == 0) {
        if (status == 0) {
            uint32_t last_lba   = read_be32(cap_buf);
            uint32_t block_size = read_be32(cap_buf + 4);
            dev->scsi.capacity_ok = true;
            dev->scsi.lba_count   = (uint64_t)last_lba + 1ULL;
            dev->scsi.block_size  = block_size;
        } else if (sense_len > 0) {
            ufid_scsi_decode_sense(sense, sense_len, &dev->scsi.capacity_sense);
        }
    }

    close(fd);
}
