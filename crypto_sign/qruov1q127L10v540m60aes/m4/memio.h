#ifndef QRUOV_L10_MEMIO_H
#define QRUOV_L10_MEMIO_H

#include <stddef.h>
#include "gf.h"
#include "qruov.h"

static inline void secure_zero(void *data, size_t size)
{
    volatile uint8_t *p = (volatile uint8_t *)data;
    while (size--) *p++ = 0;
}
static inline void store_bits(uint32_t value, uint32_t bits, uint8_t *pool, size_t *offset)
{
    for (uint32_t i = 0; i < bits; i++) {
        size_t bit = (*offset)++;
        uint8_t mask = (uint8_t)(1u << (bit & 7u));
        pool[bit >> 3] = (uint8_t)((pool[bit >> 3] & (uint8_t)~mask) |
                                   (((value >> i) & 1u) ? mask : 0u));
    }
}
static inline uint8_t load_bits(const uint8_t *pool, size_t *offset, uint32_t bits)
{
    uint8_t value = 0;
    for (uint32_t i = 0; i < bits; i++) {
        size_t bit = (*offset)++;
        value |= (uint8_t)(((pool[bit >> 3] >> (bit & 7u)) & 1u) << i);
    }
    return value;
}
static inline void store_xgf(const xgf *elem, uint8_t *pool, size_t *offset, uint8_t bits)
{
    for (int i = 0; i < QRUOV_L; i++) store_bits(elem->c[i], bits, pool, offset);
}
static inline int load_xgf(xgf *elem, const uint8_t *pool, size_t *offset, uint8_t bits)
{
    for (int i = 0; i < QRUOV_L; i++) {
        elem->c[i] = load_bits(pool, offset, bits);
        if (elem->c[i] >= QRUOV_q) return QRUOV_INVALID_INPUT;
    }
    return 0;
}
static inline void store_Pi3(const xgf *mat, uint8_t *pool, size_t *offset, uint8_t bits)
{
    for (int i = 0; i < QRUOV_M; i++)
        for (int j = i; j < QRUOV_M; j++) store_xgf(&mat[i * QRUOV_M + j], pool, offset, bits);
}
static inline int load_Pi3(xgf *mat, const uint8_t *pool, size_t *offset)
{
    for (int i = 0; i < QRUOV_M; i++) {
        for (int j = i; j < QRUOV_M; j++) {
            if (load_xgf(&mat[i * QRUOV_M + j], pool, offset, QRUOV_q_LOG)) return QRUOV_INVALID_INPUT;
            mat[j * QRUOV_M + i] = mat[i * QRUOV_M + j];
        }
    }
    return 0;
}
static inline int trailing_bits_are_zero(const uint8_t *pool, size_t bits)
{
    unsigned int used = (unsigned int)(bits & 7u);
    return used == 0u || (pool[bits >> 3] & (uint8_t)(0xffu << used)) == 0u;
}

#endif
