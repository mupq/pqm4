#ifndef EXPANDER_H
#define EXPANDER_H

#include <stdint.h>
#include "gf.h"

void expand_y(xgf *vec, const uint8_t *seed_V);
void expand_sol(uint8_t *vec, const uint8_t *seed_sol);

#ifdef QRUOV_R3_PORT
void prepare_seed_pk_from_seed(uint8_t seed_pk[SEED_PK_LEN],
                               const uint8_t seed_sk[SEED_SK_LEN]);
#endif

void expand_skT(xgf *SdT, const uint8_t *seed_sk);
void expand_pk1(xgf *Pi1, const uint8_t *seed_pk, int i);
void expand_pkT(xgf *Pi1, xgf *Pi2T, const uint8_t *seed_pk, int i);

void expand_pk1_seed_and_pk2T_dot_y(xgf *Pi1, xgf *pk2T_dot_y,
                                   const uint8_t *seed_pk, int i,
                                   const xgf *y);
void expand_pk2T_dot_y(xgf *out, const uint8_t *seed_pk, int i, const xgf *y);

#if PRG_MODE == AES && defined(QRUOV_PK_USE_PUBLICINPUTS_FAST)
#include "prg.h"

void expand_pkT_ctx(xgf *Pi1, xgf *Pi2T, PRG_PK_CTX *ctx, int i);

void expand_pk1_ctx_and_pk2T_dot_y(xgf *Pi1, xgf *pk2T_dot_y, PRG_PK_CTX *ctx, int i, const xgf *y);
void expand_pk2T_dot_y_ctx(xgf *out, PRG_PK_CTX *ctx, int i, const xgf *y);
#endif

#endif
