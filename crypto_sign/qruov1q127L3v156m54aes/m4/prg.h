#ifndef PRG_H
#define PRG_H

#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "params.h"

/* Other pqm4 QR-UOV schemes share this source tree through symbolic links.
 * Keep their Round 2 seed convention unless their params.h opts into R3. */
#ifndef QRUOV_R3_PORT
#define SEED_PK_LEN SEED_LEN
#define SEED_SK_LEN SEED_LEN
#define SALT_LEN SEED_LEN
#endif

// PRG_MODE (SHAKE or AES)
#if PRG_MODE == SHAKE
#include <fips202.h>
static inline void encode_uint16_be(uint8_t *dst, uint16_t val)
{
    dst[0] = (val >> 8);
    dst[1] = (val & 0xFF);
}

#if defined(QRUOV_R3_PORT) || (defined(SECURITY_LEVEL) && SECURITY_LEVEL == 1)
#define SHAKE_BSZ 168

static inline void prg(const uint8_t seed[SEED_PK_LEN], uint8_t i, uint8_t *out, size_t out_len)
{
    shake128incctx ctx;
    shake128_inc_init(&ctx);

    uint8_t input_buf[SEED_PK_LEN + 2];
    memcpy(input_buf, seed, SEED_PK_LEN);
    encode_uint16_be(input_buf + SEED_PK_LEN, (uint16_t)i);

    shake128_inc_absorb(&ctx, input_buf, SEED_PK_LEN + 2);
    shake128_inc_finalize(&ctx);
    shake128_inc_squeeze(out, out_len, &ctx);
}

typedef struct
{
    shake128incctx shake_ctx;
    uint8_t pool[SHAKE_BSZ];
    size_t pool_bytes;
    int finalized;
} PRG_CTX;

static inline PRG_CTX *PRG_init(const uint8_t *seed, size_t seed_len)
{
    PRG_CTX *ctx = malloc(sizeof(PRG_CTX));
    if (ctx == NULL) {
        return NULL;
    }
    shake128_inc_init(&ctx->shake_ctx);
    shake128_inc_absorb(&ctx->shake_ctx, seed, seed_len);
    ctx->finalized = 0;
    ctx->pool_bytes = 0;
    return ctx;
}

static inline void PRG_yield(PRG_CTX *ctx, size_t len, uint8_t *out)
{
    size_t used = 0;

    while (used < len)
    {
        if (ctx->pool_bytes == 0)
        {
            if (!ctx->finalized)
            {
                shake128_inc_finalize(&ctx->shake_ctx);
                ctx->finalized = 1;
            }

            shake128_inc_squeeze(ctx->pool, SHAKE_BSZ, &ctx->shake_ctx);
            ctx->pool_bytes = SHAKE_BSZ;
        }

        size_t chunk = (len - used < ctx->pool_bytes) ? (len - used) : ctx->pool_bytes;
        memcpy(out + used, ctx->pool + (SHAKE_BSZ - ctx->pool_bytes), chunk);
        used += chunk;
        ctx->pool_bytes -= chunk;
    }
}

static inline void PRG_final(PRG_CTX *ctx)
{
    if (ctx == NULL) {
        return;
    }
    free(ctx);
}

#elif defined(SECURITY_LEVEL) && (SECURITY_LEVEL == 3 || SECURITY_LEVEL == 5)
#define SHAKE_BSZ 136

static inline void prg(const uint8_t seed[SEED_PK_LEN], uint8_t i, uint8_t *out, size_t out_len)
{
    shake256incctx ctx;
    shake256_inc_init(&ctx);

    uint8_t input_buf[SEED_PK_LEN + 2];
    memcpy(input_buf, seed, SEED_PK_LEN);
    encode_uint16_be(input_buf + SEED_PK_LEN, (uint16_t)i);

    shake256_inc_absorb(&ctx, input_buf, SEED_PK_LEN + 2);
    shake256_inc_finalize(&ctx);
    shake256_inc_squeeze(out, out_len, &ctx);
}

