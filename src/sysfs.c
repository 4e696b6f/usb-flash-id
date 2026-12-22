#include "sysfs.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void trim_inplace(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' ||
                       s[len - 1] == ' '  || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
    char *start = s;
    while (*start == ' ' || *start == '\t') {
        start++;
    }
    if (start != s) {
        memmove(s, start, strlen(start) + 1);
    }
}

static bool read_sysfs_str(const char *dir, const char *file, char *out, size_t cap) {
    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s", dir, file);
    if (n < 0 || (size_t)n >= sizeof(path)) {
        return false;
    }
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return false;
    }
    size_t r = fread(out, 1, cap - 1, fp);
    fclose(fp);
    out[r] = '\0';
    trim_inplace(out);
    return true;
}

static size_t read_sysfs_bin(const char *dir, const char *file, uint8_t *out, size_t cap) {
    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s", dir, file);
    if (n < 0 || (size_t)n >= sizeof(path)) {
        return 0;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return 0;
    }
    size_t r = fread(out, 1, cap, fp);
    fclose(fp);
    return r;
}

static bool read_sysfs_u64(const char *dir, const char *file, int base, uint64_t *out) {
    char buf[64];
    if (!read_sysfs_str(dir, file, buf, sizeof(buf)) || buf[0] == '\0') {
        return false;
    }
    char *end = NULL;
    errno = 0;
    unsigned long long v = strtoull(buf, &end, base);
    if (errno != 0 || end == buf) {
        return false;
    }
    *out = (uint64_t)v;
    return true;
}

static bool file_exists(const char *dir, const char *file) {
    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s", dir, file);
    if (n < 0 || (size_t)n >= sizeof(path)) {
        return false;
    }
    struct stat st;
    return stat(path, &st) == 0;
}

static void populate_usb_info(const char *usb_dir, ufid_usb_info_t *usb) {
    uint64_t v = 0;
    snprintf(usb->sysfs_path, sizeof(usb->sysfs_path), "%.*s",
             (int)(sizeof(usb->sysfs_path) - 1), usb_dir);

    const char *base = strrchr(usb_dir, '/');
    snprintf(usb->devpath, sizeof(usb->devpath), "%.*s",
             (int)(sizeof(usb->devpath) - 1), base ? base + 1 : usb_dir);

    if (read_sysfs_u64(usb_dir, "idVendor", 16, &v))  usb->vid = (uint16_t)v;
    if (read_sysfs_u64(usb_dir, "idProduct", 16, &v)) usb->pid = (uint16_t)v;
    if (read_sysfs_u64(usb_dir, "bcdDevice", 16, &v)) usb->bcd_device = (uint16_t)v;
    if (read_sysfs_u64(usb_dir, "busnum", 10, &v))    usb->busnum = (int)v;
    if (read_sysfs_u64(usb_dir, "devnum", 10, &v))    usb->devnum = (int)v;

    read_sysfs_str(usb_dir, "manufacturer", usb->manufacturer, sizeof(usb->manufacturer));
    read_sysfs_str(usb_dir, "product", usb->product, sizeof(usb->product));
    read_sysfs_str(usb_dir, "serial", usb->serial, sizeof(usb->serial));
    read_sysfs_str(usb_dir, "speed", usb->speed_mbps, sizeof(usb->speed_mbps));
    read_sysfs_str(usb_dir, "bMaxPower", usb->max_power, sizeof(usb->max_power));
    read_sysfs_str(usb_dir, "version", usb->usb_version, sizeof(usb->usb_version));

    usb->raw_descriptors_len = read_sysfs_bin(usb_dir, "descriptors",
                                              usb->raw_descriptors,
                                              sizeof(usb->raw_descriptors));
}

