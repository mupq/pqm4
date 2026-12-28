#ifndef GF_H
#define GF_H

#include <stdint.h>
#include "params.h"
#include "qruov_asm.h"

#if (QRUOV_V == 52)
#define XGF_DOT xgf_dot_asm_52
#elif (QRUOV_V == 76)
#define XGF_DOT xgf_dot_asm_76
#elif (QRUOV_V == 102)
#define XGF_DOT xgf_dot_asm_102
#else
#define XGF_DOT xgf_dot_asm
#endif

/* GF operations */
static inline uint32_t gf_reduce(uint32_t x)
{
    return x % QRUOV_q;
}

static inline uint32_t gf_add(uint32_t a, uint32_t b)
{
    uint32_t sum = a + b;
    return gf_reduce(sum);
}

static inline uint32_t gf_sub(const uint32_t a, const uint32_t b)
{
    uint32_t diff = a + (QRUOV_q - b);
    return gf_reduce(diff);
}

static inline uint32_t gf_mul(uint32_t a, uint32_t b)
{
    uint32_t prod = a * b;
    return gf_reduce(prod);
}

static inline uint8_t gf_inv(const uint8_t a)
{
    uint32_t res = 1u;
    uint32_t base = a;
    uint32_t exponent = QRUOV_q - 2u;

    for (int i = 6; i >= 0; i--)
    {
        res = gf_mul(res, res);
        uint32_t mask = -((exponent >> (uint32_t)i) & 1u);
        uint32_t tmp = gf_mul(res, base);
        res = (res & ~mask) | (tmp & mask);
    }

    return (uint8_t)res;
}

/* eXtension GF operations */
typedef uint32_t xgf;

#define XGF_EXTRACT0(x) ((x) & 0x7Fu)
#define XGF_EXTRACT1(x) (((x) >> 8u) & 0x7Fu)
#define XGF_EXTRACT2(x) (((x) >> 16u) & 0x7Fu)

#define XGF_ENCODE(a0, a1, a2) \
    (((uint32_t)(a0)) | ((uint32_t)(a1) << 8) | ((uint32_t)(a2) << 16))

static inline void xgf_add(xgf *res, const xgf a, const xgf b)
{
    uint32_t a0 = XGF_EXTRACT0(a);
    uint32_t a1 = XGF_EXTRACT1(a);
    uint32_t a2 = XGF_EXTRACT2(a);

    uint32_t b0 = XGF_EXTRACT0(b);
    uint32_t b1 = XGF_EXTRACT1(b);
    uint32_t b2 = XGF_EXTRACT2(b);

    *res = XGF_ENCODE(gf_add(a0, b0), gf_add(a1, b1), gf_add(a2, b2));
}

static inline void xgf_add_mul(xgf *res, const xgf c, const xgf a, const xgf b)
{
    uint32_t c0 = XGF_EXTRACT0(c);
    uint32_t c1 = XGF_EXTRACT1(c);
    uint32_t c2 = XGF_EXTRACT2(c);

    c0 += XGF_EXTRACT0(a) + XGF_EXTRACT0(b);
    c1 += XGF_EXTRACT1(a) + XGF_EXTRACT1(b);
    c2 += XGF_EXTRACT2(a) + XGF_EXTRACT2(b);

    *res = XGF_ENCODE(gf_reduce(c0), gf_reduce(c1), gf_reduce(c2));
}

static inline void xgf_sub(xgf *res, const xgf a, const xgf b)
{
    uint32_t a0 = XGF_EXTRACT0(a);
    uint32_t a1 = XGF_EXTRACT1(a);
    uint32_t a2 = XGF_EXTRACT2(a);

    uint32_t b0 = XGF_EXTRACT0(b);
    uint32_t b1 = XGF_EXTRACT1(b);
    uint32_t b2 = XGF_EXTRACT2(b);

    *res = XGF_ENCODE(gf_sub(a0, b0), gf_sub(a1, b1), gf_sub(a2, b2));
}

static inline void xgf_mul_unreduced(uint32_t *acc0, uint32_t *acc1, uint32_t *acc2,
                                     xgf a, xgf b)
{
    uint32_t a0 = XGF_EXTRACT0(a);
    uint32_t a1 = XGF_EXTRACT1(a);
    uint32_t a2 = XGF_EXTRACT2(a);

    uint32_t b0 = XGF_EXTRACT0(b);
    uint32_t b1 = XGF_EXTRACT1(b);
    uint32_t b2 = XGF_EXTRACT2(b);

    *acc0 = a0 * b0 + a1 * b2 + a2 * b1;
    *acc1 = a0 * b1 + a1 * b0 + a1 * b2 + a2 * b1 + a2 * b2;
    *acc2 = a0 * b2 + a1 * b1 + a2 * b0 + a2 * b2;
}

static inline void xgf_mul_unreduced_with_a(uint32_t *acc0, uint32_t *acc1, uint32_t *acc2,
                                            uint32_t a0, uint32_t a1, uint32_t a2, xgf b)
{
    uint32_t b0 = XGF_EXTRACT0(b);
    uint32_t b1 = XGF_EXTRACT1(b);
    uint32_t b2 = XGF_EXTRACT2(b);

    *acc0 = a0 * b0 + a1 * b2 + a2 * b1;
    *acc1 = a0 * b1 + a1 * b0 + a1 * b2 + a2 * b1 + a2 * b2;
    *acc2 = a0 * b2 + a1 * b1 + a2 * b0 + a2 * b2;
}

static inline uint32_t xgf_mul_unreduced_EXTRACT0(const xgf a, const xgf b)
{
    uint32_t a0 = XGF_EXTRACT0(a);
    uint32_t a1 = XGF_EXTRACT1(a);
    uint32_t a2 = XGF_EXTRACT2(a);

    uint32_t b0 = XGF_EXTRACT0(b);
    uint32_t b1 = XGF_EXTRACT1(b);
    uint32_t b2 = XGF_EXTRACT2(b);

    return a0 * b0 + a1 * b2 + a2 * b1;
}

static inline void xgf_dot(xgf *res, const xgf *a, const xgf *b, int len)
{
    uint32_t acc0 = 0, acc1 = 0, acc2 = 0;
    uint32_t tmp0, tmp1, tmp2;

    for (int t = 0; t < len; t++)
    {
        xgf_mul_unreduced(&tmp0, &tmp1, &tmp2, a[t], b[t]);
        acc0 += tmp0;
        acc1 += tmp1;
        acc2 += tmp2;
    }

    *res = XGF_ENCODE(gf_reduce(acc0), gf_reduce(acc1), gf_reduce(acc2));
}

static inline uint32_t xgf_dot_EXTRACT0(const xgf *a, const xgf *b, int len)
{
    uint32_t sum = 0;
    for (int t = 0; t < len; t++)
    {
        sum += xgf_mul_unreduced_EXTRACT0(a[t], b[t]);
    }
    return gf_reduce(sum);
}

static inline void xgf_matrix_transpose(xgf *dest, const xgf *src, int rows, int cols)
{
    for (int i = 0; i < rows; i++)
    {
        for (int j = 0; j < cols; j++)
        {
            dest[j * rows + i] = src[i * cols + j];
        }
    }
}

/* Call the specialized function for the configured QRUOV_V. */
static inline void xgf_matrix_mul_transposed(xgf *C, const xgf *A, const xgf *B_T, int m, int k, int n)
{
    for (int i = 0; i < m; i++)
    {
        for (int j = 0; j < n; j++)
        {
            XGF_DOT(&C[i * n + j], &A[i * k], &B_T[j * k]);
        }
    }
}

#endif /* _GF_H_ */
