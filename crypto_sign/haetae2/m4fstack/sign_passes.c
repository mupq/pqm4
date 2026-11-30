/*
 * Copyright 2026 YoungBeom Kim, Christine van Vredendaal, Gustavo Banegas, and Seog Chung Seo
 * Modifications Copyright 2026 MinGi Kim.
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
/* Full-streaming signing passes, split into a separate translation unit.
 *
 * Rationale: keeping these passes in their own TU (and NOT enabling LTO)
 * prevents the compiler from inlining them into the driver in sign.c.
 * Each pass therefore gets its own stack frame that is reclaimed on return,
 * so the signing peak stays at max(pass) instead of sum(pass), as a
 * structural (language/linker-level) property rather than a compiler inlining hint. */
#include "api.h"
#include "sign_passes.h"
#include "packing.h"
#include "encoding.h"
#include "params.h"
#include "decompose.h"
#include "poly.h"
#include "polyfix.h"
#include "poly_sparsemul.h"
#include "polyvec.h"
#include "randombytes.h"
#include "symmetric.h"
#include <stdint.h>
#include <string.h>

#if D == 1
#define s2_coeff poly2eta_coeff
#else
#define s2_coeff polyeta_coeff
#endif

#if (HAETAE_MODE == 5)
/*
 * Mode 5 uses a dense binary challenge c, so c*s is computed with the NTT:
 *   z <- z + k * (c*s),  acc <- acc + sum_j (z_old + 2*k*(c*s))_j^2
 * s is overwritten (NTT -> pointwise -> INTT); c_ntt must be in NTT domain.
 * The accumulation is branch-free because it depends on the secret key.
 */
static uint64_t polyfix_addmul_ntt_inplace_acc2(polyfix *z, poly16 *s,
                                                const poly16 *c_ntt, int32_t k,
                                                uint64_t acc) {
    poly_ntt(s);
    poly_pointwise_montgomery(s, c_ntt, s);
    poly_invntt_tomont(s);

    for (unsigned j = 0; j < N; ++j) {
        const int32_t y = z->coeffs[j];
        const int32_t t = (int32_t)((int64_t)k * (int64_t)s->coeffs[j]);
        const int32_t znew = y + t;
        const int32_t u = y + (int32_t)((uint32_t)t << 1);
        acc += (uint64_t)((int64_t)u * (int64_t)u);
        z->coeffs[j] = znew;
    }
    return acc;
}
#endif

static void poly_add_cs(poly16 *z, const poly16 *c, int32_t sgn,
                        const uint8_t *s, int32_t (*coeff)(const uint8_t *, unsigned int)) {
#if (HAETAE_MODE == 5)
    for (unsigned k = 0; k < N; k++) {
        const int32_t sv = sgn * coeff(s, k);
        for (unsigned ii = 0; ii < N; ii++) {
            if (c->coeffs[ii] == 0)
                continue;
            const unsigned j = k + ii;
            if (j < N) z->coeffs[j] += sv;
            else       z->coeffs[j - N] -= sv;
        }
    }
#else
    uint16_t idx[TAU];
    int8_t sgns[TAU];
    unsigned w = poly_c_to_sparse(idx, sgns, TAU, c);

    for (unsigned j = 0; j < N; j++) {
        const int32_t sv = sgn * coeff(s, j);
        for (unsigned t = 0; t < w; t++) {
            const unsigned dst = j + idx[t];
            const int32_t cs = sgns[t] * sv;
            if (dst < N) z->coeffs[dst] += cs;
            else         z->coeffs[dst - N] -= cs;
        }
    }
#endif
}

/* ---- fs_passA: row-streaming Ay computation + challenge ---- */
/*
 * The hyperball norm check of SampleHyperball is merged into the 2-row batch
 * loop: ||y||^2 is accumulated while y is regenerated for A*round(y), which
 * saves a separate pass over the L+K polynomials.  If the check fails, the
 * work for this candidate is discarded and the next nonce window is used,
 * exactly as in the reference rejection loop.
 */
