#include "controller.h"
#include "nand_id.h"
#include "output.h"
#include "scsi.h"
#include "sysfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void print_usage(FILE *fp, const char *prog) {
    fprintf(fp,
            "usb-flash-id %s — Strictly read-only Linux USB flash drive & NAND ID diagnostics\n\n"
            "Usage:\n"
            "  %s [OPTIONS]\n\n"
            "Options:\n"
            "  -d, --device <dev>     Inspect only a specific block device (e.g. /dev/sda or sda)\n"
            "  -j, --json             Output machine-readable JSON\n"
            "  -r, --raw              Include raw hex dumps (USB descriptors & SCSI INQUIRY)\n"
            "      --no-color         Disable ANSI color output\n"
            "      --decode-id <hex>  Decode a raw NAND Flash ID hex string (e.g. 98de94937651)\n"
            "  -v, --version          Print version and exit\n"
            "  -h, --help             Show this help message\n",
            UFID_VERSION, prog);
}

int main(int argc, char **argv) {
    ufid_output_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.use_color = isatty(STDOUT_FILENO) ? true : false;

    const char *filter_dev    = NULL;
    const char *decode_id_arg = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(stdout, argv[0]);
            return 0;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
            printf("usb-flash-id %s (registered vendor drivers: %zu)\n",
                   UFID_VERSION, ufid_controller_driver_count());
            return 0;
        } else if (strcmp(argv[i], "-j") == 0 || strcmp(argv[i], "--json") == 0) {
            opts.json = true;
        } else if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "--raw") == 0) {
            opts.raw_hex = true;
        } else if (strcmp(argv[i], "--no-color") == 0) {
            opts.use_color = false;
        } else if (strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "--device") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: %s requires an argument\n", argv[i]);
                return 2;
            }
            filter_dev = argv[++i];
        } else if (strcmp(argv[i], "--decode-id") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --decode-id requires a hex string\n");
                return 2;
            }
            decode_id_arg = argv[++i];
        } else {
            fprintf(stderr, "Error: unknown option '%s'\n", argv[i]);
            print_usage(stderr, argv[0]);
            return 2;
        }
    }

    if (decode_id_arg) {
        uint8_t raw[UFID_MAX_NAND_ID];
        int n = ufid_nand_parse_hex(decode_id_arg, raw, sizeof(raw));
        if (n <= 0) {
            fprintf(stderr, "Error: invalid NAND Flash ID hex string '%s'\n", decode_id_arg);
            return 1;
        }
        ufid_nand_info_t nand;
        ufid_nand_decode(raw, (size_t)n, &nand);
        ufid_print_nand_only(stdout, &nand, &opts);
        return 0;
    }

    ufid_device_t *devs = calloc(UFID_MAX_DEVICES, sizeof(ufid_device_t));
    if (!devs) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }

    int count = ufid_sysfs_scan(devs, UFID_MAX_DEVICES, filter_dev);
    if (count < 0) {
        fprintf(stderr, "Error: failed to scan sysfs\n");
        free(devs);
        return 1;
    }

    for (int i = 0; i < count; i++) {
        ufid_scsi_probe(&devs[i]);
        ufid_analyze_device(&devs[i]);
    }

    ufid_print_devices(stdout, devs, (size_t)count, &opts);
    free(devs);
    return 0;
}
