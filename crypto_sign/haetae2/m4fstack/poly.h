/*
 * Copyright 2026 YoungBeom Kim, Christine van Vredendaal, Gustavo Banegas, and Seog Chung Seo
 * Modifications Copyright 2026 MinGi Kim.
 *
 * Derived from the HAETAE reference implementation, Copyright (c) 2026
 * Team HAETAE, MIT License (see LICENSE).
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
// clang-format off
#ifndef HAETAE_POLY_H
#define HAETAE_POLY_H

#include "params.h"
#include "reduce.h"
#include "sampler.h"
#include "symmetric.h"
#include <stdint.h>
#include <stddef.h>

typedef struct {
    int32_t coeffs[N];
} poly;

typedef struct {
    int16_t coeffs[N];
} poly16;

typedef struct {
    int8_t coeffs[N];
} poly8;

static inline int32_t polyeta_coeff(const uint8_t *a, unsigned int i) {
    return ETA - ((a[i >> 2] >> (2 * (i & 3))) & 3);
}

#if D == 1
static inline int32_t poly2eta_coeff(const uint8_t *a, unsigned int i) {
    const unsigned int bit = 3 * i;
    uint32_t t = a[bit >> 3];
    if ((bit & 7) > 5)
        t |= (uint32_t)a[(bit >> 3) + 1] << 8;
    return 2 * ETA - (int32_t)((t >> (bit & 7)) & 7);
}
#endif

#define poly_uniform_frozen_pointwise_montgomery_set HAETAE_NAMESPACE(poly_uniform_frozen_pointwise_montgomery_set)
void poly_uniform_frozen_pointwise_montgomery_set(poly16 *dest, const uint8_t seed[SEEDBYTES], uint16_t nonce, const poly16 *src_hat);
#define poly_uniform_frozen_pointwise_montgomery_addto HAETAE_NAMESPACE(poly_uniform_frozen_pointwise_montgomery_addto)
void poly_uniform_frozen_pointwise_montgomery_addto(poly16 *acc, const uint8_t seed[SEEDBYTES], uint16_t nonce, const poly16 *src_hat);
#define poly_uniform_frozen_double_pointwise_montgomery_addto HAETAE_NAMESPACE(poly_uniform_frozen_double_pointwise_montgomery_addto)
void poly_uniform_frozen_double_pointwise_montgomery_addto(poly16 *acc, const uint8_t seed[SEEDBYTES], uint16_t nonce, const poly16 *src_hat);
#define poly_uniform_add HAETAE_NAMESPACE(poly_uniform_add)
void poly_uniform_add(poly16 *a, const uint8_t seed[SEEDBYTES], uint16_t nonce);
#if D == 1
#define poly_uniform_col0 HAETAE_NAMESPACE(poly_uniform_col0)
void poly_uniform_col0(poly16 *a, const uint8_t *b, const uint8_t seed[SEEDBYTES], uint16_t nonce);
#endif

#define poly_add HAETAE_NAMESPACE(poly_add)
void poly_add(poly16 *c, const poly16 *a, const poly16 *b);
#define poly_narrow HAETAE_NAMESPACE(poly_narrow)
void poly_narrow(poly16 *r, const poly *a);
#define polyeta_unpack HAETAE_NAMESPACE(polyeta_unpack)
void polyeta_unpack(poly16 *r, const uint8_t *a);

#define poly_frommont HAETAE_NAMESPACE(poly_frommont)
void poly_frommont(poly16 *a);
#define poly_double_negate HAETAE_NAMESPACE(poly_double_negate)
void poly_double_negate(poly16 *a);
#define poly_pointwise_montgomery HAETAE_NAMESPACE(poly_pointwise_montgomery)
void poly_pointwise_montgomery(poly16 *c, const poly16 *a, const poly16 *b);

#define poly_uniform_eta HAETAE_NAMESPACE(poly_uniform_eta)
void poly_uniform_eta(poly *a, const uint8_t seed[CRHBYTES], uint16_t nonce);
#define poly_challenge_from_xof HAETAE_NAMESPACE(poly_challenge_from_xof)
void poly_challenge_from_xof(poly16 *c, xof256_state *state);

#define poly_pack_highbits HAETAE_NAMESPACE(poly_pack_highbits)
void poly_pack_highbits(uint8_t *buf, const poly16 *a);
#define polyq_pack HAETAE_NAMESPACE(polyq_pack)
void polyq_pack(uint8_t *r, const poly16 *a);
#if D == 0
#define polyq_unpack_pointwise_montgomery HAETAE_NAMESPACE(polyq_unpack_pointwise_montgomery)
void polyq_unpack_pointwise_montgomery(poly16 *dest, const uint8_t *a, const poly16 *src_hat);
#endif

#define polyeta_pack HAETAE_NAMESPACE(polyeta_pack)
void polyeta_pack(uint8_t *r, const poly *a);
#define poly2eta_pack HAETAE_NAMESPACE(poly2eta_pack)
void poly2eta_pack(uint8_t *r, const poly *a);

#define poly_ntt HAETAE_NAMESPACE(poly_ntt)
void poly_ntt(poly16 *a);
#define poly_invntt_tomont HAETAE_NAMESPACE(poly_invntt_tomont)
void poly_invntt_tomont(poly16 *a);

#define poly_decompose_stream_pack HAETAE_NAMESPACE(poly_decompose_stream_pack)
void poly_decompose_stream_pack(uint8_t pk[CRYPTO_PUBLICKEYBYTES], poly16 *v, size_t count);

#endif
// clang-format on