void
fs_passA_compute_challenge(poly16 *c,
                           poly16 *shared,
                           uint8_t *b_out,
                           uint16_t *accepted_start_out,
                           uint16_t *next_counter_out,
                           fp96_76 *scaling_out,
                           const uint8_t seedbuf[CRHBYTES],
                           const uint8_t mu[CRHBYTES],
                           const uint8_t *pkbytes) {

    const uint8_t *rhoprime = pkbytes; /* seed = first SEEDBYTES of pk */
    const uint64_t norm_bound = (uint64_t)B0SQ * (uint64_t)LN * (uint64_t)LN;
    poly16 ytmp;
    poly16 *trow[2] = {c, shared};
    fp96_76 scaling;
    uint16_t nonce_start = *next_counter_out;
    uint16_t end_nonce;

    /*
     * Combined hyperball acceptance + Ay computation loop.
     * On a norm failure (rare: under 0.1% of the iterations in host runs of
     * 1000 signatures per parameter set), the Ay work is discarded and we
     * retry with a new nonce.
     */
    for (;;) {
        end_nonce = hyperball_pass1_scaling(&scaling, seedbuf, nonce_start);
        const uint16_t counter_start = nonce_start;

        uint64_t sqnorm = 0;
        uint8_t y0_parity[POLYC_PACKEDBYTES];
        memset(y0_parity, 0, sizeof(y0_parity));

        xof256_state xof;
        xof256_init(&xof);

        for (unsigned rr = 0; rr < K; rr += 2) {
        const unsigned nrows = (rr + 1 < K) ? 2 : 1;

        for (unsigned j = 0; j < L; j++) {
            const size_t len = (j < 2) ? (N + 1) : N;
            /* Hyperball norm of the fixed-point y1[j] (before rounding),
             * accumulated once (rr == 0) as in SampleHyperball. */
            hyperball_regen_single_rounded(ytmp.coeffs, seedbuf,
                                           counter_start + (uint16_t)j, len, &scaling,
                                           (rr == 0) ? &sqnorm : NULL);

            /* Extract y0 parity (only on first batch, first column). */
            if (rr == 0 && j == 0) {
                for (unsigned n = 0; n < N; n++)
                    y0_parity[n >> 3] |= (uint8_t)((ytmp.coeffs[n] & 1) << (n & 7));
            }

            poly_ntt(&ytmp);

            for (unsigned r = 0; r < nrows; r++) {
                if (j == 0) {
#if D == 1
                    poly_uniform_col0(trow[r], pkbytes + SEEDBYTES + (rr + r) * POLYQ_PACKEDBYTES,
                                      rhoprime, (K << 8) + M + rr + r);
                    poly_ntt(trow[r]);
                    poly_pointwise_montgomery(trow[r], trow[r], &ytmp);
#elif D == 0
                    polyq_unpack_pointwise_montgomery(trow[r],
                        pkbytes + SEEDBYTES + (rr + r) * POLYQ_PACKEDBYTES, &ytmp);
#else
#error "Not yet implemented."
#endif
                } else {
                    poly_uniform_frozen_double_pointwise_montgomery_addto(
                        trow[r], rhoprime, (uint16_t)(((rr + r) << 8) + (j - 1)), &ytmp);
                }
            }
        }

        /* ---- Rows r0, r1: y2 regen + Ay fixup + high bits ---- */
        for (unsigned r = 0; r < nrows; r++) {
            const unsigned row = rr + r;
            poly_invntt_tomont(trow[r]);
            /* Hyperball norm of the fixed-point y2[row] (before rounding). */
            hyperball_regen_single_rounded(ytmp.coeffs, seedbuf,
                                           counter_start + (uint16_t)(L + row), N, &scaling,
                                           &sqnorm);
            for (unsigned n = 0; n < N; n++) {
                const int32_t xq = trow[r]->coeffs[n] + 2 * ytmp.coeffs[n];
                const int32_t bit = (row == 0) ? ((y0_parity[n >> 3] >> (n & 7)) & 1) : 0;
                int32_t w = freeze2q(xq + (Q & -((xq ^ bit) & 1)));
                decompose_hint(&w, w);
                trow[r]->coeffs[n] = (int16_t)w;
            }
            {
                uint8_t row_buf[POLY_HIGHBITS_PACKEDBYTES];
                poly_pack_highbits(row_buf, trow[r]);
                xof256_absorb(&xof, row_buf, POLY_HIGHBITS_PACKEDBYTES);
            }
        }
    } /* end 2-row batch loop */

    /* Hyperball acceptance (SampleHyperball): ||y||^2 <= B0^2 in the
     * fixed-point scale LN, checked after all rows have been processed. */
    if (sqnorm <= norm_bound) {
        /* Norm passed — finalize challenge hash and exit retry loop. */
        xof256_absorb(&xof, y0_parity, POLYC_PACKEDBYTES);
        xof256_absorb(&xof, mu, SEEDBYTES);
        xof256_finalize(&xof);
        poly_challenge_from_xof(c, &xof);

        /* Derive b from the end nonce. */
        {
            uint8_t tmp[CRHBYTES + 2];
            for (unsigned i = 0; i < CRHBYTES; i++)
                tmp[i] = seedbuf[i];
            tmp[CRHBYTES + 0] = (uint8_t)(end_nonce >> 0);
            tmp[CRHBYTES + 1] = (uint8_t)(end_nonce >> 8);
            shake256(b_out, 1, tmp, CRHBYTES + 2);
        }

        *accepted_start_out = nonce_start;
        *next_counter_out   = end_nonce;
        *scaling_out        = scaling;
        return;
    }

    /* Norm failed — advance nonce and retry. */
    nonce_start = end_nonce;

    } /* end hyperball acceptance retry loop */
}

