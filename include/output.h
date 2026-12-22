#ifndef UFID_OUTPUT_H
#define UFID_OUTPUT_H

#include "ufid.h"
#include <stdio.h>

typedef struct {
    bool json;
    bool raw_hex;
    bool use_color;
} ufid_output_opts_t;

void ufid_print_devices(FILE *fp, const ufid_device_t *devs, size_t count, const ufid_output_opts_t *opts);
void ufid_print_nand_only(FILE *fp, const ufid_nand_info_t *nand, const ufid_output_opts_t *opts);

/* Utility exposed for testing JSON string escaping */
void ufid_json_print_escaped(FILE *fp, const char *s);

#endif /* UFID_OUTPUT_H */