static void find_sg_node(const char *scsi_dev_dir, char *sg_out, size_t sg_cap) {
    char sg_dir[PATH_MAX];
    int n = snprintf(sg_dir, sizeof(sg_dir), "%s/scsi_generic", scsi_dev_dir);
    if (n < 0 || (size_t)n >= sizeof(sg_dir)) {
        return;
    }
    DIR *d = opendir(sg_dir);
    if (!d) {
        return;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strncmp(ent->d_name, "sg", 2) == 0 && isdigit((unsigned char)ent->d_name[2])) {
            snprintf(sg_out, sg_cap, "/dev/%.*s", (int)(sg_cap - 6), ent->d_name);
            break;
        }
    }
    closedir(d);
}

static bool find_parent_usb_dir(const char *start_path, char *out_dir, size_t cap) {
    char cur[PATH_MAX];
    if (!realpath(start_path, cur)) {
        return false;
    }
    while (strlen(cur) > 1) {
        if (file_exists(cur, "idVendor") && file_exists(cur, "idProduct")) {
            snprintf(out_dir, cap, "%.*s", (int)(cap - 1), cur);
            return true;
        }
        char *slash = strrchr(cur, '/');
        if (!slash || slash == cur) {
            break;
        }
        *slash = '\0';
    }
    return false;
}

static bool matches_filter(const char *block_name, const char *filter_dev) {
    if (!filter_dev || filter_dev[0] == '\0') {
        return true;
    }
    const char *f = filter_dev;
    if (strncmp(f, "/dev/", 5) == 0) {
        f += 5;
    }
    return strcmp(block_name, f) == 0;
}

static bool usb_already_seen(const ufid_device_t *devs, size_t count, const char *sysfs_path) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(devs[i].usb.sysfs_path, sysfs_path) == 0) {
            return true;
        }
    }
    return false;
}

static bool usb_has_mass_storage_or_flash_rom(const char *usb_dir, uint16_t vid) {
    /* Known flash controller VIDs that may enumerate in vendor/boot ROM mode without class 08 */
    if (vid == 0x090c || vid == 0x13fe || vid == 0x058f || vid == 0x1e3d || vid == 0x048d) {
        return true;
    }
    DIR *d = opendir(usb_dir);
    if (!d) {
        return false;
    }
    bool found = false;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strchr(ent->d_name, ':') == NULL) {
            continue;
        }
        char if_dir[PATH_MAX];
        int n = snprintf(if_dir, sizeof(if_dir), "%s/%s", usb_dir, ent->d_name);
        if (n < 0 || (size_t)n >= sizeof(if_dir)) {
            continue;
        }
        char cls[16] = {0};
        if (read_sysfs_str(if_dir, "bInterfaceClass", cls, sizeof(cls)) &&
            strcmp(cls, "08") == 0) {
            found = true;
            break;
        }
    }
    closedir(d);
    return found;
}

