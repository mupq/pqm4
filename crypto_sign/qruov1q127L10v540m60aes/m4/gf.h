#ifndef QRUOV_L10_GF_H
#define QRUOV_L10_GF_H

#include <stdint.h>
#include <string.h>
#include "qruov_asm.h"

static inline uint8_t gf_reduce(uint32_t x) { return (uint8_t)(x % QRUOV_q); }
static inline uint8_t gf_add(uint32_t a, uint32_t b) { return gf_reduce(a + b); }
static inline uint8_t gf_sub(uint32_t a, uint32_t b) { return gf_reduce(a + QRUOV_q - b); }
static inline uint8_t gf_mul(uint32_t a, uint32_t b) { return gf_reduce(a * b); }
static inline uint8_t gf_inv(uint8_t a)
{
    uint8_t r = 1;
    for (int bit = 6; bit >= 0; bit--) {
        r = gf_mul(r, r);
        if ((125u >> bit) & 1u) r = gf_mul(r, a);
    }
    return r;
}

static inline void xgf_add(xgf *out, const xgf *a, const xgf *b)
{
    for (int i = 0; i < QRUOV_L; i++) out->c[i] = gf_add(a->c[i], b->c[i]);
}
static inline void xgf_sub(xgf *out, const xgf *a, const xgf *b)
{
    for (int i = 0; i < QRUOV_L; i++) out->c[i] = gf_sub(a->c[i], b->c[i]);
}

/* x^10 = 1 + 2*x^3. Reduce from highest degree downwards. */
static inline void xgf_reduce_product(xgf *out, uint32_t acc[2 * QRUOV_L - 1])
{
    for (int k = 2 * QRUOV_L - 2; k >= QRUOV_L; k--) {
        acc[k - QRUOV_L] += QRUOV_fc0 * acc[k];
        acc[k - QRUOV_L + QRUOV_fe] += QRUOV_fc * acc[k];
    }
    for (int k = 0; k < QRUOV_L; k++) out->c[k] = gf_reduce(acc[k]);
}
static inline void xgf_dot_c(xgf *out, const xgf *a, const xgf *b, int len)
{
    uint32_t acc[2 * QRUOV_L - 1] = {0};
    for (int n = 0; n < len; n++) {
        for (int i = 0; i < QRUOV_L; i++) {
            uint32_t ai = a[n].c[i];
            for (int j = 0; j < QRUOV_L; j++) acc[i + j] += ai * b[n].c[j];
        }
    }
    xgf_reduce_product(out, acc);
}
static inline void xgf_dot(xgf *out, const xgf *a, const xgf *b, int len)
{
#if QRUOV_L10_ASM_ENABLED
    if (len == QRUOV_V) {
#if SECURITY_LEVEL == 1
        xgf_dot_l10_asm_54(out, a, b, len);
#elif SECURITY_LEVEL == 3
        xgf_dot_l10_asm_82(out, a, b, len);
#elif SECURITY_LEVEL == 5
        xgf_dot_l10_asm_104(out, a, b, len);
#endif
    }
    else xgf_dot_l10_asm(out, a, b, len);
#else
    xgf_dot_c(out, a, b, len);
#endif
}
static inline void xgf_mul(xgf *out, const xgf *a, const xgf *b)
{
    xgf_dot(out, a, b, 1);
}
#define XGF_DOT xgf_dot

#endif