/* ---- fs_passB: fully streaming rejection check ---- */
int
fs_passB_check_streaming(const poly16 *c,
                         poly16 *shared,
                         uint8_t b,
                         const uint8_t seedbuf[CRHBYTES],
                         uint16_t counter_start,
                         const fp96_76 *scaling,
                         const uint8_t *sk_s1_packed,
                         const uint8_t *sk_s2_packed) {

    const uint64_t bound0 = (uint64_t)B0SQ * (uint64_t)LN * (uint64_t)LN;
    const uint64_t bound1 = (uint64_t)B1SQ * (uint64_t)LN * (uint64_t)LN;
    uint64_t acc1 = 0;
    uint64_t acc2 = 0;
#if (HAETAE_MODE != 5)
    (void)shared; /* scratch only needed for the mode-5 NTT challenge */
#endif
    const int32_t sgn = 1 - 2 * (int32_t)(b & 1); /* (-1)^b, branch-free */

#if (HAETAE_MODE == 2) || (HAETAE_MODE == 3)
    uint16_t idx[TAU];
    int8_t   sgns[TAU];
    unsigned w = poly_c_to_sparse(idx, sgns, TAU, c);
#endif

    /* Process each poly one at a time and discard immediately. */
    polyfix ytmp;
#if (HAETAE_MODE == 5)
    poly16 stmp;
#else
    poly8 stmp;
#endif

    /* z1[0] = y1[0] + sgn*LN*c (no secret key involved) */
    hyperball_regen_single(&ytmp, seedbuf, counter_start + 0,
                           N + 1, scaling);
    for (unsigned j = 0; j < N; j++) {
        const int32_t y = ytmp.coeffs[j];
        const int32_t t = (int32_t)((int64_t)sgn * (int64_t)LN * (int64_t)c->coeffs[j]);
        const int32_t z = y + t;
        const int32_t u_val = y + (int32_t)((uint32_t)t << 1);

        acc1 += (uint64_t)((int64_t)z * (int64_t)z);
        acc2 += (uint64_t)((int64_t)u_val * (int64_t)u_val);
    }



#if (HAETAE_MODE == 5)
    /* Precompute NTT of challenge into shared buffer. */
    poly16 *c_ntt = shared;
    for (unsigned j = 0; j < N; j++) c_ntt->coeffs[j] = c->coeffs[j];
    poly_ntt(c_ntt);
#endif

    /* z[i] for i = 1..L+K-1: z1[1..L-1], then z2[0..K-1] */
    for (unsigned i = 1; i < L + K; i++) {
        const size_t len = (i < 2) ? (N + 1) : N;
        hyperball_regen_single(&ytmp, seedbuf,
                               counter_start + (uint16_t)i, len, scaling);
        for (unsigned j = 0; j < N; j++) {
            stmp.coeffs[j] = (i < L)
                ? polyeta_coeff(sk_s1_packed + (i - 1) * POLYETA_PACKEDBYTES, j)
                : s2_coeff(sk_s2_packed + (i - L) * POLY2ETA_PACKEDBYTES, j);
        }

#if (HAETAE_MODE == 5)
        acc2 = polyfix_addmul_ntt_inplace_acc2(
            &ytmp, &stmp, c_ntt,
            (int32_t)((int64_t)sgn * (int64_t)LN),
            acc2);
#else
        acc2 = polyfix_addmul_sparse_inplace_acc2(
            &ytmp, &stmp, idx, sgns, w,
            (int32_t)((int64_t)sgn * (int64_t)LN),
            acc2);
#endif
        /* accumulate ||z[i]||^2 */
        for (unsigned j = 0; j < N; j++) {
            acc1 += (uint64_t)((int64_t)ytmp.coeffs[j] * (int64_t)ytmp.coeffs[j]);
        }
    }

    /* Rejection tests. */
    {
        uint64_t reject1 = (bound1 - acc1) >> 63;
        reject1 &= 1;

        uint64_t reject2 = (acc2 - bound0) >> 63;
        reject2 &= 1;
        reject2 &= (b & 0x2) >> 1;

        return (int)(reject1 | reject2);
    }
}

