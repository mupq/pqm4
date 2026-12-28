#include "qruov.h"
#include "qrop.h"
#include "expander.h"
#include "hash.h"
#include <randombytes.h>
#include <fips202.h>

/* As in the base keygen, workspace is static and calls are not reentrant.
 * Share it between keygen/sign/verify to fit the larger C matrices on M4. */
static xgf work_sdt[QRUOV_M * QRUOV_V];
static xgf work_pi1[QRUOV_V * QRUOV_V];
static xgf work_pi2t[QRUOV_M * QRUOV_V];
static xgf work_pi3[QRUOV_M * QRUOV_M];

int keygen(unsigned char *pk, unsigned char *sk)
{
    if (pk == NULL || sk == NULL) return QRUOV_ERROR;
    uint8_t seed_sk[SEED_SK_LEN], seed_pk[SEED_PK_LEN];
    randombytes(seed_sk, sizeof(seed_sk));
    prepare_seed_pk_from_seed(seed_pk, seed_sk);
    expand_skT(work_sdt, seed_sk);
    memset(pk, 0, QRUOV_PK_LEN);
    memcpy(pk, seed_pk, SEED_PK_LEN);
    size_t offset = SEED_PK_LEN * 8u;
    for (int i = 0; i < QRUOV_m; i++) {
        expand_pkT(work_pi1, work_pi2t, seed_pk, i);
        generate_Pi3(work_pi3, work_sdt, work_pi1, work_pi2t);
        store_Pi3(work_pi3, pk, &offset, QRUOV_q_LOG);
    }
    memcpy(sk, seed_sk, SEED_SK_LEN);
    secure_zero(seed_sk, sizeof(seed_sk));
    secure_zero(work_sdt, sizeof(work_sdt));
    return 0;
}

int sign(unsigned char *sig, size_t *siglen, const unsigned char *m, size_t mlen,
         const unsigned char *sk)
{
    if (sig == NULL || siglen == NULL || m == NULL || sk == NULL) return QRUOV_ERROR;
    *siglen = 0;
    int ret = QRUOV_ERROR;
    uint8_t seed_pk[SEED_PK_LEN], seed_y[SEED_SK_LEN];
    uint8_t seed_r[SEED_SK_LEN], seed_sol[SEED_SK_LEN];
    uint8_t lu[QRUOV_m * QRUOV_m], u[QRUOV_m], rhs[QRUOV_m], oil[QRUOV_m];
    uint8_t p[QRUOV_m], index[QRUOV_m], mu[MU_LEN], salt[SALT_LEN];
    xgf y[QRUOV_V], yb[QRUOV_V], result[QRUOV_N];
    prepare_seed_pk_from_seed(seed_pk, sk);
    /* Same three draws and call order as PC R3, including signing failure. */
    randombytes(seed_y, sizeof(seed_y));
    randombytes(seed_r, sizeof(seed_r));
    randombytes(seed_sol, sizeof(seed_sol));
    expand_y(y, seed_y);
    expand_skT(work_sdt, sk);
    for (int i = 0; i < QRUOV_m; i++) {
        expand_pkT(work_pi1, work_pi2t, seed_pk, i);
        for (int k = 0; k < QRUOV_V; k++)
            xgf_dot(&yb[k], &work_pi1[k * QRUOV_V], y, QRUOV_V);
        for (int k = 0; k < QRUOV_M; k++) {
            xgf a, b;
            xgf_dot(&a, &work_pi2t[k * QRUOV_V], y, QRUOV_V);
            xgf_dot(&b, &work_sdt[k * QRUOV_V], yb, QRUOV_V);
            xgf_sub(&a, &a, &b);
            for (int j = 0; j < QRUOV_L; j++)
                lu[i * QRUOV_m + k * QRUOV_L + QRUOV_perm(j)] = gf_mul(2, a.c[j]);
        }
        xgf value;
        xgf_dot(&value, y, yb, QRUOV_V);
        u[i] = value.c[QRUOV_perm(0)];
    }
    int rank = gf_LU_decompose(lu, p, index, QRUOV_m);
    if (rank < QRUOV_m - QRUOV_delta) goto cleanup;
    compute_mu(seed_pk, SEED_PK_LEN, m, mlen, mu, sizeof(mu));
    expand_sol(oil, seed_sol);
    shake256incctx stream;
    shake256_inc_init(&stream);
    shake256_inc_absorb(&stream, seed_r, sizeof(seed_r));
    shake256_inc_finalize(&stream);
    int solved = 0;
    /* Retain the PQM4 bound; PC R3 searches until a consistent salt is found. */
    for (int trial = 0; trial < 100000; trial++) {
        shake256_inc_squeeze(salt, sizeof(salt), &stream);
        Hash(rhs, mu, sizeof(mu), salt);
        for (int i = 0; i < QRUOV_m; i++) rhs[i] = gf_sub(rhs[i], u[i]);
        if (rank == QRUOV_m || gf_check_consistency(lu, p, rhs, rank)) {
            solved = 1;
            break;
        }
    }
    shake256_inc_ctx_release(&stream);
    if (!solved) goto cleanup;
    gf_LU_solve(lu, p, index, rhs, oil, QRUOV_m, rank);
    sig_gen(result, work_sdt, y, oil);
    sig_canonicalize(result);
    memset(sig, 0, QRUOV_SIG_LEN);
    memcpy(sig, salt, SALT_LEN);
    size_t offset = SALT_LEN * 8u;
    for (int i = 0; i < QRUOV_N; i++) store_xgf(&result[i], sig, &offset, QRUOV_q_LOG);
    *siglen = QRUOV_SIG_LEN;
    ret = 0;
cleanup:
    secure_zero(seed_y, sizeof(seed_y));
    secure_zero(seed_r, sizeof(seed_r));
    secure_zero(seed_sol, sizeof(seed_sol));
    secure_zero(work_sdt, sizeof(work_sdt));
    secure_zero(y, sizeof(y));
    secure_zero(yb, sizeof(yb));
    secure_zero(oil, sizeof(oil));
    secure_zero(lu, sizeof(lu));
    secure_zero(result, sizeof(result));
    return ret;
}

