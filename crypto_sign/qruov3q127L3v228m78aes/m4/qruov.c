#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "params.h"
#include "qruov.h"
#include "prg.h"
#include "hash.h"
#include "gf.h"
#include "qrop.h"
#include "expander.h"
#include "memio.h"

#include <randombytes.h>
#include <fips202.h>

/* The legacy parameter set excludes Level 3 AES; Round 3 uses AES-128 at all levels. */
#if (PRG_MODE == AES) && (SECURITY_LEVEL == 3) && !defined(QRUOV_R3_PORT)
#error "This parameter combination is not allowed."
#endif

int keygen(unsigned char *pk, unsigned char *sk)
{
    if (pk == NULL || sk == NULL) {
        return QRUOV_ERROR;
    }

    uint8_t seed_pk[SEED_PK_LEN], seed_sk[SEED_SK_LEN];
    randombytes(seed_sk, SEED_SK_LEN);
#ifdef QRUOV_R3_PORT
    prepare_seed_pk_from_seed(seed_pk, seed_sk);
#else
    randombytes(seed_pk, SEED_PK_LEN);
#endif

    // move from stack area to BSS area
    static xgf keygen_SdT[QRUOV_M * QRUOV_V] __attribute__((aligned(4)));
    static xgf keygen_Pi1[QRUOV_V * QRUOV_V] __attribute__((aligned(4)));
    static xgf keygen_Pi2T[QRUOV_M * QRUOV_V] __attribute__((aligned(4)));
    static xgf keygen_Pi3[QRUOV_M * QRUOV_M] __attribute__((aligned(4)));

    expand_skT(keygen_SdT, seed_sk);

    (void)memcpy(pk, seed_pk, SEED_PK_LEN);
    size_t bit_offset = (size_t)SEED_PK_LEN * 8u;

#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
    PRG_PK_CTX *pk_ctx = PRG_PK_init(seed_pk);
    if (pk_ctx == NULL)
    {
        secure_zero(seed_sk, sizeof(seed_sk));
        secure_zero(keygen_SdT, sizeof(keygen_SdT));
        return QRUOV_ERROR;
    }
    for (int i = 0; i < QRUOV_m; i++)
    {
        expand_pkT_ctx(keygen_Pi1, keygen_Pi2T, pk_ctx, i);
        generate_Pi3(keygen_Pi3, keygen_SdT, keygen_Pi1, keygen_Pi2T);
        store_Pi3(keygen_Pi3, pk, &bit_offset, QRUOV_q_LOG);
    }
    PRG_PK_final(pk_ctx);
#else
    for (int i = 0; i < QRUOV_m; i++)
    {
        expand_pkT(keygen_Pi1, keygen_Pi2T, seed_pk, i);
        generate_Pi3(keygen_Pi3, keygen_SdT, keygen_Pi1, keygen_Pi2T);
        store_Pi3(keygen_Pi3, pk, &bit_offset, QRUOV_q_LOG);
    }
#endif

    (void)memcpy(sk, seed_sk, SEED_SK_LEN);
#ifndef QRUOV_R3_PORT
    (void)memcpy(sk + SEED_SK_LEN, seed_pk, SEED_PK_LEN);
#endif

    secure_zero(seed_sk, sizeof(seed_sk));
    secure_zero(keygen_SdT, sizeof(keygen_SdT));

    return 0;
}