/*
 * fs_passC1: reverse-order row-streaming Ay rebuild + hint computation +
 * streaming rANS encode.
 *
 * polyveck hint_store is ELIMINATED.  Instead we keep a single poly Ay_row
 * accumulator and feed each hint coefficient directly into the rANS encoder
 * in reverse order (i=K-1..0, j=N-1..0).
 *
 *   Phase 1: Rebuild Ay_row via column-streaming (A1 sampled on the fly)
 *   Phase 2: invNTT + 2*round(y2[i])
 *   Phase 3: round(z2[i]) = round(y2[i]) + (-1)^b * c*s2[i] in place, derive
 *            hint[i] coefficient by coefficient and feed the rANS encoder in
 *            reverse-j order
 *
 * y0_parity: needed only for row 0's CRT fix.  In reverse order row 0 is
 * the last iteration.  y0_parity is computed during row 0's Phase 1 (j==0)
 * and consumed in the same row's Phase 3.
 */
static int
fs_passC1_compute_and_encode_hint(uint8_t *h_encoded, uint16_t *h_enc_size_out,
                                  poly16 *shared,
                                  const poly16 *c, uint8_t b,
                                  const uint8_t seedbuf[CRHBYTES],
                                  uint16_t counter_start,
                                  const fp96_76 *scaling,
                                  const uint8_t *pkbytes,
                                  const uint8_t *sk_s2_packed)
{
    const int32_t sgn = 1 - 2 * (int32_t)(b & 1); /* (-1)^b, branch-free */

    const uint8_t *rhoprime = pkbytes; /* seed = first SEEDBYTES of pk */

    poly16 wp;

    /* Ay_row: single-row accumulator, reuses driver-allocated shared buffer. */
    poly16 *Ay_row = shared;

    /* Streaming rANS encoder — uses h_encoded as working buffer directly. */
    encode_h_stream_ctx enc_ctx;
    encode_h_stream_init(&enc_ctx, h_encoded, BASE_ENC_H + 256);

    /* y0 parity for CRT fix on row 0 — computed during row 0's j==0 regen. */
    uint8_t y0_parity[POLYC_PACKEDBYTES];

    /* === Reverse-order row-streaming: i = K-1 .. 0 === */
    for (int i = (int)K - 1; i >= 0; i--)
    {

        /* --- Phase 1: Ay rebuild in Ay_row via column-streaming --- */
        for (unsigned j = 0; j < L; j++)
        {
            const size_t len = (j < 2) ? (N + 1) : N;
            hyperball_regen_single_rounded(wp.coeffs, seedbuf,
                                           counter_start + (uint16_t)j, len, scaling, NULL);

            /* Extract y0 parity (only on row 0, column 0). */
            if (i == 0 && j == 0)
            {
                memset(y0_parity, 0, sizeof(y0_parity));
                for (unsigned n = 0; n < N; n++)
                    y0_parity[n >> 3] |= (uint8_t)((wp.coeffs[n] & 1) << (n & 7));
            }

            poly_ntt(&wp);

            if (j == 0)
            {
#if D == 1
                poly_uniform_col0(Ay_row, pkbytes + SEEDBYTES + (unsigned)i * POLYQ_PACKEDBYTES,
                                  rhoprime, (K << 8) + M + (unsigned)i);
                poly_ntt(Ay_row);
                poly_pointwise_montgomery(Ay_row, Ay_row, &wp);
#elif D == 0
                polyq_unpack_pointwise_montgomery(Ay_row,
                                                  pkbytes + SEEDBYTES + (unsigned)i * POLYQ_PACKEDBYTES, &wp);
#else
#error "Not yet implemented."
#endif
            }
            else
            {
                /* Subsequent columns: fused sample + multiply, no scratch. */
                const uint16_t nonce = (uint16_t)(((unsigned)i << 8) + (j - 1));
                poly_uniform_frozen_double_pointwise_montgomery_addto(
                    Ay_row, rhoprime, nonce, &wp);
            }
        }

        /* --- Phase 2: invNTT + 2*round(y2[i]) --- */
        poly_invntt_tomont(Ay_row);
        hyperball_regen_single_rounded(wp.coeffs, seedbuf,
                                       counter_start + (uint16_t)(L + (unsigned)i), N, scaling, NULL);
        for (unsigned n = 0; n < N; n++)
            Ay_row->coeffs[n] = barrett_reduce(Ay_row->coeffs[n] + 2 * wp.coeffs[n]);

        /* --- Phase 3: round(z2[i]) in wp, derive hint[i], feed rANS encoder --- */
        poly_add_cs(&wp, c, sgn, sk_s2_packed + (unsigned)i * POLY2ETA_PACKEDBYTES,
                    s2_coeff);

        /* hint[i][j] = HighBits(Ay) - HighBits(Ay - 2*round(z2))
         * + inline caddDQ2ALPHA per coefficient
         * Feed rANS encoder in reverse-j order. */
        for (int j = (int)N - 1; j >= 0; j--)
        {
            const int32_t xq = Ay_row->coeffs[j];
            const int32_t bit = (i == 0) ? ((y0_parity[j >> 3] >> (j & 7)) & 1) : 0;
            const int32_t ay = freeze2q(xq + (Q & -((xq ^ bit) & 1)));
            int32_t hb_ay, hb_z;
            decompose_hint(&hb_ay, ay);
            decompose_hint(&hb_z, freeze2q(ay - 2 * wp.coeffs[j]));
            int32_t h_val = hb_ay - hb_z;
            /* Inline caddDQ2ALPHA: h_val += (h_val >> 31) & ((DQ - 2) / ALPHA_HINT) */
            h_val += (h_val >> 31) & ((DQ - 2) / ALPHA_HINT);
            encode_h_stream_put(&enc_ctx, h_val);
        }
    }

    /* --- Finish streaming encode --- */
    {
        uint16_t sz = encode_h_stream_finish(&enc_ctx);
        if (sz == 0 || sz < BASE_ENC_H || (uint16_t)(sz - BASE_ENC_H) > 255)
        {
            return 1;
        }
        *h_enc_size_out = sz;
    }

    return 0;
}

