#ifndef UFID_H
#define UFID_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UFID_VERSION          "0.3.0"
#define UFID_MAX_DEVICES      64
#define UFID_MAX_STR          128
#define UFID_MAX_PATH         256
#define UFID_MAX_DESC         512
#define UFID_MAX_INQ          96
#define UFID_MAX_SENSE        64
#define UFID_MAX_NAND_ID      16
#define UFID_MAX_VENDOR_RAW   544

typedef enum {
    UFID_HEALTH_UNKNOWN = 0,
    UFID_HEALTH_OK,
    UFID_HEALTH_ROM_MODE,
    UFID_HEALTH_NO_MEDIA,
    UFID_HEALTH_DEGRADED
} ufid_health_t;

typedef struct {
    uint16_t vid;
    uint16_t pid;
    uint16_t bcd_device;
    int      busnum;
    int      devnum;
    char     devpath[64];
    char     sysfs_path[UFID_MAX_PATH];
    char     manufacturer[UFID_MAX_STR];
    char     product[UFID_MAX_STR];
    char     serial[UFID_MAX_STR];
    char     speed_mbps[32];
    char     max_power[32];
    char     usb_version[16];
    uint8_t  raw_descriptors[UFID_MAX_DESC];
    size_t   raw_descriptors_len;
} ufid_usb_info_t;

typedef struct {
    bool     has_block;
    char     name[32];
    char     dev_node[64];
    char     sg_node[64];
    uint64_t size_sectors;
    uint64_t size_bytes;
    bool     removable;
    bool     read_only;
    char     scsi_vendor[32];
    char     scsi_model[64];
    char     scsi_rev[16];
    char     scsi_state[32];
    int      scsi_level;
    uint64_t iorequest_cnt;
    uint64_t iodone_cnt;
    uint64_t ioerr_cnt;
    uint64_t iotmo_cnt;
    uint8_t  sysfs_inquiry[UFID_MAX_INQ];
    size_t   sysfs_inquiry_len;
} ufid_block_info_t;

typedef struct {
    bool    valid;
    uint8_t response_code;
    uint8_t sense_key;
    uint8_t asc;
    uint8_t ascq;
    uint8_t raw[UFID_MAX_SENSE];
    size_t  raw_len;
    char    description[160];
} ufid_sense_t;

typedef struct {
    bool         attempted;
    bool         permitted;
    int          open_errno;
    bool         inquiry_ok;
    uint8_t      inquiry_raw[UFID_MAX_INQ];
    size_t       inquiry_len;
    bool         tur_attempted;
    bool         tur_ready;
    ufid_sense_t tur_sense;
    bool         capacity_attempted;
    bool         capacity_ok;
    uint64_t     lba_count;
    uint32_t     block_size;
    ufid_sense_t capacity_sense;
} ufid_scsi_probe_t;

typedef struct {
    bool         attempted;
    bool         ok;
    char         driver[32];
    char         cdb_used[64];
    char         firmware_info[160];
    char         error_msg[160];
    ufid_sense_t sense;
    uint8_t      raw_response[UFID_MAX_VENDOR_RAW];
    size_t       raw_response_len;
} ufid_vendor_probe_t;

typedef struct {
    char vendor_family[64];
    char chip_guess[64];
    bool likely_rom_mode;
    bool vendor_probe_supported;
    char driver_name[32];
    char notes[256];
} ufid_controller_info_t;

typedef struct {
    bool    valid;
    uint8_t raw_id[UFID_MAX_NAND_ID];
    size_t  raw_id_len;
    uint8_t manufacturer_id;
    char    manufacturer[64];
    char    technology[64];
    char    density_hint[64];
    char    part_guess[128];
    char    source[64];
} ufid_nand_info_t;

typedef struct {
    ufid_health_t health;
    char          summary[160];
    char          detail[512];
    char          recommendation[512];
} ufid_diagnosis_t;

typedef struct {
    ufid_usb_info_t        usb;
    ufid_block_info_t      block;
    ufid_scsi_probe_t      scsi;
    ufid_vendor_probe_t    vendor_probe;
    ufid_controller_info_t controller;
    ufid_nand_info_t       nand;
    ufid_diagnosis_t       diagnosis;
} ufid_device_t;

const char *ufid_health_str(ufid_health_t h);

#endif /* UFID_H */