int verify(const unsigned char *sig, size_t siglen, const unsigned char *m,
           size_t mlen, const unsigned char *pk)
{
    if (sig == NULL || m == NULL || pk == NULL || siglen != QRUOV_SIG_LEN) return QRUOV_ERROR;
    if (!trailing_bits_are_zero(pk, SEED_PK_LEN * 8u + P3_BITSTREAM_SIZE) ||
        !trailing_bits_are_zero(sig, SALT_LEN * 8u + QRUOV_n * QRUOV_q_LOG)) return QRUOV_INVALID_INPUT;
    xgf s[QRUOV_N], tmp_v[QRUOV_V], tmp_m[QRUOV_M];
    size_t offset = SALT_LEN * 8u;
    for (int i = 0; i < QRUOV_N; i++)
        if (load_xgf(&s[i], sig, &offset, QRUOV_q_LOG)) return QRUOV_INVALID_INPUT;
    if (!sig_is_canonical(s)) return QRUOV_INVALID_INPUT;
    uint8_t mu[MU_LEN], t[QRUOV_m];
    compute_mu(pk, SEED_PK_LEN, m, mlen, mu, sizeof(mu));
    Hash(t, mu, sizeof(mu), sig);
    offset = SEED_PK_LEN * 8u;
    uint32_t ret = 0;
    for (int i = 0; i < QRUOV_m; i++) {
        xgf a, b, c;
        expand_pkT(work_pi1, work_pi2t, pk, i);
        for (int j = 0; j < QRUOV_V; j++)
            xgf_dot(&tmp_v[j], &work_pi1[j * QRUOV_V], s, QRUOV_V);
        xgf_dot(&a, s, tmp_v, QRUOV_V);
        for (int j = 0; j < QRUOV_M; j++)
            xgf_dot(&tmp_m[j], &work_pi2t[j * QRUOV_V], s, QRUOV_V);
        xgf_dot(&b, s + QRUOV_V, tmp_m, QRUOV_M);
        if (load_Pi3(work_pi3, pk, &offset)) return QRUOV_INVALID_INPUT;
        for (int j = 0; j < QRUOV_M; j++)
            xgf_dot(&tmp_m[j], &work_pi3[j * QRUOV_M], s + QRUOV_V, QRUOV_M);
        xgf_dot(&c, s + QRUOV_V, tmp_m, QRUOV_M);
        uint8_t lhs = gf_reduce(a.c[QRUOV_perm(0)] + 2u * b.c[QRUOV_perm(0)] + c.c[QRUOV_perm(0)]);
        ret |= lhs ^ t[i];
    }
    return (int)ret;
}
