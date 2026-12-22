#include "controller.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

extern const ufid_controller_driver_t g_ufid_driver_phison;
extern const ufid_controller_driver_t g_ufid_driver_smi;

static const ufid_controller_driver_t *const g_drivers[] = {
    &g_ufid_driver_smi,
    &g_ufid_driver_phison,
    NULL
};

size_t ufid_controller_driver_count(void) {
    size_t n = 0;
    while (g_drivers[n] != NULL) {
        n++;
    }
    return n;
}

const ufid_controller_driver_t *ufid_controller_driver_at(size_t index) {
    size_t count = ufid_controller_driver_count();
    return index < count ? g_drivers[index] : NULL;
}

const ufid_controller_driver_t *ufid_controller_find_driver(const char *name) {
    if (!name || !name[0]) return NULL;
    for (size_t i = 0; g_drivers[i] != NULL; i++) {
        if (strcmp(g_drivers[i]->name, name) == 0) {
            return g_drivers[i];
        }
    }
    return NULL;
}

const char *ufid_health_str(ufid_health_t h) {
    switch (h) {
        case UFID_HEALTH_OK:       return "ok";
        case UFID_HEALTH_ROM_MODE: return "rom_mode";
        case UFID_HEALTH_NO_MEDIA: return "no_media";
        case UFID_HEALTH_DEGRADED: return "degraded";
        default:                   return "unknown";
    }
}