typedef struct
{
    shake256incctx shake_ctx;
    uint8_t pool[SHAKE_BSZ];
    size_t pool_bytes;
    int finalized;
} PRG_CTX;

static inline PRG_CTX *PRG_init(const uint8_t *seed, size_t seed_len)
{
    PRG_CTX *ctx = malloc(sizeof(PRG_CTX));
    if (ctx == NULL) {
        return NULL;
    }
    shake256_inc_init(&ctx->shake_ctx);
    shake256_inc_absorb(&ctx->shake_ctx, seed, seed_len);
    ctx->finalized = 0;
    ctx->pool_bytes = 0;
    return ctx;
}

static inline void PRG_yield(PRG_CTX *ctx, size_t len, uint8_t *out)
{
    size_t used = 0;

    while (used < len)
    {
        if (ctx->pool_bytes == 0)
        {
            if (!ctx->finalized)
            {
                shake256_inc_finalize(&ctx->shake_ctx);
                ctx->finalized = 1;
            }

            shake256_inc_squeeze(ctx->pool, SHAKE_BSZ, &ctx->shake_ctx);
            ctx->pool_bytes = SHAKE_BSZ;
        }

        size_t chunk = (len - used < ctx->pool_bytes) ? (len - used) : ctx->pool_bytes;
        memcpy(out + used, ctx->pool + (SHAKE_BSZ - ctx->pool_bytes), chunk);
        used += chunk;
        ctx->pool_bytes -= chunk;
    }
}

static inline void PRG_final(PRG_CTX *ctx)
{
    if (ctx == NULL) {
        return;
    }
    free(ctx);
}

#else
#error "Unsupported SECURITY_LEVEL: must be 1 or 3 or 5"
#endif // SECURITY_LEVEL

#elif PRG_MODE == AES
#include <aes.h>
#ifdef QRUOV_PK_USE_PUBLICINPUTS_FAST
#include <aes-publicinputs.h>
#endif
static inline void encode_uint64_be(uint8_t *dst, uint64_t val)
{
    for (int i = 7; i >= 0; --i)
    {
        dst[i] = (uint8_t)val;
        val >>= 8;
    }
}

#if defined(QRUOV_R3_PORT) || (defined(SECURITY_LEVEL) && SECURITY_LEVEL == 1)
static inline void prg(const uint8_t *seed, uint64_t index,
                       uint8_t *out, size_t out_len)
{
    uint8_t iv[16] = {0};
    encode_uint64_be(iv, index);

    aes128ctx ctx;

    aes128_ecb_keyexp(&ctx, seed);
    aes128_ctr(out, out_len, iv, &ctx);
    aes128_ctx_release(&ctx);
}

typedef struct
{
    aes128ctx aes;
    uint64_t counter;
    uint8_t iv[16];
} PRG_CTX;

static inline PRG_CTX *PRG_init(const uint8_t *seed, size_t seedlen)
{
    (void)seedlen;
    PRG_CTX *ctx = malloc(sizeof(PRG_CTX));
    if (ctx == NULL) {
        return NULL;
    }
    aes128_ecb_keyexp(&ctx->aes, seed);
    ctx->counter = 0;
    (void)memset(ctx->iv, 0, 16);
    return ctx;
}

static inline void PRG_yield(PRG_CTX *ctx, size_t len, uint8_t *out)
{
    aes128_ctr(out, len, ctx->iv, &ctx->aes);

    size_t blocks = (len + 15u) / 16u;
    for (size_t b = 0; b < blocks; b++)
    {
        for (int i = AESCTR_NONCEBYTES-1; i >= 0; i--)
        {
            ctx->iv[i]++;
            if (ctx->iv[i] != 0u)
            {
                break;
            }
        }
    }
}

static inline void PRG_final(PRG_CTX *ctx)
{
    if (ctx == NULL) {
        return;
    }
    aes128_ctx_release(&ctx->aes);
    free(ctx);
}

