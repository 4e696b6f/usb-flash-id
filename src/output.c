#include "output.h"

#include <ctype.h>
#include <errno.h>
#include <string.h>

#define C_RESET  "\033[0m"
#define C_BOLD   "\033[1m"
#define C_DIM    "\033[2m"
#define C_RED    "\033[31m"
#define C_GREEN  "\033[32m"
#define C_YELLOW "\033[33m"
#define C_CYAN   "\033[36m"

static const char *col(const ufid_output_opts_t *opts, const char *code) {
    return (opts && opts->use_color) ? code : "";
}

static const char *health_color(const ufid_output_opts_t *opts, ufid_health_t h) {
    if (!opts || !opts->use_color) return "";
    switch (h) {
        case UFID_HEALTH_OK:       return C_GREEN;
        case UFID_HEALTH_ROM_MODE: return C_RED;
        case UFID_HEALTH_NO_MEDIA: return C_YELLOW;
        case UFID_HEALTH_DEGRADED: return C_YELLOW;
        default:                   return C_DIM;
    }
}

static void format_bytes(uint64_t bytes, char *out, size_t cap) {
    if (bytes == 0) {
        snprintf(out, cap, "0 B");
    } else if (bytes >= (1ULL << 30)) {
        snprintf(out, cap, "%.2f GiB (%llu B)", (double)bytes / (double)(1ULL << 30),
                 (unsigned long long)bytes);
    } else if (bytes >= (1ULL << 20)) {
        snprintf(out, cap, "%.2f MiB (%llu B)", (double)bytes / (double)(1ULL << 20),
                 (unsigned long long)bytes);
    } else if (bytes >= (1ULL << 10)) {
        snprintf(out, cap, "%.2f KiB (%llu B)", (double)bytes / (double)(1ULL << 10),
                 (unsigned long long)bytes);
    } else {
        snprintf(out, cap, "%llu B", (unsigned long long)bytes);
    }
}

static void print_hex_dump(FILE *fp, const char *indent, const uint8_t *buf, size_t len) {
    for (size_t off = 0; off < len; off += 16) {
        fprintf(fp, "%s%04zx: ", indent, off);
        for (size_t i = 0; i < 16; i++) {
            if (off + i < len) {
                fprintf(fp, "%02x ", buf[off + i]);
            } else {
                fprintf(fp, "   ");
            }
            if (i == 7) fputc(' ', fp);
        }
        fprintf(fp, " |");
        for (size_t i = 0; i < 16 && off + i < len; i++) {
            uint8_t b = buf[off + i];
            fputc((b >= 32 && b < 127) ? (char)b : '.', fp);
        }
        fprintf(fp, "|\n");
    }
}

static void print_hex_inline(FILE *fp, const uint8_t *buf, size_t len, const char *sep) {
    for (size_t i = 0; i < len; i++) {
        if (i > 0 && sep) fputs(sep, fp);
        fprintf(fp, "%02X", buf[i]);
    }
}

void ufid_json_print_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            switch (*p) {
                case '"':  fputs("\\\"", fp); break;
                case '\\': fputs("\\\\", fp); break;
                case '\b': fputs("\\b", fp);  break;
                case '\f': fputs("\\f", fp);  break;
                case '\n': fputs("\\n", fp);  break;
                case '\r': fputs("\\r", fp);  break;
                case '\t': fputs("\\t", fp);  break;
                default:
                    if (*p < 0x20) {
                        fprintf(fp, "\\u%04x", *p);
                    } else {
                        fputc(*p, fp);
                    }
                    break;
            }
        }
    }
    fputc('"', fp);
}

static void json_print_hex(FILE *fp, const uint8_t *buf, size_t len) {
    fputc('"', fp);
    for (size_t i = 0; i < len; i++) {
        fprintf(fp, "%02x", buf[i]);
    }
    fputc('"', fp);
}

static void json_print_sense(FILE *fp, const ufid_sense_t *s) {
    if (!s || !s->valid) {
        fputs("null", fp);
        return;
    }
    fprintf(fp, "{\"response_code\":\"0x%02x\",\"sense_key\":\"0x%02x\","
                "\"asc\":\"0x%02x\",\"ascq\":\"0x%02x\",\"description\":",
            s->response_code, s->sense_key, s->asc, s->ascq);
    ufid_json_print_escaped(fp, s->description);
    fputc('}', fp);
}

