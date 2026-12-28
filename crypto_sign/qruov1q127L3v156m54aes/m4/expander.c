#include "params.h"
#include "prg.h"
#include "sample.h"
#include "gf.h"
#include "memio.h"
#include "expander.h"
#include <fips202.h>

/*
 * Round 3 uses SHAKE256 for values derived from secret or signing seeds.
 * Public-polynomial expansion deliberately remains on sample_with_prg(): its
 * AES-CTR stream is the selected public-input PRG for this implementation.
 */
#ifdef QRUOV_R3_PORT
void prepare_seed_pk_from_seed(uint8_t seed_pk[SEED_PK_LEN],
                               const uint8_t seed_sk[SEED_SK_LEN])
{
    static const uint8_t domain_separator[2] = {0x00, 0x01};
    shake256incctx ctx;

    shake256_inc_init(&ctx);
    shake256_inc_absorb(&ctx, seed_sk, SEED_SK_LEN);
    shake256_inc_absorb(&ctx, domain_separator, sizeof(domain_separator));
    shake256_inc_finalize(&ctx);
    shake256_inc_squeeze(seed_pk, SEED_PK_LEN, &ctx);
}
#endif
static inline void expand_xgf(xgf *out, const uint8_t *vec)
{
    *out = XGF_ENCODE(vec[0], vec[1], vec[2]);
}

void expand_symmetric_matrix_VxV_asm(xgf *mat, const uint8_t *vec);
void expand_symmetric_matrix_VxV_asm_unroll4(xgf *mat, const uint8_t *vec);

#if ((QRUOV_V & 3) == 0)
#define EXPAND_VXV expand_symmetric_matrix_VxV_asm_unroll4
#else
#define EXPAND_VXV expand_symmetric_matrix_VxV_asm
#endif

void expand_matrix_MxV_asm(xgf *mat, const uint8_t *vec);
void expand_matrix_MxV_asm_unroll4(xgf *mat, const uint8_t *vec);

#if ((QRUOV_V & 3) == 0)
#define EXPAND_MXV expand_matrix_MxV_asm_unroll4
#else
#define EXPAND_MXV expand_matrix_MxV_asm
#endif

