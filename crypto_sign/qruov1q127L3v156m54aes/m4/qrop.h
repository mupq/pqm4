#ifndef QROP_H
#define QROP_H

#include <stdint.h>
#include "params.h"
#include "memio.h"
#include "gf.h"
#include "qruov_asm.h"
#include "sample.h"

#define QRUOV_SIG_PART_ALL_ZERO (-1)

void generate_Pi3(xgf *Pi3, const xgf *SdT, const xgf *Pi1, const xgf *Pi2T);

int gf_LU_decompose(uint8_t *LU, uint8_t *P, uint8_t *index, int dim);
int gf_check_consistency(const uint8_t *LU, const uint8_t *P, const uint8_t *t, int rank);
void gf_LU_solve(const uint8_t *LU, const uint8_t *P, const uint8_t *index,
                 const uint8_t *b, uint8_t *x, int dim, int rank);
void sig_gen(xgf *out, const xgf *SdT, const xgf *y, const uint8_t *x);

/* Return QRUOV_SIG_PART_ALL_ZERO if every coefficient is zero; otherwise
 * return whether the first nonzero coefficient selects s rather than -s. */
static inline int sig_part_is_canonical(const xgf *sig, int len)
{
    for (int i = 0; i < len; i++)
    {
        uint8_t a0 = (uint8_t)XGF_EXTRACT0(sig[i]);
        uint8_t a1 = (uint8_t)XGF_EXTRACT1(sig[i]);
        uint8_t a2 = (uint8_t)XGF_EXTRACT2(sig[i]);
        if (a0 != 0u) return a0 <= (QRUOV_q - 1u) / 2u;
        if (a1 != 0u) return a1 <= (QRUOV_q - 1u) / 2u;
        if (a2 != 0u) return a2 <= (QRUOV_q - 1u) / 2u;
    }
    return QRUOV_SIG_PART_ALL_ZERO;
}

static inline int sig_is_canonical(const xgf *s1, const xgf *s2)
{
    int canonical = sig_part_is_canonical(s1, QRUOV_V);
    if (canonical != QRUOV_SIG_PART_ALL_ZERO) return canonical;
    canonical = sig_part_is_canonical(s2, QRUOV_M);
    return canonical == QRUOV_SIG_PART_ALL_ZERO ? true : canonical;
}

static inline void sig_canonicalize(xgf *sig)
{
    if (sig_is_canonical(sig, sig + QRUOV_V)) return;
    for (int i = 0; i < QRUOV_N; i++)
    {
        xgf_sub(&sig[i], 0, sig[i]);
    }
}

/* For VERIFY */
static inline void sigmap_sym(const xgf *si, uint8_t *sii, int len)
{
    uint8_t *dst = sii;
    for (int i = 0; i < len; i++)
    {
        uint32_t ur0, ur1, ur2;
        xgf si_i = si[i];
        /* Precompute a0, a1, and a2 from si[i]. */
        uint32_t a0 = XGF_EXTRACT0(si_i);
        uint32_t a1 = XGF_EXTRACT1(si_i);
        uint32_t a2 = XGF_EXTRACT2(si_i);

        /* Handle the diagonal case i == j before the loop. */
        xgf_mul_unreduced_with_a(&ur0, &ur1, &ur2, a0, a1, a2, si_i);

        *dst++ = (uint8_t)gf_reduce(ur0);
        *dst++ = (uint8_t)gf_reduce(ur2);
        *dst++ = (uint8_t)gf_reduce(ur1);

        /* Start at i + 1 because the diagonal case i == j is already handled. */
        for (int j = i + 1; j < len; j++)
        {
            xgf_mul_unreduced_with_a(&ur0, &ur1, &ur2, a0, a1, a2, si[j]);
            ur0 *= 2;
            ur1 *= 2;
            ur2 *= 2;
            *dst++ = (uint8_t)gf_reduce(ur0);
            *dst++ = (uint8_t)gf_reduce(ur2);
            *dst++ = (uint8_t)gf_reduce(ur1);
        }
    }
}

static inline void sigmap(const xgf *si, const xgf *sj, uint8_t *sij,
                          int row, int col)
{
    uint8_t *dst = sij;
    for (int i = 0; i < row; i++)
    {
        uint32_t ur0, ur1, ur2;
        /* Precompute a0, a1, and a2 from si[i]. */
        uint32_t a0 = XGF_EXTRACT0(si[i]);
        uint32_t a1 = XGF_EXTRACT1(si[i]);
        uint32_t a2 = XGF_EXTRACT2(si[i]);

        for (int j = 0; j < col; j++)
        {
            /* Pass the precomputed a0, a1, and a2. */
            xgf_mul_unreduced_with_a(&ur0, &ur1, &ur2, a0, a1, a2, sj[j]);
            *dst++ = (uint8_t)gf_reduce(ur0);
            *dst++ = (uint8_t)gf_reduce(ur2);
            *dst++ = (uint8_t)gf_reduce(ur1);
        }
    }
}