int sign(unsigned char *sig, size_t *siglen,
         const unsigned char *m, size_t mlen,
         const unsigned char *sk)
{
    if (sig == NULL || siglen == NULL || m == NULL || sk == NULL) {
        return QRUOV_ERROR;
    }
    int ret = QRUOV_ERROR;
#ifdef QRUOV_R3_PORT
    shake256incctx r_stream;
#else
    PRG_CTX *ctx_r = NULL;
#endif
#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
    PRG_PK_CTX *pk_ctx = NULL;
#endif

    uint8_t seed_pk[SEED_PK_LEN], seed_sk[SEED_SK_LEN], seed_y[SEED_SK_LEN];
#ifdef QRUOV_R3_PORT
    uint8_t seed_r[SEED_SK_LEN], seed_sol[SEED_SK_LEN];
#endif
    xgf y[QRUOV_V];

    (void)memcpy(seed_sk, sk, SEED_SK_LEN);
#ifdef QRUOV_R3_PORT
    prepare_seed_pk_from_seed(seed_pk, seed_sk);
#else
    (void)memcpy(seed_pk, sk + SEED_SK_LEN, SEED_PK_LEN);
#endif

    randombytes(seed_y, SEED_SK_LEN);
#ifdef QRUOV_R3_PORT
    /* Match PC R3 before public PRG initialization can fail. */
    randombytes(seed_r, SEED_SK_LEN);
    randombytes(seed_sol, SEED_SK_LEN);
#endif
    expand_y(y, seed_y);

    xgf SdT[QRUOV_M * QRUOV_V];
    uint8_t u[QRUOV_m];
    uint8_t L[QRUOV_m * QRUOV_m];

    expand_skT(SdT, seed_sk);

#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
    pk_ctx = PRG_PK_init(seed_pk);
    if (pk_ctx == NULL)
    {
        ret = QRUOV_ERROR;
        goto cleanup;
    }
    for (int i = 0; i < QRUOV_m; i++)
    {
        xgf yb[QRUOV_V];
        xgf Pi1[QRUOV_V * QRUOV_V];
        xgf tmp2[QRUOV_M];
        expand_pk1_ctx_and_pk2T_dot_y(Pi1, tmp2, pk_ctx, i, y);

        for (int j = 0; j < QRUOV_V; j++)
        {
            XGF_DOT(&yb[j], &Pi1[j * QRUOV_V], y);
        }

        for (int j = 0; j < QRUOV_M; j++)
        {
            xgf tmp1 = 0;
            XGF_DOT(&tmp1, &SdT[j * QRUOV_V], yb);

            uint8_t r0, r1, r2;
            r0 = (uint8_t)gf_reduce(2u * (XGF_EXTRACT0(tmp2[j]) - XGF_EXTRACT0(tmp1) + QRUOV_q));
            r1 = (uint8_t)gf_reduce(2u * (XGF_EXTRACT1(tmp2[j]) - XGF_EXTRACT1(tmp1) + QRUOV_q));
            r2 = (uint8_t)gf_reduce(2u * (XGF_EXTRACT2(tmp2[j]) - XGF_EXTRACT2(tmp1) + QRUOV_q));

            L[i * QRUOV_m + j * QRUOV_L + 0] = r0;
            L[i * QRUOV_m + j * QRUOV_L + 1] = r2;
            L[i * QRUOV_m + j * QRUOV_L + 2] = r1;
        }
        u[i] = (uint8_t)xgf_dot_EXTRACT0(y, yb, QRUOV_V);
    }
#else
    for (int i = 0; i < QRUOV_m; i++)
    {
        xgf yb[QRUOV_V];
        xgf Pi1[QRUOV_V * QRUOV_V];
        xgf tmp2[QRUOV_M];
        expand_pk1_seed_and_pk2T_dot_y(Pi1, tmp2, seed_pk, i, y);
        for (int j = 0; j < QRUOV_V; j++)
        {
            XGF_DOT(&yb[j], &Pi1[j * QRUOV_V], y);
        }

        for (int j = 0; j < QRUOV_M; j++)
        {
            xgf tmp1 = 0;
            XGF_DOT(&tmp1, &SdT[j * QRUOV_V], yb);

            uint8_t r0, r1, r2;
            r0 = (uint8_t)gf_reduce(2u * (XGF_EXTRACT0(tmp2[j]) - XGF_EXTRACT0(tmp1) + QRUOV_q));
            r1 = (uint8_t)gf_reduce(2u * (XGF_EXTRACT1(tmp2[j]) - XGF_EXTRACT1(tmp1) + QRUOV_q));
            r2 = (uint8_t)gf_reduce(2u * (XGF_EXTRACT2(tmp2[j]) - XGF_EXTRACT2(tmp1) + QRUOV_q));

            L[i * QRUOV_m + j * QRUOV_L + 0] = r0;
            L[i * QRUOV_m + j * QRUOV_L + 1] = r2;
            L[i * QRUOV_m + j * QRUOV_L + 2] = r1;
        }
        u[i] = (uint8_t)xgf_dot_EXTRACT0(y, yb, QRUOV_V);
    }
#endif

    uint8_t mu[MU_LEN];
    compute_mu(seed_pk, SEED_PK_LEN, (const uint8_t *)m, mlen, mu, MU_LEN);

    uint8_t t[QRUOV_m], x[QRUOV_m];
#ifndef QRUOV_R3_PORT
    uint8_t seed_r[SEED_SK_LEN];
#endif
    uint8_t r[SALT_LEN];

    uint8_t P[QRUOV_m];
    uint8_t index[QRUOV_m];

    int rank = gf_LU_decompose(L, P, index, QRUOV_m);
#ifdef QRUOV_R3_PORT
    if (rank < QRUOV_m - QRUOV_delta)
    {
        ret = QRUOV_ERROR;
        goto cleanup;
    }
#endif

    int max_trials = 100000;
    int trials = 0;

#ifndef QRUOV_R3_PORT
    randombytes(seed_r, SEED_SK_LEN);
#endif
#ifdef QRUOV_R3_PORT
    shake256_inc_init(&r_stream);
    shake256_inc_absorb(&r_stream, seed_r, SEED_SK_LEN);
    shake256_inc_finalize(&r_stream);
#else
    ctx_r = PRG_init(seed_r, SEED_SK_LEN);
    if (ctx_r == NULL)
    {
        ret = QRUOV_ERROR;
        goto cleanup;
    }
#endif
    do
    {
#ifdef QRUOV_R3_PORT
        shake256_inc_squeeze(r, SALT_LEN, &r_stream);
#else
        PRG_yield(ctx_r, SALT_LEN, r);
#endif
        Hash(t, mu, sizeof(mu), r);

        for (int i = 0; i < QRUOV_m; i++)
        {
            t[i] = (uint8_t)gf_sub(t[i], u[i]);
        }

        trials++;
        if (trials >= max_trials)
        {
            ret = QRUOV_SIGN_RETRY_EXHAUSTED;
            goto cleanup;
        }

    } while (rank < QRUOV_m && (gf_check_consistency(L, P, t, rank) == 0));

#ifdef QRUOV_R3_PORT
    expand_sol(x, seed_sol);
#else
    if (rank < QRUOV_m)
    {
        uint8_t seed_sol[SEED_SK_LEN];
        randombytes(seed_sol, SEED_SK_LEN);
        expand_sol(x, seed_sol);
    }
#endif
    gf_LU_solve(L, P, index, t, x, QRUOV_m, rank);

    xgf result[QRUOV_N];
    sig_gen(result, SdT, y, x);
#ifdef QRUOV_R3_PORT
    sig_canonicalize(result);
#endif

    (void)memcpy(sig, r, SALT_LEN);
    size_t bit_offset = (size_t)SALT_LEN * 8u;
    for (int i = 0; i < QRUOV_N; i++)
    {
        store_xgf(result[i], sig, &bit_offset, QRUOV_q_LOG);
    }

    *siglen = QRUOV_SIG_LEN;
    ret = 0;

cleanup:
#ifndef QRUOV_R3_PORT
    if (ctx_r != NULL)
    {
        PRG_final(ctx_r);
    }
#endif
#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
    if (pk_ctx != NULL)
    {
        PRG_PK_final(pk_ctx);
    }
#endif

    secure_zero(seed_sk, sizeof(seed_sk));
    secure_zero(seed_y, sizeof(seed_y));
    secure_zero(SdT, sizeof(SdT));
    secure_zero(y, sizeof(y));

    return ret;
}

