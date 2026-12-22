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

#if defined(__GNUC__) || defined(__clang__)
#define UFID_API __attribute__((visibility("default")))
#else
#define UFID_API
#endif

UFID_API const char *ufid_api_version(void);

UFID_API char *ufid_scan_json(const char *filter_dev,
                              const char *nand_db_path,
                              bool        probe_vendor,
                              const char *force_driver,
                              bool        raw_hex);

UFID_API char *ufid_decode_nand_json(const char *hex_id, const char *nand_db_path);

UFID_API void ufid_free_string(char *ptr);

#ifdef __cplusplus
}
#endif

#endif /* UFID_API_H */
