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
#include "api.h"
#include "packing.h"
#include "params.h"
#include "poly.h"
#include "polyfix.h"
#include "polyvec.h"
#include "decompose.h"
#include "encoding.h"
#include "randombytes.h"
#include "symmetric.h"
#include <string.h>

/* ---- per-polynomial helpers for the row-streamed verification ---- */
static inline uint8_t get_bit(const uint8_t *a, size_t i) {
    return (uint8_t)((a[i >> 3] >> (i & 7)) & 1u);
}

static inline void set_bit(uint8_t *a, size_t i, uint8_t b) {
    a[i >> 3] |= (uint8_t)((b & 1u) << (i & 7));
}

static void poly_row_tail(poly16 *t, uint64_t *z2_sqnorm2, const uint16_t *h_row,
                          const uint8_t *wbits) {
    uint64_t acc = *z2_sqnorm2;
    for (size_t j = 0; j < N; j++) {
        const int32_t x = t->coeffs[j];
        const int32_t bit = wbits ? (int32_t)get_bit(wbits, j) : 0;
        const int32_t w = freeze2q(x + (Q & -((x ^ bit) & 1)));
        int32_t hb;
        decompose_hint(&hb, w);
        hb += (int32_t)h_row[j];
        hb -= ~((hb - (DQ - 2) / ALPHA_HINT) >> 31) & ((DQ - 2) / ALPHA_HINT);
        t->coeffs[j] = (int16_t)hb;
        const int32_t z2 = reduce32_2q((int32_t)(ALPHA_HINT * (int64_t)hb) - w + bit) >> 1;
        acc += (uint64_t)((int64_t)z2 * (int64_t)z2);
    }
    *z2_sqnorm2 = acc;
}

/*************************************************
 * Name:        verify_internal
 *
 * Description: Verification core shared by the context-string API and the
 *              KAT-style internal API (pre = pre1 || pre2, see sign.c).
 *              mu = SHAKE256(pk || pre || m) (32 bytes).
 *
 * Returns 0 if signature could be verified correctly and -1 otherwise
 **************************************************/
