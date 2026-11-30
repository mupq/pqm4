#ifndef QRUOV_L10_QROP_H
#define QRUOV_L10_QROP_H

#include "memio.h"
void generate_Pi3(xgf *pi3, const xgf *sdt, const xgf *pi1, const xgf *pi2t);
int gf_LU_decompose(uint8_t *lu, uint8_t *permutation, uint8_t *index, int dim);
int gf_check_consistency(const uint8_t *lu, const uint8_t *permutation, const uint8_t *rhs, int rank);
void gf_LU_solve(const uint8_t *lu, const uint8_t *permutation, const uint8_t *index,
                 const uint8_t *rhs, uint8_t *x, int dim, int rank);
void sig_gen(xgf *out, const xgf *sdt, const xgf *y, const uint8_t *oil);
static inline int sig_is_canonical(const xgf *s)
{
    for (int i = 0; i < QRUOV_N; i++) {
        for (int j = 0; j < QRUOV_L; j++)
            if (s[i].c[j]) return s[i].c[j] <= (QRUOV_q - 1u) / 2u;
    }
    return true;
}
static inline void sig_canonicalize(xgf *s)
{
    if (sig_is_canonical(s)) return;
    for (int i = 0; i < QRUOV_N; i++)
        for (int j = 0; j < QRUOV_L; j++) s[i].c[j] = gf_sub(0, s[i].c[j]);
}

#endif
