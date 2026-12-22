#ifndef UFID_API_H
#define UFID_API_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * ABI-stable shared library API (libufid.so) for seamless integration into
 * Python (ctypes), Go (cgo), Rust (FFI), or C/C++ host applications.
 *
 * Returned char* strings are heap-allocated JSON documents and MUST be freed
 * with ufid_free_string().
 */

const char *ufid_api_version(void);

char *ufid_scan_json(const char *filter_dev,
                     const char *nand_db_path,
                     bool        probe_vendor,
                     const char *force_driver,
                     bool        raw_hex);

char *ufid_decode_nand_json(const char *hex_id, const char *nand_db_path);

void ufid_free_string(char *ptr);

#ifdef __cplusplus
}
#endif

#endif /* UFID_API_H */
