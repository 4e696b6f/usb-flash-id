#ifndef UFID_NAND_DB_H
#define UFID_NAND_DB_H

#include "ufid.h"

typedef struct {
    uint8_t id[UFID_MAX_NAND_ID];
    size_t  id_len;
    char    manufacturer[64];
    char    technology[64];
    char    density[64];
    char    part_name[128];
} ufid_nand_db_entry_t;

typedef struct {
    ufid_nand_db_entry_t *entries;
    size_t                count;
    size_t                capacity;
    char                  source_label[UFID_MAX_PATH];
} ufid_nand_db_t;

void ufid_nand_db_init(ufid_nand_db_t *db);
void ufid_nand_db_free(ufid_nand_db_t *db);

/*
 * Load external NAND database from a TSV file or iTXTech/fdfdb JSON file.
 * Format is auto-detected from content (leading '{' => fdfdb JSON, otherwise TSV).
 * Returns number of entries loaded (>= 0), or -1 on error.
 */
int ufid_nand_db_load_file(ufid_nand_db_t *db, const char *path);

/*
 * Parse an in-memory fdfdb JSON buffer (useful for unit tests and embedded data).
 * Returns number of entries added (>= 0), or -1 on error.
 */
int ufid_nand_db_parse_fdfdb_json(ufid_nand_db_t *db, const char *json, size_t len);

/*
 * Parse an in-memory TSV buffer (HEX_ID\tMFR\tTECH\tDENSITY\tPART).
 * Returns number of entries added (>= 0), or -1 on error.
 */
int ufid_nand_db_parse_tsv(ufid_nand_db_t *db, const char *tsv, size_t len);

/*
 * Auto-discover default database paths (./data/nand_db.tsv or ~/.config/usb-flash-id/nand_db.tsv).
 * Returns number of entries loaded (0 if no default file found).
 */
int ufid_nand_db_load_defaults(ufid_nand_db_t *db);

/*
 * Longest-prefix lookup in a loaded external database.
 * Returns pointer to best matching entry or NULL.
 */
const ufid_nand_db_entry_t *ufid_nand_db_lookup(const ufid_nand_db_t *db,
                                                const uint8_t *raw_id, size_t len);

#endif /* UFID_NAND_DB_H */