/* ---- fs_passC phase 2: compute z1 and pack (without hint) ---- */
/*
 * Ultra-low-stack variant: process z1 one poly at a time, in reverse order.
 * Lowbits are packed directly to sig; highbits are fed one coefficient at a
 * time to the streaming rANS encoder (no HB(z1) array), whose output is
 * copied into sig at the end.
 */
static int
fs_passC2_z1_and_pack_nohint(uint8_t *sig,
                             poly16 *shared,
                             const poly16 *c,
                             uint8_t b,
                             const uint8_t seedbuf[CRHBYTES],
                             uint16_t counter_start,
                             const fp96_76 *scaling,
                             const uint8_t *sk_s1_packed,
                             uint16_t *hbz1_size_out)
{
    const int32_t sgn = 1 - 2 * (int32_t)(b & 1); /* (-1)^b, branch-free */

    /* Reverse-order streaming: hb_z1 array eliminated.
     * LB is packed at known offset (p + N*i), HB is fed to rANS in reverse. */
    encode_hb_z1_stream_ctx hb_ctx;
    encode_hb_z1_stream_init(&hb_ctx);

    /* Init signature buffer. */
    memset(sig, 0, CRYPTO_BYTES);
    uint8_t *p = sig;

    /* Encode challenge c. */
    for (size_t ii = 0; ii < N; ii++)
    {
        p[ii / 8] |= (uint8_t)(c->coeffs[ii] << (ii % 8));
    }
    p += N / 8;

    /* Process z1 in reverse order for streaming HB encode.
     * LB is packed at position p + N*i (order-independent). */
    {
        poly16 *z1 = shared;

        for (int i = (int)L - 1; i >= 0; i--)
        {
            const size_t len = ((unsigned)i < 2) ? (N + 1) : N;
            hyperball_regen_single_rounded(z1->coeffs, seedbuf,
                                           counter_start + (uint16_t)i, len, scaling, NULL);

            if (i == 0)
            {
                for (unsigned j = 0; j < N; j++)
                    z1->coeffs[j] += sgn * c->coeffs[j];
            }
            else
            {
                poly_add_cs(z1, c, sgn, sk_s1_packed + (i - 1) * POLYETA_PACKEDBYTES, polyeta_coeff);
            }

            /* Decompose: LB packed to sig at correct offset, HB to streaming encoder. */
            for (int j = (int)N - 1; j >= 0; j--)
            {
                int32_t hb, lb;
                decompose_z1(&hb, &lb, z1->coeffs[j]);
                p[N * i + j] = (uint8_t)lb;
                encode_hb_z1_stream_put(&hb_ctx, (int8_t)hb);
            }
        }
    }
    p += L * N;

    if ((size_t)(p - sig) + 2 > CRYPTO_BYTES)
        return 1;
    p += 2;

    /* Finish streaming HB encode. */
    {
        uint16_t size_enc_hb_z1 = encode_hb_z1_stream_finish(&hb_ctx, p,
                                                              CRYPTO_BYTES - (size_t)(p - sig));
        if (size_enc_hb_z1 == 0) return 1;
        if (size_enc_hb_z1 < BASE_ENC_HB_Z1) return 1;
        if ((uint16_t)(size_enc_hb_z1 - BASE_ENC_HB_Z1) > 255) return 1;
        *hbz1_size_out = size_enc_hb_z1;
    }

    return 0;
}

