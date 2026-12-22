#ifndef UFID_CONTROLLER_H
#define UFID_CONTROLLER_H

#include "ufid.h"

/*
 * Plugin interface for Session 2 read-only vendor Flash-ID drivers
 * (e.g. Phison PS2251, Silicon Motion SM325x/SM326x, Alcor AU698x).
 */
typedef struct {
    const char *name;
    bool (*match)(const ufid_device_t *dev);
    int  (*read_nand_id)(const ufid_device_t *dev, uint8_t *out_id, size_t max_len, size_t *out_len);
} ufid_controller_driver_t;

/*
 * Identify controller family, probable chip, ROM-mode heuristics,
 * and overall health diagnosis based on USB, sysfs, and SCSI data.
 */
void ufid_analyze_device(ufid_device_t *dev);

/*
 * Return count of registered vendor Flash-ID probe drivers (Session 2 extension point).
 */
size_t ufid_controller_driver_count(void);

#endif /* UFID_CONTROLLER_H */