static void json_print_nand(FILE *fp, const ufid_nand_info_t *n) {
    if (!n || n->raw_id_len == 0) {
        fputs("null", fp);
        return;
    }
    fputs("{\"valid\":", fp);
    fputs(n->valid ? "true" : "false", fp);
    fputs(",\"raw_hex\":", fp);
    json_print_hex(fp, n->raw_id, n->raw_id_len);
    fprintf(fp, ",\"manufacturer_id\":\"0x%02x\",\"manufacturer\":", n->manufacturer_id);
    ufid_json_print_escaped(fp, n->manufacturer);
    fputs(",\"technology\":", fp);
    ufid_json_print_escaped(fp, n->technology);
    fputs(",\"density_hint\":", fp);
    ufid_json_print_escaped(fp, n->density_hint);
    fputs(",\"part_guess\":", fp);
    ufid_json_print_escaped(fp, n->part_guess);
    fputs(",\"source\":", fp);
    ufid_json_print_escaped(fp, n->source);
    fputc('}', fp);
}

static void print_devices_json(FILE *fp, const ufid_device_t *devs, size_t count, const ufid_output_opts_t *opts) {
    fprintf(fp, "{\n  \"tool\": \"usb-flash-id\",\n  \"version\": \"%s\",\n  \"devices\": [\n", UFID_VERSION);
    for (size_t i = 0; i < count; i++) {
        const ufid_device_t *d = &devs[i];
        fputs("    {\n", fp);

        /* USB */
        fprintf(fp, "      \"usb\": {\n");
        fprintf(fp, "        \"vid\": \"%04x\",\n", d->usb.vid);
        fprintf(fp, "        \"pid\": \"%04x\",\n", d->usb.pid);
        fprintf(fp, "        \"bcd_device\": \"%04x\",\n", d->usb.bcd_device);
        fprintf(fp, "        \"busnum\": %d,\n", d->usb.busnum);
        fprintf(fp, "        \"devnum\": %d,\n", d->usb.devnum);
        fputs("        \"devpath\": ", fp); ufid_json_print_escaped(fp, d->usb.devpath); fputs(",\n", fp);
        fputs("        \"manufacturer\": ", fp); ufid_json_print_escaped(fp, d->usb.manufacturer); fputs(",\n", fp);
        fputs("        \"product\": ", fp); ufid_json_print_escaped(fp, d->usb.product); fputs(",\n", fp);
        fputs("        \"serial\": ", fp); ufid_json_print_escaped(fp, d->usb.serial); fputs(",\n", fp);
        fputs("        \"speed_mbps\": ", fp); ufid_json_print_escaped(fp, d->usb.speed_mbps); fputs(",\n", fp);
        fputs("        \"max_power\": ", fp); ufid_json_print_escaped(fp, d->usb.max_power);
        if (opts && opts->raw_hex) {
            fputs(",\n        \"raw_descriptors_hex\": ", fp);
            json_print_hex(fp, d->usb.raw_descriptors, d->usb.raw_descriptors_len);
        }
        fputs("\n      },\n", fp);

        /* Block */
        fprintf(fp, "      \"block\": {\n");
        fprintf(fp, "        \"has_block\": %s,\n", d->block.has_block ? "true" : "false");
        fputs("        \"name\": ", fp); ufid_json_print_escaped(fp, d->block.name); fputs(",\n", fp);
        fputs("        \"dev_node\": ", fp); ufid_json_print_escaped(fp, d->block.dev_node); fputs(",\n", fp);
        fputs("        \"sg_node\": ", fp); ufid_json_print_escaped(fp, d->block.sg_node); fputs(",\n", fp);
        fprintf(fp, "        \"size_sectors\": %llu,\n", (unsigned long long)d->block.size_sectors);
        fprintf(fp, "        \"size_bytes\": %llu,\n", (unsigned long long)d->block.size_bytes);
        fprintf(fp, "        \"removable\": %s,\n", d->block.removable ? "true" : "false");
        fprintf(fp, "        \"read_only\": %s,\n", d->block.read_only ? "true" : "false");
        fputs("        \"scsi_vendor\": ", fp); ufid_json_print_escaped(fp, d->block.scsi_vendor); fputs(",\n", fp);
        fputs("        \"scsi_model\": ", fp); ufid_json_print_escaped(fp, d->block.scsi_model); fputs(",\n", fp);
        fputs("        \"scsi_rev\": ", fp); ufid_json_print_escaped(fp, d->block.scsi_rev); fputs(",\n", fp);
        fputs("        \"scsi_state\": ", fp); ufid_json_print_escaped(fp, d->block.scsi_state); fputs(",\n", fp);
        fprintf(fp, "        \"iorequest_cnt\": %llu,\n", (unsigned long long)d->block.iorequest_cnt);
        fprintf(fp, "        \"iodone_cnt\": %llu,\n", (unsigned long long)d->block.iodone_cnt);
        fprintf(fp, "        \"ioerr_cnt\": %llu,\n", (unsigned long long)d->block.ioerr_cnt);
        fprintf(fp, "        \"iotmo_cnt\": %llu", (unsigned long long)d->block.iotmo_cnt);
        if (opts && opts->raw_hex) {
            fputs(",\n        \"sysfs_inquiry_hex\": ", fp);
            json_print_hex(fp, d->block.sysfs_inquiry, d->block.sysfs_inquiry_len);
        }
        fputs("\n      },\n", fp);

        /* Live SG_IO probe */
        fprintf(fp, "      \"scsi_sg_io\": {\n");
        fprintf(fp, "        \"attempted\": %s,\n", d->scsi.attempted ? "true" : "false");
        fprintf(fp, "        \"permitted\": %s,\n", d->scsi.permitted ? "true" : "false");
        fprintf(fp, "        \"open_errno\": %d,\n", d->scsi.open_errno);
        fprintf(fp, "        \"inquiry_ok\": %s,\n", d->scsi.inquiry_ok ? "true" : "false");
        fprintf(fp, "        \"tur_ready\": %s,\n", d->scsi.tur_ready ? "true" : "false");
        fputs("        \"tur_sense\": ", fp); json_print_sense(fp, &d->scsi.tur_sense); fputs(",\n", fp);
        fprintf(fp, "        \"capacity_ok\": %s,\n", d->scsi.capacity_ok ? "true" : "false");
        fprintf(fp, "        \"lba_count\": %llu,\n", (unsigned long long)d->scsi.lba_count);
        fprintf(fp, "        \"block_size\": %u,\n", d->scsi.block_size);
        fputs("        \"capacity_sense\": ", fp); json_print_sense(fp, &d->scsi.capacity_sense);
        fputs("\n      },\n", fp);

        /* Vendor probe */
        fprintf(fp, "      \"vendor_probe\": {\n");
        fprintf(fp, "        \"attempted\": %s,\n", d->vendor_probe.attempted ? "true" : "false");
        fprintf(fp, "        \"ok\": %s,\n", d->vendor_probe.ok ? "true" : "false");
        fputs("        \"driver\": ", fp); ufid_json_print_escaped(fp, d->vendor_probe.driver); fputs(",\n", fp);
        fputs("        \"cdb_used\": ", fp); ufid_json_print_escaped(fp, d->vendor_probe.cdb_used); fputs(",\n", fp);
        fputs("        \"firmware_info\": ", fp); ufid_json_print_escaped(fp, d->vendor_probe.firmware_info); fputs(",\n", fp);
        fputs("        \"error\": ", fp); ufid_json_print_escaped(fp, d->vendor_probe.error_msg); fputs(",\n", fp);
        fputs("        \"sense\": ", fp); json_print_sense(fp, &d->vendor_probe.sense);
        if (opts && opts->raw_hex && d->vendor_probe.raw_response_len > 0) {
            fputs(",\n        \"raw_response_hex\": ", fp);
            json_print_hex(fp, d->vendor_probe.raw_response, d->vendor_probe.raw_response_len);
        }
        fputs("\n      },\n", fp);

        /* Controller */
        fprintf(fp, "      \"controller\": {\n");
        fputs("        \"vendor_family\": ", fp); ufid_json_print_escaped(fp, d->controller.vendor_family); fputs(",\n", fp);
        fputs("        \"chip_guess\": ", fp); ufid_json_print_escaped(fp, d->controller.chip_guess); fputs(",\n", fp);
        fprintf(fp, "        \"likely_rom_mode\": %s,\n", d->controller.likely_rom_mode ? "true" : "false");
        fprintf(fp, "        \"vendor_probe_supported\": %s,\n", d->controller.vendor_probe_supported ? "true" : "false");
        fputs("        \"driver_name\": ", fp); ufid_json_print_escaped(fp, d->controller.driver_name); fputs(",\n", fp);
        fputs("        \"notes\": ", fp); ufid_json_print_escaped(fp, d->controller.notes);
        fputs("\n      },\n", fp);

        /* NAND */
        fputs("      \"nand\": ", fp);
        json_print_nand(fp, &d->nand);
        fputs(",\n", fp);

        /* Diagnosis */
        fprintf(fp, "      \"diagnosis\": {\n");
        fputs("        \"health\": ", fp); ufid_json_print_escaped(fp, ufid_health_str(d->diagnosis.health)); fputs(",\n", fp);
        fputs("        \"summary\": ", fp); ufid_json_print_escaped(fp, d->diagnosis.summary); fputs(",\n", fp);
        fputs("        \"detail\": ", fp); ufid_json_print_escaped(fp, d->diagnosis.detail); fputs(",\n", fp);
        fputs("        \"recommendation\": ", fp); ufid_json_print_escaped(fp, d->diagnosis.recommendation);
        fputs("\n      }\n", fp);

        fprintf(fp, "    }%s\n", (i + 1 < count) ? "," : "");
    }
    fputs("  ]\n}\n", fp);
}

