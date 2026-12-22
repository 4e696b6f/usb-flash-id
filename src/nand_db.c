#include "nand_db.h"
#include "nand_id.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ufid_nand_db_init(ufid_nand_db_t *db) {
    if (!db) return;
    memset(db, 0, sizeof(*db));
}

void ufid_nand_db_free(ufid_nand_db_t *db) {
    if (!db) return;
    free(db->entries);
    memset(db, 0, sizeof(*db));
}

static bool db_push(ufid_nand_db_t *db, const ufid_nand_db_entry_t *entry) {
    if (db->count >= db->capacity) {
        size_t next_cap = db->capacity == 0 ? 64 : db->capacity * 2;
        ufid_nand_db_entry_t *p = realloc(db->entries, next_cap * sizeof(ufid_nand_db_entry_t));
        if (!p) return false;
        db->entries  = p;
        db->capacity = next_cap;
    }
    db->entries[db->count++] = *entry;
    return true;
}

static void trim_str(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == '\n' ||
                       s[len - 1] == ' '  || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
    char *p = s;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
}

int ufid_nand_db_parse_tsv(ufid_nand_db_t *db, const char *tsv, size_t len) {
    if (!db || !tsv) return -1;

    int added = 0;
    size_t pos = 0;
    while (pos < len) {
        size_t line_start = pos;
        while (pos < len && tsv[pos] != '\n') pos++;
        size_t line_len = pos - line_start;
        if (pos < len && tsv[pos] == '\n') pos++;

        char line[512];
        if (line_len >= sizeof(line)) line_len = sizeof(line) - 1;
        memcpy(line, tsv + line_start, line_len);
        line[line_len] = '\0';
        trim_str(line);

        if (line[0] == '\0' || line[0] == '#') continue;

        /* Split up to 5 tab-separated columns: HEX_ID, MFR, TECH, DENSITY, PART */
        char *cols[5] = { NULL, NULL, NULL, NULL, NULL };
        int ncol = 0;
        char *cur = line;
        while (ncol < 5 && cur != NULL) {
            cols[ncol++] = cur;
            char *tab = strchr(cur, '\t');
            if (tab) {
                *tab = '\0';
                cur = tab + 1;
            } else {
                cur = NULL;
            }
        }

        if (ncol < 2) continue;

        ufid_nand_db_entry_t e;
        memset(&e, 0, sizeof(e));
        int nbytes = ufid_nand_parse_hex(cols[0], e.id, sizeof(e.id));
        if (nbytes <= 0) continue;
        e.id_len = (size_t)nbytes;

        snprintf(e.manufacturer, sizeof(e.manufacturer), "%s", cols[1]);
        if (ncol >= 3) snprintf(e.technology, sizeof(e.technology), "%s", cols[2]);
        if (ncol >= 4) snprintf(e.density,    sizeof(e.density),    "%s", cols[3]);
        if (ncol >= 5) snprintf(e.part_name,  sizeof(e.part_name),  "%s", cols[4]);

        if (db_push(db, &e)) {
            added++;
        }
    }
    return added;
}

/* ---- Lightweight zero-dependency streaming parser for iTXTech/fdfdb JSON ---- */

typedef struct {
    const char *s;
    size_t      len;
    size_t      pos;
} jcur_t;

static void j_skip_ws(jcur_t *c) {
    while (c->pos < c->len && isspace((unsigned char)c->s[c->pos])) {
        c->pos++;
    }
}

static bool j_consume(jcur_t *c, char ch) {
    j_skip_ws(c);
    if (c->pos < c->len && c->s[c->pos] == ch) {
        c->pos++;
        return true;
    }
    return false;
}

static bool j_parse_string(jcur_t *c, char *out, size_t cap) {
    j_skip_ws(c);
    if (c->pos >= c->len || c->s[c->pos] != '"') return false;
    c->pos++;

    size_t w = 0;
    while (c->pos < c->len) {
        char ch = c->s[c->pos++];
        if (ch == '"') {
            if (out && cap > 0) out[w] = '\0';
            return true;
        }
        if (ch == '\\' && c->pos < c->len) {
            char esc = c->s[c->pos++];
            switch (esc) {
                case '"':  ch = '"';  break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/';  break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                default:   ch = esc;  break;
            }
        }
        if (out && w + 1 < cap) {
            out[w++] = ch;
        }
    }
    return false;
}

static bool j_skip_value(jcur_t *c);

static bool j_skip_array(jcur_t *c) {
    if (!j_consume(c, '[')) return false;
    j_skip_ws(c);
    if (j_consume(c, ']')) return true;
    for (;;) {
        if (!j_skip_value(c)) return false;
        j_skip_ws(c);
        if (j_consume(c, ',')) continue;
        return j_consume(c, ']');
    }
}

