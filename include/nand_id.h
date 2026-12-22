#ifndef UFID_NAND_ID_H
#define UFID_NAND_ID_H

#include "ufid.h"

/*
 * Parse a hexadecimal NAND Flash ID string (e.g. "98de94937651" or "98 DE 94 93 76 51"
 * or "98:de:94:93:76:51") into raw bytes.
 * Returns number of bytes parsed (>0) or -1 on invalid input.
 */
int ufid_nand_parse_hex(const char *hex_str, uint8_t *out_bytes, size_t max_bytes);

/*
 * Decode raw NAND Flash ID bytes using JEDEC/ONFI manufacturer codes,
 * structural byte hints, and built-in known NAND part lookup.
 */
void ufid_nand_decode(const uint8_t *raw_id, size_t len, ufid_nand_info_t *out);

#endif /* UFID_NAND_ID_H */