#if defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
typedef struct
{
    aes128ctx_publicinputs aes;
} PRG_PK_CTX;

static inline PRG_PK_CTX *PRG_PK_init(const uint8_t *seed)
{
    PRG_PK_CTX *ctx = malloc(sizeof(PRG_PK_CTX));
    if (ctx == NULL) {
        return NULL;
    }
    aes128_ecb_keyexp_publicinputs(&ctx->aes, seed);
    return ctx;
}

static inline void prg_publicinputs_ctx(PRG_PK_CTX *ctx, uint64_t index, size_t len, uint8_t *out)
{
    uint8_t iv[16] = {0};
    encode_uint64_be(iv, index);
    aes128_ctr_publicinputs(out, len, iv, &ctx->aes);
}

static inline void PRG_PK_final(PRG_PK_CTX *ctx)
{
    if (ctx == NULL) {
        return;
    }
    aes128_ctx_release_publicinputs(&ctx->aes);
    free(ctx);
}
#endif

#elif defined(SECURITY_LEVEL) && (SECURITY_LEVEL == 3 || SECURITY_LEVEL == 5)
static inline void prg(const uint8_t *seed, uint64_t index,
                       uint8_t *out, size_t out_len)
{
    uint8_t iv[16] = {0};
    encode_uint64_be(iv, index);

    aes256ctx ctx; // aes192

    aes256_ecb_keyexp(&ctx, seed);
    aes256_ctr(out, out_len, iv, &ctx);
    aes256_ctx_release(&ctx);
}

typedef struct
{
    aes256ctx aes;
    uint64_t counter;
    uint8_t iv[16];
} PRG_CTX;

static inline PRG_CTX *PRG_init(const uint8_t *seed, size_t seedlen)
{
    (void)seedlen;
    PRG_CTX *ctx = malloc(sizeof(PRG_CTX));
    if (ctx == NULL) {
        return NULL;
    }
    aes256_ecb_keyexp(&ctx->aes, seed);
    ctx->counter = 0;
    (void)memset(ctx->iv, 0, 16);
    return ctx;
}

static inline void PRG_yield(PRG_CTX *ctx, size_t len, uint8_t *out)
{
    aes256_ctr(out, len, ctx->iv, &ctx->aes);

    size_t blocks = (len + 15u) / 16u;
    for (size_t b = 0; b < blocks; b++)
    {
        for (int i = AESCTR_NONCEBYTES-1; i >= 0; i--)
        {
            ctx->iv[i]++;
            if (ctx->iv[i] != 0u)
            {
                break;
            }
        }
    }
}

static inline void PRG_final(PRG_CTX *ctx)
{
    if (ctx == NULL) {
        return;
    }
    aes256_ctx_release(&ctx->aes);
    free(ctx);
}

#if defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
typedef struct
{
    aes256ctx_publicinputs aes;
} PRG_PK_CTX;

static inline PRG_PK_CTX *PRG_PK_init(const uint8_t *seed)
{
    PRG_PK_CTX *ctx = malloc(sizeof(PRG_PK_CTX));
    if (ctx == NULL) {
        return NULL;
    }
    aes256_ecb_keyexp_publicinputs(&ctx->aes, seed);
    return ctx;
}

static inline void prg_publicinputs_ctx(PRG_PK_CTX *ctx, uint64_t index, size_t len, uint8_t *out)
{
    uint8_t iv[16] = {0};
    encode_uint64_be(iv, index);
    aes256_ctr_publicinputs(out, len, iv, &ctx->aes);
}

static inline void PRG_PK_final(PRG_PK_CTX *ctx)
{
    if (ctx == NULL) {
        return;
    }
    aes256_ctx_release_publicinputs(&ctx->aes);
    free(ctx);
}
#endif

#else
#error "Unsupported SECURITY_LEVEL: must be 1 or 3 or 5"
#endif // SECURITY_LEVEL

#else
#error "Unsupported PRG_MODE: must be SHAKE or AES"
#endif // PRG_MODE
#endif