int ufid_sysfs_scan(ufid_device_t *out_devices, size_t max_devices, const char *filter_dev) {
    if (!out_devices || max_devices == 0) {
        return -1;
    }
    size_t count = 0;

    /* Pass 1: Enumerate USB-backed SCSI block devices from /sys/block */
    DIR *bdir = opendir("/sys/block");
    if (bdir) {
        struct dirent *ent;
        while ((ent = readdir(bdir)) != NULL && count < max_devices) {
            if (strncmp(ent->d_name, "sd", 2) != 0) {
                continue;
            }
            if (!matches_filter(ent->d_name, filter_dev)) {
                continue;
            }

            char block_dir[PATH_MAX];
            char dev_link[PATH_MAX];
            char usb_dir[PATH_MAX];
            snprintf(block_dir, sizeof(block_dir), "/sys/block/%s", ent->d_name);
            snprintf(dev_link, sizeof(dev_link), "/sys/block/%s/device", ent->d_name);

            if (!find_parent_usb_dir(dev_link, usb_dir, sizeof(usb_dir))) {
                continue; /* Not a USB device */
            }

            ufid_device_t *dev = &out_devices[count];
            memset(dev, 0, sizeof(*dev));

            populate_usb_info(usb_dir, &dev->usb);

            dev->block.has_block = true;
            snprintf(dev->block.name, sizeof(dev->block.name), "%.*s",
                     (int)(sizeof(dev->block.name) - 1), ent->d_name);
            snprintf(dev->block.dev_node, sizeof(dev->block.dev_node), "/dev/%.*s",
                     (int)(sizeof(dev->block.dev_node) - 6), ent->d_name);

            uint64_t v = 0;
            if (read_sysfs_u64(block_dir, "size", 10, &v)) {
                dev->block.size_sectors = v;
                dev->block.size_bytes   = v * 512ULL;
            }
            if (read_sysfs_u64(block_dir, "removable", 10, &v)) {
                dev->block.removable = (v != 0);
            }
            if (read_sysfs_u64(block_dir, "ro", 10, &v)) {
                dev->block.read_only = (v != 0);
            }

            read_sysfs_str(dev_link, "vendor", dev->block.scsi_vendor, sizeof(dev->block.scsi_vendor));
            read_sysfs_str(dev_link, "model",  dev->block.scsi_model,  sizeof(dev->block.scsi_model));
            read_sysfs_str(dev_link, "rev",    dev->block.scsi_rev,    sizeof(dev->block.scsi_rev));
            read_sysfs_str(dev_link, "state",  dev->block.scsi_state,  sizeof(dev->block.scsi_state));

            if (read_sysfs_u64(dev_link, "scsi_level", 10, &v))    dev->block.scsi_level = (int)v;
            if (read_sysfs_u64(dev_link, "iorequest_cnt", 0, &v))  dev->block.iorequest_cnt = v;
            if (read_sysfs_u64(dev_link, "iodone_cnt", 0, &v))     dev->block.iodone_cnt = v;
            if (read_sysfs_u64(dev_link, "ioerr_cnt", 0, &v))      dev->block.ioerr_cnt = v;
            if (read_sysfs_u64(dev_link, "iotmo_cnt", 0, &v))      dev->block.iotmo_cnt = v;

            dev->block.sysfs_inquiry_len = read_sysfs_bin(dev_link, "inquiry",
                                                          dev->block.sysfs_inquiry,
                                                          sizeof(dev->block.sysfs_inquiry));
            find_sg_node(dev_link, dev->block.sg_node, sizeof(dev->block.sg_node));
            count++;
        }
        closedir(bdir);
    }

    /* Pass 2: Catch USB mass-storage / flash-controller ROM devices without a block node */
    if (!filter_dev) {
        DIR *udir = opendir("/sys/bus/usb/devices");
        if (udir) {
            struct dirent *ent;
            while ((ent = readdir(udir)) != NULL && count < max_devices) {
                if (ent->d_name[0] == '.' || strchr(ent->d_name, ':') != NULL ||
                    strncmp(ent->d_name, "usb", 3) == 0) {
                    continue;
                }
                char link_path[PATH_MAX];
                char real_usb[PATH_MAX];
                snprintf(link_path, sizeof(link_path), "/sys/bus/usb/devices/%s", ent->d_name);
                if (!realpath(link_path, real_usb)) {
                    continue;
                }
                if (!file_exists(real_usb, "idVendor") || !file_exists(real_usb, "idProduct")) {
                    continue;
                }
                if (usb_already_seen(out_devices, count, real_usb)) {
                    continue;
                }

                uint64_t vid = 0;
                if (!read_sysfs_u64(real_usb, "idVendor", 16, &vid)) {
                    continue;
                }
                if (!usb_has_mass_storage_or_flash_rom(real_usb, (uint16_t)vid)) {
                    continue;
                }

                ufid_device_t *dev = &out_devices[count];
                memset(dev, 0, sizeof(*dev));
                populate_usb_info(real_usb, &dev->usb);
                dev->block.has_block = false;
                count++;
            }
            closedir(udir);
        }
    }

    return (int)count;
}
