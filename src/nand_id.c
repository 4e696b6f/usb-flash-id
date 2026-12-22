#include "nand_id.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t     id;
    const char *name;
} nand_mfr_t;

static const nand_mfr_t g_mfrs[] = {
    { 0x01, "Spansion / Cypress / AMD" },
    { 0x20, "STMicroelectronics / Numonyx" },
    { 0x2C, "Micron" },
    { 0x45, "SanDisk / Western Digital" },
    { 0x89, "Intel" },
    { 0x92, "Etron" },
    { 0x98, "Toshiba / Kioxia" },
    { 0x9B, "YMTC (Yangtze Memory)" },
    { 0xAD, "SK Hynix" },
    { 0xB5, "SpecTek (Micron)" },
    { 0xC2, "Macronix" },
    { 0xC8, "ESMT / GigaDevice" },
    { 0xEC, "Samsung" },
    { 0xEF, "Winbond" },
    { 0x00, NULL }
};

typedef struct {
    uint8_t     prefix[6];
    size_t      prefix_len;
    const char *technology;
    const char *density;
    const char *part_name;
} nand_part_entry_t;

/* Built-in fallback DB (used when no external DB matches) */
static const nand_part_entry_t g_known_parts[] = {
    { { 0x98, 0xDE, 0x94, 0x93, 0x76, 0x51 }, 6, "MLC (15nm)",       "64 Gbit (8 GiB)",   "Toshiba/Kioxia TC58NVG6DDKTA00" },
    { { 0x98, 0x3C, 0x98, 0xB3, 0x76, 0x72 }, 6, "3D TLC (BiCS3)",   "256 Gbit (32 GiB)", "Toshiba/Kioxia TH58TFG9T23BA4C" },
    { { 0x98, 0x3E, 0x98, 0xB3, 0x76, 0x72 }, 6, "3D TLC (BiCS3)",   "512 Gbit (64 GiB)", "Toshiba/Kioxia BiCS3 64GiB TLC" },
    { { 0x45, 0xDE, 0x94, 0x93, 0x76, 0x50 }, 6, "MLC (19nm)",       "64 Gbit (8 GiB)",   "SanDisk SDTNRGAMA-008G" },
    { { 0x45, 0x3E, 0x98, 0xB3, 0x76, 0x72 }, 6, "3D TLC (BiCS3)",   "512 Gbit (64 GiB)", "SanDisk BiCS3 64GiB TLC" },
    { { 0xEC, 0xDE, 0xD5, 0x7A, 0x58, 0x43 }, 6, "MLC (21nm)",       "64 Gbit (8 GiB)",   "Samsung K9GBG08U0B" },
    { { 0xEC, 0xD7, 0x94, 0x7E, 0x64, 0x44 }, 6, "MLC (21nm)",       "32 Gbit (4 GiB)",   "Samsung K9GBG08U0A" },
    { { 0xAD, 0xDE, 0x94, 0xEB, 0x74, 0x44 }, 6, "MLC (16nm)",       "64 Gbit (8 GiB)",   "SK Hynix H27UCG8T2ETR" },
    { { 0xAD, 0x3A, 0x18, 0xA3, 0x61, 0x25 }, 6, "3D TLC (72L)",     "256 Gbit (32 GiB)", "SK Hynix H25BFT8A1M8R" },
    { { 0x2C, 0x64, 0x44, 0x4B, 0xA9, 0x00 }, 5, "MLC (20nm)",       "64 Gbit (8 GiB)",   "Micron MT29F64G08CBABA" },
    { { 0x2C, 0x84, 0x64, 0x3C, 0xA5, 0x00 }, 5, "3D TLC (32L)",     "384 Gbit (48 GiB)", "Micron MT29F384G08EBHBB" },
    { { 0x89, 0x84, 0x64, 0x3C, 0xA5, 0x00 }, 5, "3D TLC (32L)",     "384 Gbit (48 GiB)", "Intel PF29F04T2ALCQH1 (L06B)" },
    { { 0x9B, 0xC4, 0x28, 0x49, 0x20, 0x00 }, 5, "3D TLC (64L)",     "256 Gbit (32 GiB)", "YMTC YMN08TE1B1HC3B" }
};

static int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

int ufid_nand_parse_hex(const char *hex_str, uint8_t *out_bytes, size_t max_bytes) {
    if (!hex_str || !out_bytes || max_bytes == 0) {
        return -1;
    }

    size_t count = 0;
    const char *p = hex_str;
    while (*p != '\0') {
        if (*p == ' ' || *p == '\t' || *p == ':' || *p == '-' || *p == ',') {
            p++;
            continue;
        }
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
            p += 2;
            continue;
        }
        int hi = hex_nibble(p[0]);
        int lo = hex_nibble(p[1]);
        if (hi < 0 || lo < 0) {
            return -1;
        }
        if (count >= max_bytes) {
            return -1;
        }
        out_bytes[count++] = (uint8_t)((hi << 4) | lo);
        p += 2;
    }

    return count > 0 ? (int)count : -1;
}