static int verify_internal(const uint8_t *sig, size_t siglen, const uint8_t *m,
                           size_t mlen, const uint8_t *pre1, size_t pre1len,
                           const uint8_t *pre2, size_t pre2len,
                           const uint8_t *pk) {

    if (siglen != CRYPTO_BYTES) {
        return -1;
    }

    /*
     * Low-SRAM verification (row-streamed, after Bos et al.):
     *   - decode HB(z1) to int8_t
     *   - compose/NTT z1 column-by-column
     *   - keep w' as packed bits
     *   - stream A1 multiplication
     */
    uint8_t wprime_bits[POLYC_PACKEDBYTES] = {0};
    uint8_t rhoprime[SEEDBYTES] = {0};
    xof256_state challenge_xof;  /* incremental transcript hash */

    /* Row-streamed with 2-row batching: decode hb_z1 once per pair of rows. */
    union {
        int8_t  hb_col[N];   /* used in ell loop */
        uint16_t h_row[N];   /* used after ell loop */
    } u;
    poly16 trow[2];          /* accumulators for rows r and r+1 */
    poly16 z;                /* reused: z1 column / cprime */

    rans_stream_ctx hb_ctx;  /* streaming rANS for hb_z1 */
    rans_stream_ctx h_ctx;   /* streaming rANS for h */

    uint64_t sqnorm2 = 0;
    xof256_state state;

    /* ---- parse signature (robust) ---- */
    const uint8_t *sp = sig;
    const uint8_t *c_bytes = sp;
    sp += POLYC_PACKEDBYTES;

    const uint8_t *lowbits_ptr = sp;
    sp += (size_t)L * (size_t)N;

    uint16_t size_enc_hb_z1 = (uint16_t)sp[0] + (uint16_t)BASE_ENC_HB_Z1;
    uint16_t size_enc_h = (uint16_t)sp[1] + (uint16_t)BASE_ENC_H;
    sp += 2;

    const size_t used = (size_t)POLYC_PACKEDBYTES + (size_t)L * (size_t)N + 2u +
                        (size_t)size_enc_hb_z1 + (size_t)size_enc_h;
    if (used > CRYPTO_BYTES) {
        return -1;
    }

    const uint8_t *hb_ptr = sp;
    const uint8_t *h_ptr = sp + size_enc_hb_z1;
    const uint8_t *pad_ptr = h_ptr + size_enc_h;

    /* Zero padding check. */
    for (size_t i = 0; i < (CRYPTO_BYTES - used); i++) {
        if (pad_ptr[i] != 0) {
            return -1;
        }
    }

    /* === Unified row-streamed verification for D==0 and D==1 === */

    /* Extract seed from pk. */
    memcpy(rhoprime, pk, SEEDBYTES);

    /*
     * Pre-pass: compute w' bits (only depends on ell==0) and ||z1||^2.
     * Decode hb_z1 column-by-column via streaming rANS.
     */
    if (decode_hb_z1_stream_init(&hb_ctx, hb_ptr, size_enc_hb_z1)) {
        return -1;
    }
    for (size_t ell = 0; ell < L; ell++) {
        if (decode_hb_z1_stream_col_i8(u.hb_col, &hb_ctx)) {
            return -1;
        }
        for (size_t j = 0; j < N; j++) {
            const int32_t hb = (int32_t)u.hb_col[j];
            const int32_t lo = (int32_t)(int8_t)lowbits_ptr[ell * N + j];
            const int32_t zc = hb * 256 + lo;
            sqnorm2 += (uint64_t)((int64_t)zc * (int64_t)zc);

            if (ell == 0) {
                const uint8_t cbit = get_bit(c_bytes, j);
                const uint8_t wbit = (uint8_t)((zc - (int32_t)cbit) & 1);
                set_bit(wprime_bits, j, wbit);
            }
        }
    }
    if (decode_hb_z1_stream_finish(&hb_ctx)) {
        return -1;
    }

    /*
     * Row-wise streamed multiplication: recompute each output row trow of
     * t = A1 * round(z1) without keeping polyveck temporaries.
     * hb_z1 is re-decoded from the compressed stream once per pair of rows.
     */
    if (decode_h_stream_init(&h_ctx, h_ptr, size_enc_h)) {
        return -1;
    }

    uint64_t z2_sqnorm2 = 0;
    xof256_init(&challenge_xof);  /* begin incremental transcript hash */

    /* 2-row batched loop: decode hb_z1 once per pair of rows,
     * accumulate into trow[0] (row rr) and trow[1] (row rr+1) simultaneously. */
    for (size_t rr = 0; rr < K; rr += 2) {
        const size_t nrows = (rr + 1 < K) ? 2 : 1;

        /* Re-init hb_z1 streaming ONCE for both rows. */
        if (decode_hb_z1_stream_init(&hb_ctx, hb_ptr, size_enc_hb_z1)) {
            return -1;
        }

#if D == 1
        /* Build col0 for the rows. */
        for (size_t r = 0; r < nrows; r++) {
            poly_uniform_col0(&trow[r], pk + SEEDBYTES + (rr + r) * (size_t)POLYQ_PACKEDBYTES,
                              rhoprime, (uint16_t)((K << 8) + M + rr + r));
            poly_ntt(&trow[r]);
        }
#endif

        for (size_t ell = 0; ell < L; ell++) {
            if (decode_hb_z1_stream_col_i8(u.hb_col, &hb_ctx)) {
                return -1;
            }
            for (size_t j = 0; j < N; j++) {
                const int32_t hb = (int32_t)u.hb_col[j];
                const int32_t lo = (int32_t)(int8_t)lowbits_ptr[ell * N + j];
                z.coeffs[j] = (int16_t)((int32_t)((uint32_t)hb << 8) + lo);
            }
            poly_ntt(&z);

            for (size_t r = 0; r < nrows; r++) {
                if (ell == 0) {
#if D == 0
                    polyq_unpack_pointwise_montgomery(&trow[r],
                        pk + SEEDBYTES + (rr + r) * (size_t)POLYQ_PACKEDBYTES, &z);
#elif D == 1
                    poly_pointwise_montgomery(&trow[r], &trow[r], &z);
#else
#error "Not yet implemented."
#endif
                } else {
                    const uint16_t nonce = (uint16_t)(((rr + r) << 8) + (uint16_t)(ell - 1));
                    poly_uniform_frozen_double_pointwise_montgomery_addto(&trow[r], rhoprime, nonce, &z);
                }
            }
        }

        for (size_t r = 0; r < nrows; r++) {
            poly_invntt_tomont(&trow[r]);
            if (decode_h_stream_row_u16(u.h_row, &h_ctx)) {
                return -1;
            }
            poly_row_tail(&trow[r], &z2_sqnorm2, u.h_row, (rr + r == 0) ? wprime_bits : NULL);
            {
                uint8_t row_buf[POLY_HIGHBITS_PACKEDBYTES];
                poly_pack_highbits(row_buf, &trow[r]);
                xof256_absorb(&challenge_xof, row_buf, POLY_HIGHBITS_PACKEDBYTES);
            }
            if (sqnorm2 + z2_sqnorm2 > B2SQ) {
                return -1;
            }
        }
    }

    if (decode_h_stream_finish(&h_ctx)) {
        return -1;
    }

    /* Finalize incremental transcript hash: absorb w' bits and mu.
     * Recompute c' -- reuse rhoprime for mu (no longer needed as seed). */
    xof256_init(&state);
    xof256_absorb(&state, pk, CRYPTO_PUBLICKEYBYTES);
    if (pre1len > 0) {
        xof256_absorb(&state, pre1, pre1len);
    }
    if (pre2len > 0) {
        xof256_absorb(&state, pre2, pre2len);
    }
    if (mlen > 0) {
        xof256_absorb(&state, m, mlen);
    }
    xof256_finalize(&state);
    xof256_squeeze(rhoprime, SEEDBYTES, &state);

    xof256_absorb(&challenge_xof, wprime_bits, POLYC_PACKEDBYTES);
    xof256_absorb(&challenge_xof, rhoprime, SEEDBYTES);
    xof256_finalize(&challenge_xof);
    poly_challenge_from_xof(&z, &challenge_xof);

    for (size_t j = 0; j < N; j++) {
        if (get_bit(c_bytes, j) != (uint8_t)z.coeffs[j]) {
            return -1;
        }
    }

    return 0;

}