static bool j_skip_object(jcur_t *c) {
    if (!j_consume(c, '{')) return false;
    j_skip_ws(c);
    if (j_consume(c, '}')) return true;
    for (;;) {
        if (!j_parse_string(c, NULL, 0)) return false;
        if (!j_consume(c, ':')) return false;
        if (!j_skip_value(c)) return false;
        j_skip_ws(c);
        if (j_consume(c, ',')) continue;
        return j_consume(c, '}');
    }
}

static bool j_skip_value(jcur_t *c) {
    j_skip_ws(c);
    if (c->pos >= c->len) return false;
    char ch = c->s[c->pos];
    if (ch == '"') return j_parse_string(c, NULL, 0);
    if (ch == '{') return j_skip_object(c);
    if (ch == '[') return j_skip_array(c);
    /* primitive: number, true, false, null */
    while (c->pos < c->len && c->s[c->pos] != ',' && c->s[c->pos] != '}' &&
           c->s[c->pos] != ']' && !isspace((unsigned char)c->s[c->pos])) {
        c->pos++;
    }
    return true;
}

static bool j_parse_int(jcur_t *c, int *out) {
    j_skip_ws(c);
    if (c->pos >= c->len) return false;
    char buf[32];
    size_t w = 0;
    while (c->pos < c->len && w + 1 < sizeof(buf) &&
           (isdigit((unsigned char)c->s[c->pos]) || c->s[c->pos] == '-')) {
        buf[w++] = c->s[c->pos++];
    }
    if (w == 0) return false;
    buf[w] = '\0';
    *out = atoi(buf);
    return true;
}

/*
 * Parses iTXTech/fdfdb schema:
 * { "Vendor": { "PartNumber": { "id": [...], "fid": [...], "l": "node", "c": "TLC", "d": 8, "m": "..." } } }
 */
int ufid_nand_db_parse_fdfdb_json(ufid_nand_db_t *db, const char *json, size_t len) {
    if (!db || !json || len == 0) return -1;

    jcur_t c = { json, len, 0 };
    if (!j_consume(&c, '{')) return -1;

    int added = 0;
    j_skip_ws(&c);
    if (j_consume(&c, '}')) return 0;

    for (;;) {
        char vendor[64] = {0};
        if (!j_parse_string(&c, vendor, sizeof(vendor))) return -1;
        if (!j_consume(&c, ':')) return -1;

        j_skip_ws(&c);
        if (c.pos < c.len && c.s[c.pos] == '{') {
            c.pos++;
            j_skip_ws(&c);
            if (!j_consume(&c, '}')) {
                for (;;) {
                    char part[128] = {0};
                    if (!j_parse_string(&c, part, sizeof(part))) return -1;
                    if (!j_consume(&c, ':')) return -1;

                    j_skip_ws(&c);
                    if (c.pos < c.len && c.s[c.pos] == '{') {
                        c.pos++;
                        char ids[16][40];
                        size_t id_count = 0;
                        bool has_fid = false;
                        char node_str[32] = {0};
                        char cell_str[32] = {0};
                        char info_str[64] = {0};
                        int  dies = 0;

                        j_skip_ws(&c);
                        if (!j_consume(&c, '}')) {
                            for (;;) {
                                char key[32] = {0};
                                if (!j_parse_string(&c, key, sizeof(key))) return -1;
                                if (!j_consume(&c, ':')) return -1;

                                if (strcmp(key, "id") == 0 || strcmp(key, "fid") == 0) {
                                    bool is_fid = (strcmp(key, "fid") == 0);
                                    if (is_fid) {
                                        id_count = 0;
                                        has_fid = true;
                                    }
                                    if (!j_consume(&c, '[')) return -1;
                                    j_skip_ws(&c);
                                    if (!j_consume(&c, ']')) {
                                        for (;;) {
                                            char hex[40] = {0};
                                            if (!j_parse_string(&c, hex, sizeof(hex))) return -1;
                                            if ((!has_fid || is_fid) && id_count < 16) {
                                                snprintf(ids[id_count++], sizeof(ids[0]), "%s", hex);
                                            }
                                            if (j_consume(&c, ',')) continue;
                                            if (!j_consume(&c, ']')) return -1;
                                            break;
                                        }
                                    }
                                } else if (strcmp(key, "l") == 0) {
                                    j_parse_string(&c, node_str, sizeof(node_str));
                                } else if (strcmp(key, "c") == 0) {
                                    j_parse_string(&c, cell_str, sizeof(cell_str));
                                } else if (strcmp(key, "m") == 0) {
                                    j_parse_string(&c, info_str, sizeof(info_str));
                                } else if (strcmp(key, "d") == 0) {
                                    j_parse_int(&c, &dies);
                                } else {
                                    if (!j_skip_value(&c)) return -1;
                                }

                                if (j_consume(&c, ',')) continue;
                                if (!j_consume(&c, '}')) return -1;
                                break;
                            }
                        }

                        for (size_t k = 0; k < id_count; k++) {
                            ufid_nand_db_entry_t e;
                            memset(&e, 0, sizeof(e));
                            int nb = ufid_nand_parse_hex(ids[k], e.id, sizeof(e.id));
                            if (nb <= 0) continue;
                            e.id_len = (size_t)nb;
                            snprintf(e.manufacturer, sizeof(e.manufacturer), "%s", vendor);
                            if (cell_str[0] && node_str[0]) {
                                snprintf(e.technology, sizeof(e.technology), "%.28s (%.30s)", cell_str, node_str);
                            } else if (cell_str[0]) {
                                snprintf(e.technology, sizeof(e.technology), "%.63s", cell_str);
                            } else if (node_str[0]) {
                                snprintf(e.technology, sizeof(e.technology), "%.63s", node_str);
                            } else {
                                snprintf(e.technology, sizeof(e.technology), "Unknown");
                            }
                            if (dies > 0) {
                                snprintf(e.density, sizeof(e.density), "%d-die (%.44s)",
                                         dies, info_str[0] ? info_str : "fdfdb");
                            } else if (info_str[0]) {
                                snprintf(e.density, sizeof(e.density), "%.63s", info_str);
                            } else {
                                snprintf(e.density, sizeof(e.density), "See part spec");
                            }
                            snprintf(e.part_name, sizeof(e.part_name), "%s", part);
                            if (db_push(db, &e)) {
                                added++;
                            }
                        }
                    } else {
                        if (!j_skip_value(&c)) return -1;
                    }

                    if (j_consume(&c, ',')) continue;
                    if (!j_consume(&c, '}')) return -1;
                    break;
                }
            }
        } else {
            if (!j_skip_value(&c)) return -1;
        }

        if (j_consume(&c, ',')) continue;
        if (!j_consume(&c, '}')) return -1;
        break;
    }

    return added;
}

