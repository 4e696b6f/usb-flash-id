#ifndef UFID_CONTROLLER_H
#define UFID_CONTROLLER_H

#include "nand_db.h"
#include "ufid.h"

/*
 * Strictly read-only vendor Flash-ID probe plugin interface.
 */
typedef struct {
    const char *name;
    const char *description;
    bool (*match)(const ufid_device_t *dev);
    int  (*probe)(ufid_device_t *dev, const ufid_nand_db_t *ext_db);
} ufid_controller_driver_t;

/*
 * Identify controller family, probable chip, ROM-mode heuristics,
 * and overall health diagnosis based on USB, sysfs, and SCSI data.
 */
void ufid_analyze_device(ufid_device_t *dev);

/*
 * Run opt-in read-only vendor Flash-ID probe on a device.
 * If force_driver is non-NULL, uses that named driver even if VID/PID doesn't match.
 * Returns 0 if a driver executed and extracted a valid Flash ID or info, -1 otherwise.
 */
int ufid_run_vendor_probe(ufid_device_t *dev, const char *force_driver, const ufid_nand_db_t *ext_db);

/*
 * Driver registry inspection helpers.
 */
size_t ufid_controller_driver_count(void);
const ufid_controller_driver_t *ufid_controller_driver_at(size_t index);
const ufid_controller_driver_t *ufid_controller_find_driver(const char *name);

/* Pure parsers exposed for unit testing */
int ufid_phison_parse_info(const uint8_t *buf, size_t len, char *fw_out, size_t fw_cap);
int ufid_phison_parse_flash_id(const uint8_t *buf, size_t len, uint8_t *id_out, size_t id_cap, size_t *id_len_out);
int ufid_smi_parse_flash_id(const uint8_t *buf, size_t len, uint8_t *id_out, size_t id_cap, size_t *id_len_out);

#endif /* UFID_CONTROLLER_H */