static bool contains_ci(const char *haystack, const char *needle) {
    if (!haystack || !needle || !*needle) {
        return false;
    }
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

static bool has_smi_inquiry_tag(const uint8_t *inq, size_t len) {
    return len >= 8 && inq[5] == 's' && inq[6] == 'm' && inq[7] == 'i';
}

static void identify_controller(ufid_device_t *dev) {
    ufid_controller_info_t *c = &dev->controller;
    uint16_t vid = dev->usb.vid;
    uint16_t pid = dev->usb.pid;

    snprintf(c->vendor_family, sizeof(c->vendor_family), "Unknown");
    snprintf(c->chip_guess,    sizeof(c->chip_guess),    "Unknown");

    const uint8_t *inq     = dev->scsi.inquiry_ok ? dev->scsi.inquiry_raw : dev->block.sysfs_inquiry;
    size_t         inq_len = dev->scsi.inquiry_ok ? dev->scsi.inquiry_len : dev->block.sysfs_inquiry_len;

    switch (vid) {
        case 0x090c:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Silicon Motion (SMI)");
            if (pid == 0x3259) {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "SM3259AA (Mask-ROM)");
                c->likely_rom_mode = true;
                snprintf(c->notes, sizeof(c->notes),
                         "PID 0x3259 is the SM3259AA mask-ROM fallback state (ISP/FTL not loaded). "
                         "Use --probe-vendor with sudo to query NAND Flash ID.");
            } else if (pid == 0x3000) {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "SM32xx (Mask-ROM)");
                c->likely_rom_mode = true;
                snprintf(c->notes, sizeof(c->notes),
                         "PID 0x3000 indicates Silicon Motion boot/ROM fallback mode.");
            } else if (pid == 0x1000) {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "SM32xx (Standard)");
                if (dev->block.size_bytes == 0 &&
                    (contains_ci(dev->block.scsi_model, "MEMORY BAR") || has_smi_inquiry_tag(inq, inq_len))) {
                    c->likely_rom_mode = true;
                    snprintf(c->notes, sizeof(c->notes),
                             "SMI generic PID with 0 B capacity and MEMORY BAR inquiry suggests ROM/uninitialized FTL.");
                } else {
                    snprintf(c->notes, sizeof(c->notes),
                             "Standard Silicon Motion UFD (supports read-only --probe-vendor smi).");
                }
            } else {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "SM32xx (PID 0x%04x)", pid);
            }
            break;

        case 0x13fe:
        case 0x0d7d:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Phison");
            if (pid == 0x3e00 || pid == 0x2300 ||
                contains_ci(dev->usb.product, "2300") ||
                contains_ci(dev->usb.product, "PRAM") ||
                contains_ci(dev->block.scsi_model, "2251")) {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "PS2251-xx (Boot/PRAM)");
                if (dev->block.size_bytes == 0) {
                    c->likely_rom_mode = true;
                    snprintf(c->notes, sizeof(c->notes),
                             "Phison controller in boot/PRAM mode with 0 B capacity.");
                }
            } else {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "PS2251-xx (PID 0x%04x)", pid);
                snprintf(c->notes, sizeof(c->notes),
                         "Phison USB flash controller (supports read-only --probe-vendor phison).");
            }
            break;

        case 0x058f:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Alcor Micro");
            if (pid == 0x1234) {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "AU698x (Boot/ROM)");
                c->likely_rom_mode = (dev->block.size_bytes == 0);
            } else {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "AU698x/AU699x (PID 0x%04x)", pid);
            }
            break;

        case 0x0781:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "SanDisk / Western Digital");
            if (pid == 0x5567) {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "SanDisk Proprietary ASIC (Cruzer Blade)");
            } else {
                snprintf(c->chip_guess, sizeof(c->chip_guess), "SanDisk Proprietary (PID 0x%04x)", pid);
            }
            snprintf(c->notes, sizeof(c->notes),
                     "SanDisk monolithic/proprietary controller; standard SCSI supported, vendor Flash-ID is proprietary.");
            break;

        case 0x0951:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Kingston (OEM: Phison/SMI/Skymedi)");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "OEM USB Flash (PID 0x%04x)", pid);
            snprintf(c->notes, sizeof(c->notes),
                     "Kingston OEM stick; try --probe-vendor --force-driver phison or smi if desired.");
            break;

        case 0x1e3d:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Chipsbank");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "CBM209x/CBM219x (PID 0x%04x)", pid);
            if (pid == 0x198a && dev->block.size_bytes == 0) {
                c->likely_rom_mode = true;
            }
            break;

        case 0x048d:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "ITE / FirstChip");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "FC117x / IT11xx (PID 0x%04x)", pid);
            break;

        case 0x1516:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Skymedi");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "SK62xx (PID 0x%04x)", pid);
            break;

        case 0x1f75:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Innostor");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "IS90x/IS91x (PID 0x%04x)", pid);
            break;

        case 0x0930:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Toshiba / Kioxia");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "Toshiba/Phison OEM (PID 0x%04x)", pid);
            break;

        case 0x8564:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Transcend");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "Transcend OEM (PID 0x%04x)", pid);
            break;

        case 0x05dc:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Lexar");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "Lexar OEM (PID 0x%04x)", pid);
            break;

        case 0x18a5:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Verbatim");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "Verbatim OEM (PID 0x%04x)", pid);
            break;

        case 0x0bda:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "Realtek");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "RTL92xx / Card Reader (PID 0x%04x)", pid);
            break;

        case 0x174c:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "ASMedia");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "ASM1xxx/ASM2xxx USB-SATA/NVMe Bridge");
            break;

        case 0x152d:
            snprintf(c->vendor_family, sizeof(c->vendor_family), "JMicron");
            snprintf(c->chip_guess, sizeof(c->chip_guess), "JMS5xx USB-SATA/NVMe Bridge");
            break;

        default:
            if (has_smi_inquiry_tag(inq, inq_len) || contains_ci(dev->usb.manufacturer, "Silicon Motion")) {
                snprintf(c->vendor_family, sizeof(c->vendor_family), "Silicon Motion (SMI)");
                snprintf(c->chip_guess, sizeof(c->chip_guess), "SM32xx (Detected via Inquiry)");
            } else if (dev->usb.manufacturer[0] != '\0') {
                snprintf(c->vendor_family, sizeof(c->vendor_family), "%.*s",
                         (int)(sizeof(c->vendor_family) - 1), dev->usb.manufacturer);
            }
            break;
    }

    if (!c->likely_rom_mode &&
        dev->usb.serial[0] == '\0' &&
        dev->block.has_block &&
        dev->block.size_bytes == 0 &&
        (contains_ci(dev->usb.product, "MEMORY BAR") ||
         contains_ci(dev->block.scsi_model, "MEMORY BAR"))) {
        c->likely_rom_mode = true;
    }
}