int ufid_nand_db_load_file(ufid_nand_db_t *db, const char *path) {
    if (!db || !path || path[0] == '\0') return -1;

    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    long fsize = ftell(fp);
    if (fsize < 0 || fsize > 16 * 1024 * 1024) { /* 16 MiB safety cap */
        fclose(fp);
        return -1;
    }
    rewind(fp);

    char *buf = malloc((size_t)fsize + 1);
    if (!buf) {
        fclose(fp);
        return -1;
    }
    size_t rd = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);
    buf[rd] = '\0';

    /* Auto-detect JSON vs TSV */
    size_t i = 0;
    while (i < rd && isspace((unsigned char)buf[i])) i++;

    int loaded = -1;
    if (i < rd && buf[i] == '{') {
        loaded = ufid_nand_db_parse_fdfdb_json(db, buf, rd);
    } else {
        loaded = ufid_nand_db_parse_tsv(db, buf, rd);
    }
    free(buf);

    if (loaded >= 0) {
        snprintf(db->source_label, sizeof(db->source_label), "%.*s",
                 (int)(sizeof(db->source_label) - 1), path);
    }
    return loaded;
}

int ufid_nand_db_load_defaults(ufid_nand_db_t *db) {
    if (!db) return 0;

    int total = 0;
    const char *candidates[5] = {
        "./data/nand_db.tsv",
        "/usr/local/share/usb-flash-id/nand_db.tsv",
        "/usr/share/usb-flash-id/nand_db.tsv",
        NULL,
        NULL
    };
    char home_tsv[UFID_MAX_PATH]  = {0};
    char home_json[UFID_MAX_PATH] = {0};

    const char *home = getenv("HOME");
    if (home && home[0]) {
        snprintf(home_tsv, sizeof(home_tsv), "%s/.config/usb-flash-id/nand_db.tsv", home);
        snprintf(home_json, sizeof(home_json), "%s/.config/usb-flash-id/fdfdb.json", home);
        candidates[3] = home_tsv;
        candidates[4] = home_json;
    }

    for (size_t i = 0; i < 5; i++) {
        if (!candidates[i]) continue;
        int n = ufid_nand_db_load_file(db, candidates[i]);
        if (n > 0) {
            total += n;
        }
    }
    return total;
}

const ufid_nand_db_entry_t *ufid_nand_db_lookup(const ufid_nand_db_t *db,
                                                const uint8_t *raw_id, size_t len) {
    if (!db || !raw_id || len == 0 || db->count == 0) return NULL;

    const ufid_nand_db_entry_t *best = NULL;
    size_t best_len = 0;

    for (size_t i = 0; i < db->count; i++) {
        const ufid_nand_db_entry_t *e = &db->entries[i];
        if (e->id_len > 0 && len >= e->id_len && e->id_len > best_len) {
            if (memcmp(raw_id, e->id, e->id_len) == 0) {
                best     = e;
                best_len = e->id_len;
            }
        }
    }
    return best;
}
