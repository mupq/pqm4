#ifndef SAMPLE_H
#define SAMPLE_H

#include <stdint.h>
#include "params.h"
#include "qruov.h"
#include "prg.h"
#include "qruov_asm.h"

/* Use may_alias to allow optimized 4-byte accesses. */
typedef uint32_t u32_alias __attribute__((may_alias));
#define UNALIGNED_LOAD32(p)    (*(const u32_alias *)(p))
#define UNALIGNED_STORE32(p,v) (*(u32_alias *)(p) = (uint32_t)(v))

/* Detect zero bytes; a nonzero result indicates at least one zero byte. */
#define haszero(v) (((v) - 0x01010101UL) & ~(v) & 0x80808080UL)

/* Find and consume a replacement value from the backup region. */
static inline int find_backup_sample(uint8_t **pp, uint8_t *end, uint8_t *out_val)
{
    uint8_t *p = *pp;
    /* A haszero expression is not an exact byte-position mask. */
    while (p < end) {
        uint8_t b = (uint8_t)(*p++ & QRUOV_q);
        if (b != QRUOV_q) {
            *out_val = b;
            *pp = p;
            return true;
        }
    }

    *pp = end;
    /* No replacement value was found. */
    return 0;
}


static inline void rejection_sample(uint8_t *output,
                                    size_t input_len, size_t output_len)
{
    uint8_t *out_ptr    = output;
    uint8_t *out_end    = output + output_len;
    uint8_t *backup_ptr = output + output_len;
    uint8_t *backup_end = output + input_len;

    /* Align the read pointer to a 4-byte boundary before word loads. */
    while (out_ptr < out_end && (((uintptr_t)out_ptr & 3u) != 0u)) {
        uint8_t v = (uint8_t)(*out_ptr & QRUOV_q);
        if (v == QRUOV_q) {
            uint8_t found;
            if (find_backup_sample(&backup_ptr, backup_end, &found) != 0) {
                v = found;
            } else {
                v = 0;
            }
        }
        *out_ptr++ = v;
    }

    /* Prepare the mask for the byte checks. */
    const uint32_t mask32 = 0x7F7F7F7Fu;

    /* Process 4 bytes at a time; store together if none is 0x7F, otherwise check individually. */
    while ((size_t)(out_end - out_ptr) >= 4u) {
        uint32_t w = UNALIGNED_LOAD32(out_ptr);
        uint32_t m = (w & mask32); /* Extract the low 7 bits of each byte. */
        uint32_t y = (m ^ mask32); /* XOR with 0x7F so each rejected value becomes zero. */
        /* A nonzero zero-byte check indicates that a rejected value is present. */
        if (haszero(y) == 0u) {
            /* Store all 4 masked bytes together when none is 0x7F. */
            UNALIGNED_STORE32(out_ptr, m);
            out_ptr += 4;
            /* Continue with the next block. */
            continue;
        }
        /* If any byte is 0x7F, process the bytes individually.
         * Check each byte and find the next backup value when v == 0x7F, as in the base implementation.
         */
        for (int i = 0; i < 4 && out_ptr < out_end; ++i) {
            uint8_t v = (uint8_t)(m & 0xFFu);
            if (v == QRUOV_q) {
                uint8_t found;
                if (find_backup_sample(&backup_ptr, backup_end, &found) != 0) {
                    v = found;
                } else {
                    v = 0;
                }
            }
            *out_ptr++ = v;
            /* Process the next byte. */
            m >>= 8;
        }
    }

    /* Process the remaining bytes individually after the 4-byte blocks. */
    while (out_ptr < out_end) {
        uint8_t v = (uint8_t)(*out_ptr & QRUOV_q);
        if (v == QRUOV_q) {
            uint8_t found;
            if (find_backup_sample(&backup_ptr, backup_end, &found) != 0) {
                v = found;
            } else {
                v = 0;
            }
        }
        *out_ptr++ = v;
    }
}

static inline void sample_with_prg(const uint8_t *seed, uint8_t counter,
                                   size_t prg_len, size_t sample_len, uint8_t *out)
{
    prg(seed, counter, out, prg_len);
    rejection_sample(out, prg_len, sample_len);
}

/* Fast T-table AES for the public seed_pk, using the context interface. */
#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
static inline void sample_with_prg_pk(PRG_PK_CTX *ctx, uint8_t counter,
                                          size_t prg_len, size_t sample_len, uint8_t *out)
{
    prg_publicinputs_ctx(ctx, (uint64_t)counter, prg_len, out);
    rejection_sample(out, prg_len, sample_len);
}
#endif

#endif
