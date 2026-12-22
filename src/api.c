#include "ufid_api.h"

#include "controller.h"
#include "nand_db.h"
#include "nand_id.h"
#include "output.h"
#include "scsi.h"
#include "sysfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *ufid_api_version(void) {
    return UFID_VERSION;
}

void ufid_free_string(char *ptr) {
    free(ptr);
}

static void load_db_helper(ufid_nand_db_t *db, const char *nand_db_path) {
    ufid_nand_db_init(db);
    if (nand_db_path && nand_db_path[0]) {
        ufid_nand_db_load_file(db, nand_db_path);
    } else {
        ufid_nand_db_load_defaults(db);
    }
}

char *ufid_scan_json(const char *filter_dev,
                     const char *nand_db_path,
                     bool        probe_vendor,
                     const char *force_driver,
                     bool        raw_hex) {
    ufid_device_t *devs = calloc(UFID_MAX_DEVICES, sizeof(ufid_device_t));
    if (!devs) return NULL;

    ufid_nand_db_t ext_db;
    load_db_helper(&ext_db, nand_db_path);

    int count = ufid_sysfs_scan(devs, UFID_MAX_DEVICES,
                                (filter_dev && filter_dev[0]) ? filter_dev : NULL);
    if (count < 0) {
        free(devs);
        ufid_nand_db_free(&ext_db);
        return NULL;
    }

    for (int i = 0; i < count; i++) {
        ufid_scsi_probe(&devs[i]);
        ufid_analyze_device(&devs[i]);
        if (probe_vendor) {
            ufid_run_vendor_probe(&devs[i],
                                  (force_driver && force_driver[0]) ? force_driver : NULL,
                                  ext_db.count > 0 ? &ext_db : NULL);
        }
    }

    char  *out_buf  = NULL;
    size_t out_size = 0;
    FILE  *mem      = open_memstream(&out_buf, &out_size);
    if (mem) {
        ufid_output_opts_t opts = { .json = true, .raw_hex = raw_hex, .use_color = false };
        ufid_print_devices(mem, devs, (size_t)count, &opts);
        fclose(mem);
    }

    free(devs);
    ufid_nand_db_free(&ext_db);
    return out_buf;
}

char *ufid_decode_nand_json(const char *hex_id, const char *nand_db_path) {
    if (!hex_id || !hex_id[0]) return NULL;

    uint8_t raw[UFID_MAX_NAND_ID];
    int n = ufid_nand_parse_hex(hex_id, raw, sizeof(raw));
    if (n <= 0) return NULL;

    ufid_nand_db_t ext_db;
    load_db_helper(&ext_db, nand_db_path);

    ufid_nand_info_t nand;
    ufid_nand_decode_ex(raw, (size_t)n, ext_db.count > 0 ? &ext_db : NULL, &nand);
    ufid_nand_db_free(&ext_db);

    char  *out_buf  = NULL;
    size_t out_size = 0;
    FILE  *mem      = open_memstream(&out_buf, &out_size);
    if (mem) {
        ufid_output_opts_t opts = { .json = true, .raw_hex = false, .use_color = false };
        ufid_print_nand_only(mem, &nand, &opts);
        fclose(mem);
    }
    return out_buf;
}