int verify(const unsigned char *sig, size_t siglen,
           const unsigned char *m, size_t mlen,
           const unsigned char *pk)
{
    if (sig == NULL || m == NULL || pk == NULL) {
        return QRUOV_ERROR;
    }

#ifdef QRUOV_R3_PORT
    if (!p3_trailing_bits_are_zero(pk))
        return QRUOV_INVALID_INPUT;
#endif

    uint8_t seed_pk[SEED_PK_LEN];
    (void)memcpy(seed_pk, pk, SEED_PK_LEN);

    uint8_t s11[VEC1_LEN] __attribute__((aligned(4)));
    uint8_t s12[VEC2_LEN] __attribute__((aligned(4)));
    uint8_t s22[VEC3_LEN] __attribute__((aligned(4)));

    if (expand_sig(sig, (int)siglen, s11, s12, s22) != 0) {
        return QRUOV_INVALID_INPUT;
    }

    uint8_t r[SALT_LEN];
    (void)memcpy(r, sig, SALT_LEN);

    uint8_t mu[MU_LEN];
    compute_mu(seed_pk, SEED_PK_LEN, m, mlen, mu, MU_LEN);

    uint8_t t[QRUOV_m];
    Hash(t, mu, sizeof(mu), r);
    size_t pbit_offset = (size_t)SEED_PK_LEN * 8u;
    uint32_t ret = 0u;

#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
    PRG_PK_CTX *pk_ctx = PRG_PK_init(seed_pk);
    if (pk_ctx == NULL) {
        return QRUOV_ERROR;
    }
    for (int i = 0; i < QRUOV_m; i++)
    {
        uint32_t sum = 0;

        sum += acc_Pi1(pk_ctx, i, s11);
        sum += acc_Pi2(pk_ctx, i, s12);
        uint32_t value3;
        if (acc_Pi3(pk, &pbit_offset, s22, &value3) != 0) {
            PRG_PK_final(pk_ctx);
            return QRUOV_INVALID_INPUT;
        }
        sum += value3;
        sum = gf_reduce(sum);

        ret |= sum ^ t[i];
    }
    PRG_PK_final(pk_ctx);
#else
    for (int i = 0; i < QRUOV_m; i++)
    {
        uint32_t sum = 0;

        sum += acc_Pi1(seed_pk, i, s11);
        sum += acc_Pi2(seed_pk, i, s12);
        uint32_t value3;
        if (acc_Pi3(pk, &pbit_offset, s22, &value3) != 0)
            return QRUOV_INVALID_INPUT;
        sum += value3;
        sum = gf_reduce(sum);

        ret |= sum ^ t[i];
    }
#endif

    return (int)ret;
}