/*************************************************
 * Name:        crypto_sign_verify_internal
 *
 * Description: Verifies a signature for an explicit prefix string
 *              (HAETAE 1.2.0 VerifyInternal); used for KATs.
 *
 * Returns 0 if signature could be verified correctly and -1 otherwise
 **************************************************/
int crypto_sign_verify_internal(const uint8_t *sig, size_t siglen,
                                const uint8_t *m, size_t mlen,
                                const uint8_t *pre, size_t prelen,
                                const uint8_t *pk) {
    return verify_internal(sig, siglen, m, mlen, pre, prelen, NULL, 0, pk);
}

/*************************************************
 * Name:        crypto_sign_verify_ctx
 *
 * Description: Verifies a signature with context string ctx
 *              (HAETAE 1.2.0 Verify): pre = (ctxlen || ctx).
 *
 * Returns 0 if signature could be verified correctly and -1 otherwise
 **************************************************/
int crypto_sign_verify_ctx(const uint8_t *sig, size_t siglen, const uint8_t *m,
                           size_t mlen, const uint8_t *ctx, size_t ctxlen,
                           const uint8_t *pk) {
    uint8_t ctxlen_byte;

    if (ctxlen > 255 || (ctx == NULL && ctxlen > 0)) {
        return -1;
    }
    ctxlen_byte = (uint8_t)ctxlen;
    return verify_internal(sig, siglen, m, mlen, &ctxlen_byte, 1, ctx, ctxlen,
                           pk);
}

/*************************************************
 * Name:        crypto_sign_open_ctx
 *
 * Description: Verify signed message.
 *
 * Returns 0 if signed message could be verified correctly and -1 otherwise
 **************************************************/
int crypto_sign_open_ctx(uint8_t *m, size_t *mlen, const uint8_t *sm,
                         size_t smlen, const uint8_t *ctx, size_t ctxlen,
                         const uint8_t *pk) {
    size_t i;

    if (smlen < CRYPTO_BYTES)
        goto badsig;

    *mlen = smlen - CRYPTO_BYTES;
    if (crypto_sign_verify_ctx(sm, CRYPTO_BYTES, sm + CRYPTO_BYTES, *mlen, ctx,
                               ctxlen, pk))
        goto badsig;
    else {
        /* All good, copy msg, return 0 */
        for (i = 0; i < *mlen; ++i)
            m[i] = sm[CRYPTO_BYTES + i];
        return 0;
    }

badsig:
    /* Signature verification failed */
    *mlen = (size_t)-1;
    for (i = 0; i < smlen; ++i)
        m[i] = 0;

    return -1;
}
