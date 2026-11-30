#include "expander.h"
#include "prg.h"
#include "sample.h"
#include "memio.h"
#include <fips202.h>

static void secret_sample(uint8_t *out, size_t tau, size_t n, const uint8_t *seed, int domain)
{
    shake256incctx ctx;
    shake256_inc_init(&ctx);
    shake256_inc_absorb(&ctx, seed, SEED_SK_LEN);
    if (domain >= 0) {
        uint8_t separator[2] = {0, (uint8_t)domain};
        shake256_inc_absorb(&ctx, separator, sizeof(separator));
    }
    shake256_inc_finalize(&ctx);
    shake256_inc_squeeze(out, tau, &ctx);
    shake256_inc_ctx_release(&ctx);
    rejection_sample(out, tau, n);
}
void prepare_seed_pk_from_seed(uint8_t seed_pk[SEED_PK_LEN], const uint8_t seed_sk[SEED_SK_LEN])
{
    shake256incctx ctx;
    uint8_t domain[2] = {0, 1};
    shake256_inc_init(&ctx);
    shake256_inc_absorb(&ctx, seed_sk, SEED_SK_LEN);
    shake256_inc_absorb(&ctx, domain, sizeof(domain));
    shake256_inc_finalize(&ctx);
    shake256_inc_squeeze(seed_pk, SEED_PK_LEN, &ctx);
    shake256_inc_ctx_release(&ctx);
}
static void transpose_coefficients(xgf *out, const uint8_t *in)
{
#if QRUOV_L10_ASM_ENABLED
    expand_matrix_MxV_l10_asm_unroll4(out, in);
#else
    for (int i = 0; i < QRUOV_V; i++) {
        for (int j = 0; j < QRUOV_M; j++) {
            memcpy(out[j * QRUOV_V + i].c, in + (i * QRUOV_M + j) * QRUOV_L, QRUOV_L);
        }
    }
#endif
}
void expand_skT(xgf *sdt, const uint8_t *seed)
{
    uint8_t vec[QRUOV_tau_n2];
    secret_sample(vec, sizeof(vec), QRUOV_n2, seed, 0);
    transpose_coefficients(sdt, vec);
    secure_zero(vec, sizeof(vec));
}
void expand_pkT(xgf *pi1, xgf *pi2t, const uint8_t *seed_pk, int equation)
{
    uint8_t vec1[QRUOV_tau_n1];
    uint8_t vec2[QRUOV_tau_n2];
    sample_with_prg(seed_pk, (uint8_t)(2 * equation), sizeof(vec1), QRUOV_n1, vec1);
    sample_with_prg(seed_pk, (uint8_t)(2 * equation + 1), sizeof(vec2), QRUOV_n2, vec2);
#if QRUOV_L10_ASM_ENABLED
    expand_symmetric_matrix_VxV_l10_asm_unroll4(pi1, vec1);
#else
    size_t offset = 0;
    for (int i = 0; i < QRUOV_V; i++) {
        for (int j = i; j < QRUOV_V; j++) {
            memcpy(pi1[i * QRUOV_V + j].c, vec1 + offset, QRUOV_L);
            pi1[j * QRUOV_V + i] = pi1[i * QRUOV_V + j];
            offset += QRUOV_L;
        }
    }
#endif
    transpose_coefficients(pi2t, vec2);
}
void expand_y(xgf *y, const uint8_t *seed)
{
    uint8_t vec[QRUOV_tau_v];
    secret_sample(vec, sizeof(vec), QRUOV_v, seed, -1);
    for (int i = 0; i < QRUOV_V; i++) memcpy(y[i].c, vec + i * QRUOV_L, QRUOV_L);
    secure_zero(vec, sizeof(vec));
}
void expand_sol(uint8_t *free_values, const uint8_t *seed)
{
    uint8_t vec[QRUOV_tau_m];
    secret_sample(vec, sizeof(vec), QRUOV_m, seed, -1);
    memcpy(free_values, vec, QRUOV_m);
    secure_zero(vec, sizeof(vec));
}