void expand_skT(xgf *SdT, const uint8_t *seed_sk)
{
    uint8_t vec[QRUOV_tau_n2];
#ifdef QRUOV_R3_PORT
    static const uint8_t domain_separator[2] = {0x00, 0x00};
    shake256incctx ctx;

    shake256_inc_init(&ctx);
    shake256_inc_absorb(&ctx, seed_sk, SEED_SK_LEN);
    shake256_inc_absorb(&ctx, domain_separator, sizeof(domain_separator));
    shake256_inc_finalize(&ctx);
    shake256_inc_squeeze(vec, sizeof(vec), &ctx);
    rejection_sample(vec, sizeof(vec), QRUOV_n2);
#else
    sample_with_prg(seed_sk, 0, (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec);
#endif
    EXPAND_MXV(SdT, vec);

    /* vec is derived from seed_sk */
    secure_zero(vec, sizeof(vec));
}

void expand_pk1(xgf *Pi1, const uint8_t *seed_pk, int i)
{
    uint8_t vec1[QRUOV_tau_n1];
    sample_with_prg(seed_pk, (uint8_t)(2u * (uint32_t)i), (size_t)QRUOV_tau_n1, (size_t)QRUOV_n1, vec1);
    EXPAND_VXV(Pi1, vec1);
}

static void expand_pk2T(xgf *Pi2T, const uint8_t *seed_pk, int i)
{
    uint8_t vec2[QRUOV_tau_n2];
    sample_with_prg(seed_pk, (uint8_t)(2u * (uint32_t)i + 1u), (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec2);
    EXPAND_MXV(Pi2T, vec2);
}

static void expand_pk2T_dot_y_from_vec(xgf *out, const uint8_t *vec2, const xgf *y)
{
    for (int row = 0; row < QRUOV_M; row++)
    {
        const uint8_t *src = vec2 + row * QRUOV_L;
        uint32_t acc0 = 0, acc1 = 0, acc2 = 0;

        for (int col = 0; col < QRUOV_V; col++)
        {
            uint32_t tmp0, tmp1, tmp2;
            xgf elem = XGF_ENCODE(src[0], src[1], src[2]);
            xgf_mul_unreduced(&tmp0, &tmp1, &tmp2, elem, y[col]);
            acc0 += tmp0;
            acc1 += tmp1;
            acc2 += tmp2;
            src += QRUOV_M * QRUOV_L;
        }

        out[row] = XGF_ENCODE(gf_reduce(acc0), gf_reduce(acc1), gf_reduce(acc2));
    }
}

void expand_pkT(xgf *Pi1, xgf *Pi2T, const uint8_t *seed_pk, int i)
{
    expand_pk1(Pi1, seed_pk, i);
    expand_pk2T(Pi2T, seed_pk, i);
}

void expand_pk2T_dot_y(xgf *out, const uint8_t *seed_pk, int i, const xgf *y)
{
    uint8_t vec2[QRUOV_tau_n2];
    sample_with_prg(seed_pk, (uint8_t)(2u * (uint32_t)i + 1u), (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec2);
    expand_pk2T_dot_y_from_vec(out, vec2, y);
}

void expand_pk1_seed_and_pk2T_dot_y(xgf *Pi1, xgf *pk2T_dot_y,
                                   const uint8_t *seed_pk, int i,
                                   const xgf *y)
{
    uint8_t vec1[QRUOV_tau_n1];
    uint8_t vec2[QRUOV_tau_n2];

    sample_with_prg(seed_pk, (uint8_t)(2u * (uint32_t)i), (size_t)QRUOV_tau_n1, (size_t)QRUOV_n1, vec1);
    EXPAND_VXV(Pi1, vec1);

    sample_with_prg(seed_pk, (uint8_t)(2u * (uint32_t)i + 1u), (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec2);
    expand_pk2T_dot_y_from_vec(pk2T_dot_y, vec2, y);
}

#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
void expand_pkT_ctx(xgf *Pi1, xgf *Pi2T, PRG_PK_CTX *ctx, int i)
{
    uint8_t vec1[QRUOV_tau_n1];
    uint8_t vec2[QRUOV_tau_n2];

    /* Use the expand_pk1 operation with the supplied context. */
    sample_with_prg_pk(ctx, (uint8_t)(2u * (uint32_t)i), (size_t)QRUOV_tau_n1, (size_t)QRUOV_n1, vec1);
    EXPAND_VXV(Pi1, vec1);

    /* Use the expand_pk2T operation with the supplied context. */
    sample_with_prg_pk(ctx, (uint8_t)(2u * (uint32_t)i + 1u), (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec2);
    EXPAND_MXV(Pi2T, vec2);
}

void expand_pk1_ctx_and_pk2T_dot_y(xgf *Pi1, xgf *pk2T_dot_y, PRG_PK_CTX *ctx, int i, const xgf *y)
{
    uint8_t vec1[QRUOV_tau_n1];
    uint8_t vec2[QRUOV_tau_n2];

    sample_with_prg_pk(ctx, (uint8_t)(2u * (uint32_t)i), (size_t)QRUOV_tau_n1, (size_t)QRUOV_n1, vec1);
    EXPAND_VXV(Pi1, vec1);

    sample_with_prg_pk(ctx, (uint8_t)(2u * (uint32_t)i + 1u), (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec2);
    expand_pk2T_dot_y_from_vec(pk2T_dot_y, vec2, y);
}

void expand_pk2T_dot_y_ctx(xgf *out, PRG_PK_CTX *ctx, int i, const xgf *y)
{
    uint8_t vec2[QRUOV_tau_n2];
    sample_with_prg_pk(ctx, (uint8_t)(2u * (uint32_t)i + 1u), (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec2);
    expand_pk2T_dot_y_from_vec(out, vec2, y);
}
#endif

void expand_y(xgf *vec, const uint8_t *seed_y)
{
    uint8_t tmp[QRUOV_tau_v];
#ifdef QRUOV_R3_PORT
    shake256incctx ctx;
    shake256_inc_init(&ctx);
    shake256_inc_absorb(&ctx, seed_y, SEED_SK_LEN);
    shake256_inc_finalize(&ctx);
    shake256_inc_squeeze(tmp, sizeof(tmp), &ctx);
    rejection_sample(tmp, sizeof(tmp), QRUOV_n4);
#else
    sample_with_prg(seed_y, 0, (size_t)QRUOV_tau_v, (size_t)QRUOV_n4, tmp);
#endif

    for (int i = 0; i < QRUOV_V; i++)
    {
        expand_xgf(&vec[i], tmp + i * QRUOV_L);
    }

    /* tmp is derived from seed_y */
    secure_zero(tmp, sizeof(tmp));
}

void expand_sol(uint8_t *vec, const uint8_t *seed_sol)
{
    uint8_t tmp[QRUOV_tau_m];
#ifdef QRUOV_R3_PORT
    shake256incctx ctx;
    shake256_inc_init(&ctx);
    shake256_inc_absorb(&ctx, seed_sol, SEED_SK_LEN);
    shake256_inc_finalize(&ctx);
    shake256_inc_squeeze(tmp, sizeof(tmp), &ctx);
    rejection_sample(tmp, sizeof(tmp), QRUOV_n3);
#else
    sample_with_prg(seed_sol, 0, (size_t)QRUOV_tau_m, (size_t)QRUOV_n3, tmp);
#endif

    for (int i = 0; i < QRUOV_m; i++)
    {
        vec[i] = tmp[i];
    }
}