static void print_devices_human(FILE *fp, const ufid_device_t *devs, size_t count, const ufid_output_opts_t *opts) {
    if (count == 0) {
        fprintf(fp, "No USB mass-storage / flash-controller devices found.\n");
        return;
    }

    for (size_t i = 0; i < count; i++) {
        const ufid_device_t *d = &devs[i];
        char cap_buf[64];
        format_bytes(d->block.size_bytes, cap_buf, sizeof(cap_buf));

        fprintf(fp, "%s=== USB Flash Device #%zu: %s (%04x:%04x) ===%s\n",
                col(opts, C_BOLD), i + 1,
                d->block.has_block ? d->block.dev_node : d->usb.devpath,
                d->usb.vid, d->usb.pid,
                col(opts, C_RESET));

        fprintf(fp, "  %sStatus:%s      %s[%s]%s %s\n",
                col(opts, C_BOLD), col(opts, C_RESET),
                health_color(opts, d->diagnosis.health),
                ufid_health_str(d->diagnosis.health),
                col(opts, C_RESET),
                d->diagnosis.summary);

        fprintf(fp, "  %sUSB:%s         Bus %03d Dev %03d (port %s) | USB %s | %s Mbps | MaxPower %s\n",
                col(opts, C_CYAN), col(opts, C_RESET),
                d->usb.busnum, d->usb.devnum, d->usb.devpath,
                d->usb.usb_version[0] ? d->usb.usb_version : "?",
                d->usb.speed_mbps[0] ? d->usb.speed_mbps : "?",
                d->usb.max_power[0] ? d->usb.max_power : "?");

        fprintf(fp, "               VID:PID %04x:%04x (bcdDevice %04x) | Mfr: \"%s\" | Prod: \"%s\" | Serial: %s\n",
                d->usb.vid, d->usb.pid, d->usb.bcd_device,
                d->usb.manufacturer[0] ? d->usb.manufacturer : "-",
                d->usb.product[0] ? d->usb.product : "-",
                d->usb.serial[0] ? d->usb.serial : "<missing>");

        fprintf(fp, "  %sController:%s  %s | %s%s",
                col(opts, C_CYAN), col(opts, C_RESET),
                d->controller.vendor_family,
                d->controller.chip_guess,
                d->controller.likely_rom_mode ? " [ROM-MODE]" : "");
        if (d->controller.vendor_probe_supported) {
            fprintf(fp, " (driver: %s)", d->controller.driver_name);
        }
        fputc('\n', fp);
        if (d->controller.notes[0]) {
            fprintf(fp, "               %s%s%s\n", col(opts, C_DIM), d->controller.notes, col(opts, C_RESET));
        }

        if (d->block.has_block) {
            fprintf(fp, "  %sBlock/SCSI:%s  %s%s%s | Capacity: %s | Removable: %s | RO: %s\n",
                    col(opts, C_CYAN), col(opts, C_RESET),
                    d->block.dev_node,
                    d->block.sg_node[0] ? " / " : "",
                    d->block.sg_node[0] ? d->block.sg_node : "",
                    cap_buf,
                    d->block.removable ? "yes" : "no",
                    d->block.read_only ? "yes" : "no");
            fprintf(fp, "               SCSI: \"%s\" / \"%s\" rev \"%s\" (state=%s, ANSI=%d)\n",
                    d->block.scsi_vendor[0] ? d->block.scsi_vendor : "-",
                    d->block.scsi_model[0] ? d->block.scsi_model : "-",
                    d->block.scsi_rev[0] ? d->block.scsi_rev : "-",
                    d->block.scsi_state[0] ? d->block.scsi_state : "-",
                    d->block.scsi_level);
            fprintf(fp, "               I/O Counters: req=%llu done=%llu err=%llu timeout=%llu\n",
                    (unsigned long long)d->block.iorequest_cnt,
                    (unsigned long long)d->block.iodone_cnt,
                    (unsigned long long)d->block.ioerr_cnt,
                    (unsigned long long)d->block.iotmo_cnt);
        } else {
            fprintf(fp, "  %sBlock/SCSI:%s  <no block device attached>\n",
                    col(opts, C_CYAN), col(opts, C_RESET));
        }

        if (d->scsi.attempted) {
            if (!d->scsi.permitted) {
                fprintf(fp, "  %sSG_IO Probe:%s skipped (%s — run with sudo for live SCSI Sense/Capacity probing)\n",
                        col(opts, C_CYAN), col(opts, C_RESET), strerror(d->scsi.open_errno));
            } else {
                fprintf(fp, "  %sSG_IO Probe:%s INQUIRY=%s | TUR=%s | READ_CAP=%s",
                        col(opts, C_CYAN), col(opts, C_RESET),
                        d->scsi.inquiry_ok ? "OK" : "FAIL",
                        d->scsi.tur_ready ? "READY" : "NOT_READY",
                        d->scsi.capacity_ok ? "OK" : "FAIL");
                if (d->scsi.capacity_ok) {
                    fprintf(fp, " (%llu LBAs x %u B)",
                            (unsigned long long)d->scsi.lba_count, d->scsi.block_size);
                }
                fputc('\n', fp);
                if (d->scsi.tur_sense.valid) {
                    fprintf(fp, "               TUR Sense: %s\n", d->scsi.tur_sense.description);
                }
                if (d->scsi.capacity_sense.valid) {
                    fprintf(fp, "               CAP Sense: %s\n", d->scsi.capacity_sense.description);
                }
            }
        }

        if (d->vendor_probe.attempted) {
            fprintf(fp, "  %sVendorProbe:%s driver=%s | status=%s%s%s\n",
                    col(opts, C_CYAN), col(opts, C_RESET),
                    d->vendor_probe.driver[0] ? d->vendor_probe.driver : "-",
                    d->vendor_probe.ok ? "OK" : "FAIL",
                    d->vendor_probe.cdb_used[0] ? " | CDB: " : "",
                    d->vendor_probe.cdb_used[0] ? d->vendor_probe.cdb_used : "");
            if (d->vendor_probe.firmware_info[0]) {
                fprintf(fp, "               Info: %s\n", d->vendor_probe.firmware_info);
            }
            if (d->vendor_probe.error_msg[0]) {
                fprintf(fp, "               Error: %s\n", d->vendor_probe.error_msg);
            }
            if (d->vendor_probe.sense.valid) {
                fprintf(fp, "               Sense: %s\n", d->vendor_probe.sense.description);
            }
        }

        if (d->nand.raw_id_len > 0) {
            fprintf(fp, "  %sNAND Flash:%s  ", col(opts, C_CYAN), col(opts, C_RESET));
            print_hex_inline(fp, d->nand.raw_id, d->nand.raw_id_len, " ");
            fprintf(fp, " -> %s | %s | %s [%s]\n",
                    d->nand.manufacturer,
                    d->nand.technology[0] ? d->nand.technology : "-",
                    d->nand.part_guess,
                    d->nand.source);
        }

        fprintf(fp, "  %sDiagnosis:%s   %s\n", col(opts, C_BOLD), col(opts, C_RESET), d->diagnosis.detail);
        fprintf(fp, "  %sAdvice:%s      %s\n", col(opts, C_BOLD), col(opts, C_RESET), d->diagnosis.recommendation);

        if (opts && opts->raw_hex) {
            if (d->usb.raw_descriptors_len > 0) {
                fprintf(fp, "  %sRaw USB Descriptors (%zu bytes):%s\n",
                        col(opts, C_DIM), d->usb.raw_descriptors_len, col(opts, C_RESET));
                print_hex_dump(fp, "    ", d->usb.raw_descriptors, d->usb.raw_descriptors_len);
            }
            const uint8_t *inq = d->scsi.inquiry_ok ? d->scsi.inquiry_raw : d->block.sysfs_inquiry;
            size_t inq_len     = d->scsi.inquiry_ok ? d->scsi.inquiry_len : d->block.sysfs_inquiry_len;
            if (inq_len > 0) {
                fprintf(fp, "  %sRaw SCSI INQUIRY (%zu bytes):%s\n",
                        col(opts, C_DIM), inq_len, col(opts, C_RESET));
                print_hex_dump(fp, "    ", inq, inq_len);
            }
            if (d->vendor_probe.raw_response_len > 0) {
                size_t show = d->vendor_probe.raw_response_len > 128 ? 128 : d->vendor_probe.raw_response_len;
                fprintf(fp, "  %sRaw Vendor Probe Response (first %zu of %zu bytes):%s\n",
                        col(opts, C_DIM), show, d->vendor_probe.raw_response_len, col(opts, C_RESET));
                print_hex_dump(fp, "    ", d->vendor_probe.raw_response, show);
            }
        }

        if (i + 1 < count) fputc('\n', fp);
    }
}

