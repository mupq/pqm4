#ifndef HASH_H
#define HASH_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "params.h"
#include "sample.h"

#include <fips202.h>

static inline void compute_mu(const uint8_t *seedpk, size_t seedpk_len,
                              const uint8_t *msg, size_t msg_len,
                              uint8_t *mu, size_t mu_len)
{
    shake256incctx state;
    shake256_inc_init(&state);
    shake256_inc_absorb(&state, seedpk, seedpk_len);
    shake256_inc_absorb(&state, msg, msg_len);
    shake256_inc_finalize(&state);
    shake256_inc_squeeze(mu, mu_len, &state);
}

static inline void Hash(uint8_t *rvec, const uint8_t *mu, size_t mu_len,
                        const uint8_t *r)
{
    uint8_t shake_buf[QRUOV_tau_m];

    shake256incctx state;
    shake256_inc_init(&state);
    shake256_inc_absorb(&state, mu, mu_len);
    shake256_inc_absorb(&state, r, SALT_LEN);
    shake256_inc_finalize(&state);
    shake256_inc_squeeze(shake_buf, (size_t)QRUOV_tau_m, &state);

    rejection_sample(shake_buf, QRUOV_tau_m, QRUOV_m);
    (void)memcpy(rvec, shake_buf, QRUOV_m);
}

#endif
