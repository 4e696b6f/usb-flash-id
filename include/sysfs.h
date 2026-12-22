#ifndef UFID_SYSFS_H
#define UFID_SYSFS_H

#include "ufid.h"

/*
 * Enumerate USB mass-storage devices (including ROM-mode / 0-byte drives)
 * directly from Linux sysfs without requiring root privileges.
 *
 * If filter_dev is non-NULL (e.g. "/dev/sda" or "sda"), only matching
 * devices are returned.
 *
 * Returns the number of discovered devices (>= 0), or -1 on fatal error.
 */
int ufid_sysfs_scan(ufid_device_t *out_devices, size_t max_devices, const char *filter_dev);

#endif /* UFID_SYSFS_H */
