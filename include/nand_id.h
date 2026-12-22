#ifndef UFID_NAND_ID_H
#define UFID_NAND_ID_H

#include "nand_db.h"
#include "ufid.h"

/*
 * Parse a hexadecimal NAND Flash ID string (e.g. "98de94937651" or "98 DE 94 93 76 51"
 * or "98:de:94:93:76:51") into raw bytes.
 * Returns number of bytes parsed (>0) or -1 on invalid input.
 */
int ufid_nand_parse_hex(const char *hex_str, uint8_t *out_bytes, size_t max_bytes);

/*
 * Return true if byte0 is a known JEDEC/ONFI NAND Flash manufacturer ID.
 */
bool ufid_nand_is_known_mfr(uint8_t mfr_id);

/*
 * Return human-readable manufacturer name for JEDEC/ONFI ID byte.
 */
const char *ufid_nand_mfr_name(uint8_t mfr_id);

/*
 * Decode raw NAND Flash ID bytes using optional external DB (may be NULL),
 * built-in known NAND part lookup, and JEDEC/ONFI structural heuristics.
 */
void ufid_nand_decode_ex(const uint8_t *raw_id, size_t len,
                         const ufid_nand_db_t *ext_db,
                         ufid_nand_info_t *out);

/* Convenience wrapper without external DB */
void ufid_nand_decode(const uint8_t *raw_id, size_t len, ufid_nand_info_t *out);

#endif /* UFID_NAND_ID_H */
