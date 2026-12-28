#ifndef QRUOV_L10_EXPANDER_H
#define QRUOV_L10_EXPANDER_H

#include "gf.h"
void prepare_seed_pk_from_seed(uint8_t seed_pk[SEED_PK_LEN], const uint8_t seed_sk[SEED_SK_LEN]);
void expand_skT(xgf *sdt, const uint8_t *seed);
void expand_pkT(xgf *pi1, xgf *pi2t, const uint8_t *seed_pk, int equation);
void expand_y(xgf *y, const uint8_t *seed);
void expand_sol(uint8_t *free_values, const uint8_t *seed);

#endif
