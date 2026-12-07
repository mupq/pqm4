#ifndef QRUOV_ASM_H
#define QRUOV_ASM_H

#include <stdint.h>

/* xgf (packed 7-bit x 3) */
typedef uint32_t xgf;

uint32_t acc_bilinear_127(const uint8_t *sij, const uint8_t *vec, int len);
int find_next_accept_block_asm(uint8_t **pp, uint8_t *end, uint8_t *out_val);

void xgf_dot_asm(xgf *res, const xgf *a, const xgf *b, int len);
void xgf_dot_asm_unroll4(xgf *res, const xgf *a, const xgf *b, int len);
void xgf_dot_asm_52(xgf *res, const xgf *a, const xgf *b);  /* Fixed length: 52. */
void xgf_dot_asm_76(xgf *res, const xgf *a, const xgf *b);  /* Fixed length: 76. */
void xgf_dot_asm_102(xgf *res, const xgf *a, const xgf *b); /* Fixed length: 102. */

#endif