bool ufid_nand_is_known_mfr(uint8_t mfr_id) {
    for (size_t i = 0; g_mfrs[i].name != NULL; i++) {
        if (g_mfrs[i].id == mfr_id) {
            return true;
        }
    }
    return false;
}

const char *ufid_nand_mfr_name(uint8_t mfr_id) {
    for (size_t i = 0; g_mfrs[i].name != NULL; i++) {
        if (g_mfrs[i].id == mfr_id) {
            return g_mfrs[i].name;
        }
    }
    return "Unknown";
}

static const char *decode_cell_hint(uint8_t byte2) {
    switch ((byte2 >> 2) & 0x03) {
        case 0: return "SLC (1 bit/cell, heuristic)";
        case 1: return "MLC (2 bit/cell, heuristic)";
        case 2: return "TLC (3 bit/cell, heuristic)";
        case 3: return "QLC (4 bit/cell, heuristic)";
        default: return "Unknown";
    }
}

void ufid_nand_decode_ex(const uint8_t *raw_id, size_t len,
                         const ufid_nand_db_t *ext_db,
                         ufid_nand_info_t *out) {
    memset(out, 0, sizeof(*out));
    if (!raw_id || len == 0) {
        return;
    }

    bool all_zero = true;
    bool all_ff   = true;
    for (size_t i = 0; i < len; i++) {
        if (raw_id[i] != 0x00) all_zero = false;
        if (raw_id[i] != 0xFF) all_ff   = false;
    }

    size_t copy_len = len > sizeof(out->raw_id) ? sizeof(out->raw_id) : len;
    memcpy(out->raw_id, raw_id, copy_len);
    out->raw_id_len      = copy_len;
    out->manufacturer_id = raw_id[0];

    if (all_zero || all_ff) {
        out->valid = false;
        snprintf(out->manufacturer, sizeof(out->manufacturer), "No NAND response (all 0x%02x)", raw_id[0]);
        snprintf(out->part_guess,   sizeof(out->part_guess),   "Unresponsive / disconnected NAND");
        snprintf(out->source,       sizeof(out->source),       "bus-check");
        return;
    }

    out->valid = true;
    snprintf(out->manufacturer, sizeof(out->manufacturer), "%s", ufid_nand_mfr_name(raw_id[0]));

    /* 1. External DB lookup (longest-prefix match) */
    if (ext_db) {
        const ufid_nand_db_entry_t *e = ufid_nand_db_lookup(ext_db, raw_id, len);
        if (e) {
            if (e->manufacturer[0]) {
                snprintf(out->manufacturer, sizeof(out->manufacturer), "%.*s",
                         (int)(sizeof(out->manufacturer) - 1), e->manufacturer);
            }
            snprintf(out->technology,   sizeof(out->technology),   "%.*s",
                     (int)(sizeof(out->technology) - 1), e->technology);
            snprintf(out->density_hint, sizeof(out->density_hint), "%.*s",
                     (int)(sizeof(out->density_hint) - 1), e->density);
            snprintf(out->part_guess,   sizeof(out->part_guess),   "%.*s",
                     (int)(sizeof(out->part_guess) - 1), e->part_name);
            snprintf(out->source, sizeof(out->source), "external-db");
            return;
        }
    }

    /* 2. Built-in DB fallback */
    size_t db_count = sizeof(g_known_parts) / sizeof(g_known_parts[0]);
    for (size_t i = 0; i < db_count; i++) {
        const nand_part_entry_t *e = &g_known_parts[i];
        if (len >= e->prefix_len && memcmp(raw_id, e->prefix, e->prefix_len) == 0) {
            snprintf(out->technology,   sizeof(out->technology),   "%s", e->technology);
            snprintf(out->density_hint, sizeof(out->density_hint), "%s", e->density);
            snprintf(out->part_guess,   sizeof(out->part_guess),   "%s", e->part_name);
            snprintf(out->source,       sizeof(out->source),       "builtin-db");
            return;
        }
    }

    /* 3. Structural JEDEC heuristic fallback */
    if (len >= 3) {
        snprintf(out->technology, sizeof(out->technology), "%s", decode_cell_hint(raw_id[2]));
    } else {
        snprintf(out->technology, sizeof(out->technology), "Unknown");
    }
    snprintf(out->density_hint, sizeof(out->density_hint), "Unknown (try --nand-db with fdfdb)");
    snprintf(out->part_guess,   sizeof(out->part_guess),   "Unlisted %s NAND (ID 0x%02x 0x%02x)",
             out->manufacturer, raw_id[0], len >= 2 ? raw_id[1] : 0);
    snprintf(out->source,       sizeof(out->source),       "jedec-heuristic");
}

void ufid_nand_decode(const uint8_t *raw_id, size_t len, ufid_nand_info_t *out) {
    ufid_nand_decode_ex(raw_id, len, NULL, out);
}