static void diagnose_health(ufid_device_t *dev) {
    ufid_diagnosis_t *d = &dev->diagnosis;

    bool medium_not_present =
        (dev->scsi.tur_sense.valid && dev->scsi.tur_sense.sense_key == 0x02 && dev->scsi.tur_sense.asc == 0x3A) ||
        (dev->scsi.capacity_sense.valid && dev->scsi.capacity_sense.sense_key == 0x02 && dev->scsi.capacity_sense.asc == 0x3A);

    bool medium_read_error =
        (dev->scsi.tur_sense.valid && dev->scsi.tur_sense.sense_key == 0x03) ||
        (dev->scsi.capacity_sense.valid && dev->scsi.capacity_sense.sense_key == 0x03);

    if (dev->controller.likely_rom_mode) {
        d->health = UFID_HEALTH_ROM_MODE;
        snprintf(d->summary, sizeof(d->summary),
                 "Controller stuck in Mask-ROM / boot fallback mode (0 B exposed)");
        snprintf(d->detail, sizeof(d->detail),
                 "The USB controller responds, but its ISP firmware / Flash Translation Layer (FTL) "
                 "did not load from the NAND chip. Host software cannot read any LBA sectors over USB.");
        snprintf(d->recommendation, sizeof(d->recommendation),
                 "If data is valuable: unplug immediately, do NOT run factory MPTools (they erase NAND), "
                 "and consult a chip-off data recovery lab (PC-3000 Flash / VNR).");
    } else if (!dev->block.has_block || dev->block.size_bytes == 0 || medium_not_present) {
        d->health = UFID_HEALTH_NO_MEDIA;
        snprintf(d->summary, sizeof(d->summary),
                 "No readable media exposed (0 B / Medium Not Present)");
        snprintf(d->detail, sizeof(d->detail),
                 "The USB bridge/controller enumerated, but no storage medium is available "
                 "(either an empty card reader, dead/disconnected NAND, or crashed FTL).");
        snprintf(d->recommendation, sizeof(d->recommendation),
                 "Verify whether this is an empty card reader. For a single-piece USB flash drive, "
                 "avoid write/format utilities if data recovery is required.");
    } else if (medium_read_error ||
               dev->block.iotmo_cnt > 0 ||
               (dev->block.iodone_cnt >= 10 && dev->block.ioerr_cnt * 2 > dev->block.iodone_cnt)) {
        d->health = UFID_HEALTH_DEGRADED;
        snprintf(d->summary, sizeof(d->summary),
                 "Storage exposed but elevated SCSI errors/timeouts detected");
        snprintf(d->detail, sizeof(d->detail),
                 "SCSI counters show ioerr=%llu, iotmo=%llu out of iodone=%llu commands.",
                 (unsigned long long)dev->block.ioerr_cnt,
                 (unsigned long long)dev->block.iotmo_cnt,
                 (unsigned long long)dev->block.iodone_cnt);
        snprintf(d->recommendation, sizeof(d->recommendation),
                 "Create a read-only sector image immediately (e.g. GNU ddrescue) before running filesystem repairs.");
    } else {
        d->health = UFID_HEALTH_OK;
        snprintf(d->summary, sizeof(d->summary),
                 "Controller and storage medium appear healthy");
        snprintf(d->detail, sizeof(d->detail),
                 "Device exposes %llu sectors (%llu bytes) with normal SCSI status.",
                 (unsigned long long)dev->block.size_sectors,
                 (unsigned long long)dev->block.size_bytes);
        snprintf(d->recommendation, sizeof(d->recommendation),
                 "Safe for standard read-only imaging or filesystem inspection.");
    }
}

void ufid_analyze_device(ufid_device_t *dev) {
    if (!dev) {
        return;
    }
    identify_controller(dev);

    for (size_t i = 0; g_drivers[i] != NULL; i++) {
        if (g_drivers[i]->match && g_drivers[i]->match(dev)) {
            dev->controller.vendor_probe_supported = true;
            snprintf(dev->controller.driver_name, sizeof(dev->controller.driver_name),
                     "%.*s", (int)(sizeof(dev->controller.driver_name) - 1), g_drivers[i]->name);
            break;
        }
    }

    diagnose_health(dev);
}

int ufid_run_vendor_probe(ufid_device_t *dev, const char *force_driver, const ufid_nand_db_t *ext_db) {
    if (!dev) return -1;

    const ufid_controller_driver_t *drv = NULL;
    if (force_driver && force_driver[0]) {
        drv = ufid_controller_find_driver(force_driver);
        if (!drv) {
            dev->vendor_probe.attempted = true;
            snprintf(dev->vendor_probe.error_msg, sizeof(dev->vendor_probe.error_msg),
                     "Unknown driver '%s'", force_driver);
            return -1;
        }
    } else {
        for (size_t i = 0; g_drivers[i] != NULL; i++) {
            if (g_drivers[i]->match && g_drivers[i]->match(dev)) {
                drv = g_drivers[i];
                break;
            }
        }
    }

    if (!drv || !drv->probe) {
        return -1;
    }
    return drv->probe(dev, ext_db);
}