static inline int expand_sig(const uint8_t *sig, int siglen,
                             uint8_t *s11, uint8_t *s12, uint8_t *s22)
{
    xgf s1[QRUOV_V];
    xgf s2[QRUOV_M];
    size_t sbit_offset = (size_t)SALT_LEN * 8u;

    for (int i = 0; i < QRUOV_V; i++)
    {
        if (load_xgf(&s1[i], sig, &sbit_offset, QRUOV_q_LOG) != 0)
            return QRUOV_INVALID_INPUT;
    }
    for (int i = 0; i < QRUOV_M; i++)
    {
        if (load_xgf(&s2[i], sig, &sbit_offset, QRUOV_q_LOG) != 0)
            return QRUOV_INVALID_INPUT;
    }

    if ((sbit_offset + 7u) / 8u != (size_t)siglen)
        return QRUOV_INVALID_INPUT;

#ifdef QRUOV_R3_PORT
    /* Bits above the last packed coefficient must be zero. */
    const unsigned int used_bits = (unsigned int)(sbit_offset & 7u);
    if (used_bits != 0u &&
        (sig[siglen - 1] & (uint8_t)(0xffu << used_bits)) != 0u)
        return QRUOV_INVALID_INPUT;

    if (!sig_is_canonical(s1, s2))
        return QRUOV_INVALID_INPUT;
#endif

    sigmap_sym(s1, s11, QRUOV_V);
    sigmap(s1, s2, s12, QRUOV_V, QRUOV_M);
    sigmap_sym(s2, s22, QRUOV_M);

    return 0;
}

#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
static inline uint32_t acc_Pi1(PRG_PK_CTX *pk_ctx, int i, const uint8_t *s11)
{
    uint8_t vec1[QRUOV_tau_n1] __attribute__((aligned(4)));
    sample_with_prg_pk(pk_ctx, 2 * i, (size_t)QRUOV_tau_n1, (size_t)QRUOV_n1, vec1);
    return acc_bilinear_127(s11, vec1, VEC1_LEN);
}
#else
static inline uint32_t acc_Pi1(const uint8_t *seed_pk, int i, const uint8_t *s11)
{
    uint8_t vec1[QRUOV_tau_n1] __attribute__((aligned(4)));
    sample_with_prg(seed_pk, 2 * i, (size_t)QRUOV_tau_n1, (size_t)QRUOV_n1, vec1);
    return acc_bilinear_127(s11, vec1, VEC1_LEN);
}
#endif


#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
static inline uint32_t acc_Pi2(PRG_PK_CTX *pk_ctx, int i, const uint8_t *s12)
{
    uint8_t vec2[QRUOV_tau_n2] __attribute__((aligned(4)));
    sample_with_prg_pk(pk_ctx, 2 * i + 1, (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec2);
    return acc_bilinear_127(s12, vec2, VEC2_LEN) << 1;
}
#else
static inline uint32_t acc_Pi2(const uint8_t *seed_pk, int i, const uint8_t *s12)
{
    uint8_t vec2[QRUOV_tau_n2] __attribute__((aligned(4)));
    sample_with_prg(seed_pk, 2 * i + 1, (size_t)QRUOV_tau_n2, (size_t)QRUOV_n2, vec2);
    return acc_bilinear_127(s12, vec2, VEC2_LEN) << 1;
}
#endif

#ifdef QRUOV_R3_PORT
/* P3 is packed continuously after the public seed. */
static inline int p3_trailing_bits_are_zero(const uint8_t *pk)
{
    const size_t p3_bits = (size_t)QRUOV_m * (size_t)VEC3_LEN * QRUOV_q_LOG;
    const unsigned int used_bits = (unsigned int)(p3_bits & 7u);

    if (used_bits == 0u) return true;
    return (pk[SEED_PK_LEN + p3_bits / 8u] &
            (uint8_t)(0xffu << used_bits)) == 0u;
}
#endif

static inline int acc_Pi3(const uint8_t *pk, size_t *pbit_offset,
                           const uint8_t *s22, uint32_t *value)
{
    uint8_t vec3[VEC3_LEN] __attribute__((aligned(4)));
    if (load_vec3(vec3, pk, pbit_offset) != 0)
        return QRUOV_INVALID_INPUT;
    *value = acc_bilinear_127(s22, vec3, VEC3_LEN);
    return 0;
}
#endif