void ufid_print_devices(FILE *fp, const ufid_device_t *devs, size_t count, const ufid_output_opts_t *opts) {
    if (opts && opts->json) {
        print_devices_json(fp, devs, count, opts);
    } else {
        print_devices_human(fp, devs, count, opts);
    }
}

void ufid_print_nand_only(FILE *fp, const ufid_nand_info_t *nand, const ufid_output_opts_t *opts) {
    if (opts && opts->json) {
        fputs("{\n  \"tool\": \"usb-flash-id\",\n  \"version\": \"" UFID_VERSION "\",\n  \"nand\": ", fp);
        json_print_nand(fp, nand);
        fputs("\n}\n", fp);
        return;
    }

    fprintf(fp, "%s=== NAND Flash ID Decode ===%s\n", col(opts, C_BOLD), col(opts, C_RESET));
    fprintf(fp, "  Raw ID:       ");
    print_hex_inline(fp, nand->raw_id, nand->raw_id_len, " ");
    fprintf(fp, " (%zu bytes)\n", nand->raw_id_len);
    fprintf(fp, "  Valid:        %s\n", nand->valid ? "yes" : "no");
    fprintf(fp, "  Manufacturer: %s (0x%02X)\n", nand->manufacturer, nand->manufacturer_id);
    fprintf(fp, "  Technology:   %s\n", nand->technology[0] ? nand->technology : "-");
    fprintf(fp, "  Density:      %s\n", nand->density_hint[0] ? nand->density_hint : "-");
    fprintf(fp, "  Part Guess:   %s\n", nand->part_guess[0] ? nand->part_guess : "-");
    fprintf(fp, "  Source:       %s\n", nand->source[0] ? nand->source : "-");
}
