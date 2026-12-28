#ifndef MEMIO_H
#define MEMIO_H

#include <stdint.h>
#include <stddef.h>
#include "params.h"
#include "gf.h"
#include "qruov.h"

/* clean */
static inline void secure_zero(void *v, size_t n)
{
    volatile uint8_t *p = (volatile uint8_t *)v;
    while (n--)
    {
        *p++ = 0;
    }
}

/* store */
static inline void store_bits(uint32_t x, uint32_t num_bits,
                              uint8_t *pool, size_t *pool_bits)
{
    size_t bit_pos = *pool_bits;
    size_t byte_index = bit_pos >> 3;
    uint32_t bit_shift = (bit_pos & 7u);

    uint32_t mask = (((uint32_t)1u) << num_bits) - 1u;
    uint16_t value = (uint16_t)((x & mask) << bit_shift);

    uint8_t mask0 = (uint8_t)((1u << bit_shift) - 1u);
    uint8_t used0 = (uint8_t)((1u << (bit_shift + num_bits)) - 1u);
    pool[byte_index] = (uint8_t)((((uint32_t)pool[byte_index]) & mask0) | (((uint32_t)value) & used0));

    if ((bit_shift + num_bits) > 8u) {
        uint32_t used_bits = (bit_shift + num_bits) - 8u;
        uint8_t used1 = (uint8_t)((1u << used_bits) - 1u);
        pool[byte_index + 1u] = (uint8_t)((((uint32_t)value) >> 8u) & used1);
    }

    *pool_bits += (size_t)num_bits;
}


static inline void store_xgf(const xgf elem, uint8_t *pool,
                             size_t *pool_bits, uint8_t coeff_bit_len)
{
    uint8_t a0 = (uint8_t)XGF_EXTRACT0(elem);
    uint8_t a1 = (uint8_t)XGF_EXTRACT1(elem);
    uint8_t a2 = (uint8_t)XGF_EXTRACT2(elem);

    store_bits((uint32_t)a0, (uint32_t)coeff_bit_len, pool, pool_bits);
    store_bits((uint32_t)a1, (uint32_t)coeff_bit_len, pool, pool_bits);
    store_bits((uint32_t)a2, (uint32_t)coeff_bit_len, pool, pool_bits);
}

static inline void store_Pi3(const xgf *mat, uint8_t *pool,
                             size_t *pool_bits, uint8_t coeff_bit_len)
{
    for (int i = 0; i < QRUOV_M; i++)
    {
        for (int j = i; j < QRUOV_M; j++) // symmetric
        {
            store_xgf(mat[i * QRUOV_M + j], pool, pool_bits, coeff_bit_len);
        }
    }
}

/* load */
static inline uint8_t load_bits(const uint8_t *pool, size_t *pool_bits, uint32_t num_bits)
{
    size_t bit_offset = *pool_bits;
    size_t index = bit_offset >> 3;
    uint32_t shift = (bit_offset & 7u);

    uint16_t lo = pool[index];
    uint16_t hi = pool[index + 1u];

    uint16_t combined = (uint16_t)((hi << 8u) | (uint16_t)lo);
    uint32_t mask32 = (((uint32_t)1u) << num_bits) - 1u;
    uint16_t value = (uint16_t)((((uint32_t)combined) >> shift) & mask32);

    *pool_bits += num_bits;
    return (uint8_t)value;
}

static inline int load_xgf(xgf *elem, const uint8_t *pool,
                            size_t *pool_bits, uint8_t coeff_bit_len)
{
    uint8_t a0 = load_bits(pool, pool_bits, (uint32_t)coeff_bit_len);
    uint8_t a1 = load_bits(pool, pool_bits, (uint32_t)coeff_bit_len);
    uint8_t a2 = load_bits(pool, pool_bits, (uint32_t)coeff_bit_len);
#ifdef QRUOV_R3_PORT
    if (a0 >= QRUOV_q || a1 >= QRUOV_q || a2 >= QRUOV_q)
        return QRUOV_INVALID_INPUT;
#endif
    *elem = XGF_ENCODE(a0, a1, a2);
    return 0;
}

/* Use may_alias to allow optimized 4-byte accesses. */
typedef uint32_t u32_alias_memio __attribute__((may_alias));
#define UNALIGNED_LOAD32_MEMIO(p) (*(const u32_alias_memio *)(p))

static inline void load_8x7bits(uint8_t *dst, const uint8_t *pool, size_t *pool_bits)
{
    size_t bit_offset = *pool_bits;
    size_t byte_offset = bit_offset >> 3;
    uint32_t shift = (bit_offset & 7u);
    uint32_t w0 = UNALIGNED_LOAD32_MEMIO(pool + byte_offset);
    uint32_t w1 = UNALIGNED_LOAD32_MEMIO(pool + byte_offset + 4u);

    uint64_t x = ((uint64_t)w1 << 32) | (uint64_t)w0;
    x >>= shift;

    for (int i = 0; i < 8; i++)
    {
        dst[i] = (uint8_t)((x >> (7u * (uint32_t)i)) & 0x7Fu);
    }
    *pool_bits += 56u;
}

static inline int load_vec3(uint8_t *vec3, const uint8_t *pk, size_t *pbit_offset)
{
    for (int i = 0; i < VEC3_P8; i++)
    {
        vec3[i] = load_bits(pk, pbit_offset, 7u);
    }
    for (int i = VEC3_P8; i + 7 < VEC3_LEN; i += 8)
    {
        load_8x7bits(&vec3[i], pk, pbit_offset);
    }
#ifdef QRUOV_R3_PORT
    for (int i = 0; i < VEC3_LEN; i++)
    {
        if (vec3[i] >= QRUOV_q)
            return QRUOV_INVALID_INPUT;
    }
#endif
    return 0;
}

#endif
