#ifndef UFID_SCSI_H
#define UFID_SCSI_H

#include "ufid.h"

/*
 * Strictly read-only SCSI SG_IO diagnostics on dev->block.dev_node / sg_node.
 * Runs standard SCSI INQUIRY (0x12), TEST UNIT READY (0x00), and
 * READ CAPACITY(10) (0x25) using O_RDONLY | O_NONBLOCK and SG_DXFER_FROM_DEV / NONE.
 *
 * Never issues write, format, erase, or reset commands.
 */
void ufid_scsi_probe(ufid_device_t *dev);

/*
 * Decode raw SCSI fixed/descriptor sense bytes into ufid_sense_t.
 */
void ufid_scsi_decode_sense(const uint8_t *buf, size_t len, ufid_sense_t *out);

/*
 * Safe read-only SG_IO helper exposed for Session 2 controller drivers.
 * Rejects any non-read direction. Returns 0 on transport success (check scsi_status/sense).
 */
int ufid_sg_io_readonly(int fd,
                        const uint8_t *cdb, uint8_t cdb_len,
                        uint8_t *dxfer_buf, size_t dxfer_len,
                        uint8_t *sense_buf, size_t sense_cap, size_t *sense_len_out,
                        uint8_t *scsi_status_out,
                        unsigned int timeout_ms);

#endif /* UFID_SCSI_H */