/* ---- fs_passC: orchestrate phase 1 (Ay+hint) then phase 2 (z1+pack) ---- */
int
fs_passC_hint_and_pack(uint8_t *sig, size_t *siglen,
                       poly16 *shared,
                       const poly16 *c,
                       uint8_t b,
                       const uint8_t seedbuf[CRHBYTES],
                       uint16_t counter_start,
                       const fp96_76 *scaling,
                       const uint8_t *pkbytes,
                       const uint8_t *sk_s1_packed,
                       const uint8_t *sk_s2_packed) {
    /*
     * Stack layout: C1 and C2 run one after the other and their locals are
     * never live at the same time, so the compiler can reuse the space (as
     * separate frames, or as shared stack slots when it inlines both, which
     * GCC does at -O3):
     *   - fs_passC1_compute_and_encode_hint: wp for the row-streaming hint
     *     computation (Ay_row is the shared buffer) and the reverse-order
     *     streaming rANS encoding of h into h_encoded.
     *   - fs_passC2_z1_and_pack_nohint: z1 one polynomial at a time in the
     *     shared buffer and the streaming rANS encoder for HB(z1).
     * Only h_encoded and the two sizes stay live across both phases.
     */
    uint8_t h_encoded[BASE_ENC_H + 256];
    uint16_t h_enc_size;
    uint16_t hbz1_size;

    /* Phase C1: recompute Ay + hint, encode hint (merged into one call). */
    if (fs_passC1_compute_and_encode_hint(h_encoded, &h_enc_size, shared, c, b,
                                           seedbuf, counter_start,
                                           scaling,
                                           pkbytes, sk_s2_packed)) {
        return 1;
    }

    /* Phase C2: compute z1, round, pack c + LB(z1) + HB(z1). */
    if (fs_passC2_z1_and_pack_nohint(sig, shared, c, b, seedbuf, counter_start,
                                      scaling,
                                      sk_s1_packed, &hbz1_size)) {
        return 1;
    }

    /* Append pre-encoded hint and write offset bytes. */
    if (pack_sig_finish_hint(sig, hbz1_size, h_encoded, h_enc_size)) {
        return 1;
    }

    *siglen = CRYPTO_BYTES;
    return 0;
}


