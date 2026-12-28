#include <stdint.h>
#include "params.h"
#include "sign.h"
#include "packing.h"
#include "polyvec.h"
#include "poly.h"
#include "randombytes.h"
#include "symmetric.h"
#include "smallpoly.h"
#include "stack.h"

#include "smallntt.h"
#include "crypto_declassify.h"

/*************************************************
* Name:        crypto_sign_keypair
*
* Description: Generates public and private key.
*
* Arguments:   - uint8_t *pk: pointer to output public key (allocated
*                             array of CRYPTO_PUBLICKEYBYTES bytes)
*              - uint8_t *sk: pointer to output private key (allocated
*                             array of CRYPTO_SECRETKEYBYTES bytes)
*
* Returns 0 (success)
**************************************************/
int crypto_sign_keypair(uint8_t *pk, uint8_t *sk) {
  unsigned int i, j;
  uint8_t seedbuf[2*SEEDBYTES + CRHBYTES];
  const uint8_t *rho, *rhoprime, *key;

  poly tA, tB;

  union {
    uint8_t tr[TRBYTES];
    shake256incctx s256;
    poly tC;
  } data;

  shake256incctx *s256 = &data.s256;
  uint8_t *tr          = &data.tr[0];
  poly *tC             = &data.tC;

  /* Get randomness for rho, rhoprime and key */
  randombytes(seedbuf, SEEDBYTES);
  crypto_public_output(pk, CRYPTO_PUBLICKEYBYTES);
  crypto_secret_output(sk, CRYPTO_SECRETKEYBYTES);
  crypto_abs_classify(seedbuf, SEEDBYTES);
  seedbuf[SEEDBYTES + 0] = K;
  seedbuf[SEEDBYTES + 1] = L;
  shake256_inc_init(s256);
  shake256_inc_absorb(s256, seedbuf, SEEDBYTES + 2);
  shake256_inc_finalize(s256);
  shake256_inc_squeeze(seedbuf, 2*SEEDBYTES + CRHBYTES, s256);
  /* rho is public: it is part of the public key. */
  crypto_declassify(seedbuf, SEEDBYTES);
  /* key, and below each row of s1, s2 and t0, are the secret key. */
  crypto_classify(seedbuf + SEEDBYTES + CRHBYTES, SEEDBYTES);

  rho = seedbuf;
  rhoprime = rho + SEEDBYTES;
  key = rhoprime + CRHBYTES;

  pack_sk_rho(sk, rho);
  pack_sk_key(sk, key);
  pack_pk_rho(pk, rho);

  /* Matrix-vector multiplication */
  for (i = 0; i < K; i++)
  {
    /* Expand part of s1 */
    poly_uniform_eta(tC, rhoprime, 0);
    if (i == 0)
    {
      crypto_classify(tC, sizeof(poly));
      pack_sk_s1(sk, tC, 0);
      /* Packed; in further computation it is an intermediate secret again. */
      crypto_abs_classify(tC, sizeof(poly));
    }
    poly_ntt(tC);
    /* expand part of the matrix */
    poly_uniform(&tB, rho, (i << 8) + 0);
    /* partial matrix-vector multiplication */
    poly_pointwise_montgomery(&tA, &tB, tC);
    for(j = 1; j < L; j++)
    {
      /* Expand part of s1 */
      poly_uniform_eta(tC, rhoprime, j);
      if (i == 0)
      {
        crypto_classify(tC, sizeof(poly));
        pack_sk_s1(sk, tC, j);
        /* Packed; in further computation it is an intermediate secret again. */
        crypto_abs_classify(tC, sizeof(poly));
      }
      poly_ntt(tC);
      poly_uniform(&tB, rho, (i << 8) + j);
      poly_pointwise_acc_montgomery(&tA, &tB, tC);
    }

    poly_reduce(&tA);
    poly_invntt_tomont(&tA);

    /* Add error vector s2 */
    /* Sample short vector s2 */
    poly_uniform_eta(&tB, rhoprime, L + i);
    crypto_classify(&tB, sizeof(poly));
    pack_sk_s2(sk, &tB, i);
    /* Packed; in further computation it is an intermediate secret again. */
    crypto_abs_classify(&tB, sizeof(poly));
    poly_add(&tA, &tA, &tB);

    /* Compute t{0,1} */
    poly_caddq(&tA);
    poly_power2round(tC, &tB, &tA);
    crypto_classify(&tB, sizeof(poly));
    pack_sk_t0(sk, &tB, i);
    /* t1 is public: it is part of the public key. */
    crypto_declassify(tC, sizeof(poly));
    pack_pk_t1(pk, tC, i);

  }

  /* Compute H(rho, t1) and write secret key */
  shake256(tr, TRBYTES, pk, CRYPTO_PUBLICKEYBYTES);
  pack_sk_tr(sk, tr);

  return 0;
}


/*************************************************
* Name:        crypto_sign_signature
*
* Description: Computes signature.
*
* Arguments:   - uint8_t *sig:   pointer to output signature (of length CRYPTO_BYTES)
*              - size_t *siglen: pointer to output length of signature
*              - uint8_t *m:     pointer to message to be signed
*              - size_t mlen:    length of message
*              - uint8_t *ctx:   pointer to context string
*              - size_t ctxlen:  length of context string
*              - uint8_t *sk:    pointer to bit-packed secret key
*
* Returns 0 (success) or -1 (context string too long)
**************************************************/
int crypto_sign_signature_ctx(uint8_t *sig,
                          size_t *siglen,
                          const uint8_t *m,
                          size_t mlen,
                          const uint8_t *ctx,
                          size_t ctxlen,
                          const uint8_t *sk) {
  uint8_t buf[2 * CRHBYTES];
  uint8_t *mu, *rhoprime, *rnd;
  const uint8_t *rho, *tr, *key;
  uint16_t nonce = 0;
  uint8_t wcomp[K][768];
  uint8_t ccomp[68];
  /* One packed row of w1, then the challenge; POLYW1_PACKEDBYTES >= CTILDEBYTES. */
  uint8_t w1c[POLYW1_PACKEDBYTES];

  union {
    shake128incctx s128;
    shake256incctx s256;
    uint8_t hints[OMEGA + K];
  } state;

  union {
    poly full;
    struct {
      smallpoly stmp0;
      smallpoly stmp1;
    } small;
  } polybuffer;

  poly      *tmp0  = &polybuffer.full;
  smallpoly *stmp0 = &polybuffer.small.stmp0;
  smallpoly *scp   = &polybuffer.small.stmp1;

  rho = sk;
  tr = sk + SEEDBYTES*2;
  key = sk + SEEDBYTES;
  
  mu = buf;
  rnd = mu + CRHBYTES;
  rhoprime = mu + CRHBYTES;

  if (ctxlen > 255) {
    return -1;
  }

  crypto_public_output(sig, CRYPTO_BYTES);
  /* Secret parts of sk: key, s1 and s2. rho and tr are public.
   * Signing treats t0 as public even though it is stored in sk (FIPS 204, Section 6.1). */
  crypto_classify(key, SEEDBYTES);
  crypto_classify(sk + 2*SEEDBYTES + TRBYTES, (L + K)*POLYETA_PACKEDBYTES);

  /* Compute mu = CRH(tr, 0, ctxlen, ctx, msg) */
  mu[0] = 0;
  mu[1] = (uint8_t)ctxlen;
  shake256_inc_init(&state.s256);
  shake256_inc_absorb(&state.s256, tr, TRBYTES);
  shake256_inc_absorb(&state.s256, mu, 2);
  shake256_inc_absorb(&state.s256, ctx, ctxlen);
  shake256_inc_absorb(&state.s256, m, mlen);
  shake256_inc_finalize(&state.s256);
  shake256_inc_squeeze(mu, CRHBYTES, &state.s256);

  randombytes(rnd, RNDBYTES);
  crypto_abs_classify(rnd, RNDBYTES);

  shake256_inc_init(&state.s256);
  shake256_inc_absorb(&state.s256, key, SEEDBYTES);
  shake256_inc_absorb(&state.s256, rnd, RNDBYTES);
  shake256_inc_absorb(&state.s256, mu, CRHBYTES);
  shake256_inc_finalize(&state.s256);
  // rnd can be overwritten here
  shake256_inc_squeeze(rhoprime, CRHBYTES, &state.s256);

rej:  
    for (size_t k_idx = 0; k_idx < K; k_idx++) {
      for(size_t i=0;i<768;i++){
        wcomp[k_idx][i] = 0;
      }
    }

      for (size_t l_idx = 0; l_idx < L; l_idx++) {
        /* Sample intermediate vector y */
        poly_uniform_gamma1_stack(tmp0, rhoprime, L*nonce + l_idx, &state.s256);
        poly_ntt(tmp0);

        /* Matrix-vector multiplication */
        for (size_t k_idx = 0; k_idx < K; k_idx++) {
          // sampling of y and packing into wcomp inlined into the basemul
          poly_uniform_pointwise_montgomery_polywadd_block(wcomp[k_idx], tmp0, rho, (k_idx << 8) + l_idx, &state.s128);
        }
      }
      nonce++;
      shake256_inc_init(&state.s256);
      shake256_inc_absorb(&state.s256, mu, CRHBYTES);
      for (size_t k_idx = 0; k_idx < K; k_idx++) {
        polyw_unpack(tmp0, wcomp[k_idx]);
        poly_invntt_tomont(tmp0);
        poly_caddq(tmp0);

        polyw_pack(wcomp[k_idx], tmp0);
        poly_highbits(tmp0, tmp0);
        /* w1 is secret until z is accepted: it is packed one row at a time
         * into a local buffer and absorbed, never into sig. */
        polyw1_pack(w1c, tmp0);
        shake256_inc_absorb(&state.s256, w1c, POLYW1_PACKEDBYTES);
      }

  shake256_inc_finalize(&state.s256);
  /* Keep the commitment hash secret until the signature is accepted. */
  shake256_inc_squeeze(w1c, CTILDEBYTES, &state.s256);
  /* the hash state and ccomp are unused here */
  poly_challenge_extbuf(tmp0, w1c, &state.s256, ccomp);

  poly_challenge_compress(ccomp, tmp0);
  
  /* Compute z, reject if it reveals secret */
    for(size_t l_idx=0;l_idx < L; l_idx++){
    if(l_idx != 0){
      poly_challenge_decompress(tmp0, ccomp);
    }
      poly_small_ntt_copy(scp, tmp0);
      unpack_sk_s1(stmp0, sk, l_idx);
      small_ntt(stmp0->coeffs);
      poly_small_basemul_invntt(tmp0, scp, stmp0);

      poly_uniform_gamma1_add_stack(tmp0, tmp0, rhoprime, L*(nonce-1) + l_idx, &state.s256);

      poly_reduce(tmp0);

      if(poly_chknorm(tmp0, GAMMA1 - BETA))
        goto rej;

      /* Dilithium Appendix B considers z after the full vector passes.
       * Here we assume that revealing the passing prefix of z together
       * with the position of a later failure discloses no key information. */
      crypto_declassify(tmp0, sizeof(poly));
      polyz_pack(sig + CTILDEBYTES + l_idx*POLYZ_PACKEDBYTES, tmp0);
  }


  /* Check that subtracting cs2 does not change high bits of w and low bits
   * do not reveal secret information */
  for(unsigned int k_idx = 0; k_idx < K; ++k_idx) {
    poly_challenge_decompress(tmp0, ccomp);
    poly_small_ntt_copy(scp, tmp0);

    unpack_sk_s2(stmp0, sk, k_idx);
    small_ntt(stmp0->coeffs);
    poly_small_basemul_invntt(tmp0, scp, stmp0);

    polyw_sub(tmp0, wcomp[k_idx], tmp0);
    poly_reduce(tmp0);

    polyw_pack(wcomp[k_idx], tmp0);

    poly_lowbits(tmp0, tmp0);
    poly_reduce(tmp0);
    if(poly_chknorm(tmp0, GAMMA2 - BETA)){
      goto rej;
    }
  }

  /* Write signature */
  unsigned int hints_written = 0;
  uint8_t *h_sig = sig + CTILDEBYTES + L*POLYZ_PACKEDBYTES;
  const uint8_t *t0 = sk + SEEDBYTES + TRBYTES + SEEDBYTES + L*POLYETA_PACKEDBYTES + K*POLYETA_PACKEDBYTES;

  /* c*t0 and the hints are computed only for attempts that passed all checks above. Row 0 uses the schoolbook
   * product; its slot of wcomp is free afterwards and holds NTT(c) in 24-bit packed form for the NTT products
   * of the other rows. */
  for(unsigned int k_idx = 0; k_idx < K; ++k_idx) {
    if (k_idx == 0) {
      poly_schoolbook(tmp0, ccomp, t0);
    } else {
      if (k_idx == 1) {
        poly_challenge_decompress(tmp0, ccomp);
        poly_ntt(tmp0);
        polyw_pack(wcomp[0], tmp0);
      }
      polyt0_unpack(tmp0, t0 + k_idx*POLYT0_PACKEDBYTES);
      poly_ntt(tmp0);
      poly_pointwise_montgomery_polyw(tmp0, wcomp[0]);
      poly_invntt_tomont(tmp0);
      poly_reduce(tmp0);
    }

    /* Compute hints for w1 */
    if(poly_chknorm(tmp0, GAMMA2)) {
      goto rej;
    }

    /* Reuse the idle SHAKE state so a row that exceeds OMEGA stays local. */
    unsigned int first = hints_written;
    if (poly_make_hint_pack_stack(state.hints, k_idx, &hints_written, tmp0, wcomp[k_idx]) < 0) {
      goto rej;
    }
    /* This row passed the norm checks and the hint count so far fits.
     * We assume this prefix of h can be released even if a later row
     * fails a norm check or pushes the count above OMEGA. */
    crypto_declassify(state.hints + first, hints_written - first);
    crypto_declassify(state.hints + OMEGA + k_idx, 1);
    for (unsigned int j = first; j < hints_written; ++j) {
      h_sig[j] = state.hints[j];
    }
    h_sig[OMEGA + k_idx] = state.hints[OMEGA + k_idx];
  }
  pack_sig_h_zero(sig, &hints_written);
  /* The commitment hash is part of the accepted signature (FIPS 204, Algorithm 7, line 33). */
  crypto_declassify(w1c, CTILDEBYTES);
  for (size_t i = 0; i < CTILDEBYTES; i++) {
    sig[i] = w1c[i];
  }
  *siglen = CRYPTO_BYTES;
  return 0;
}

/*************************************************
* Name:        crypto_sign
*
* Description: Compute signed message.
*
* Arguments:   - uint8_t *sm: pointer to output signed message (allocated
*                             array with CRYPTO_BYTES + mlen bytes),
*                             can be equal to m
*              - size_t *smlen: pointer to output length of signed
*                               message
*              - const uint8_t *m: pointer to message to be signed
*              - size_t mlen: length of message
*              - const uint8_t *sk: pointer to bit-packed secret key
*
* Returns 0 (success)
**************************************************/
int crypto_sign_ctx(uint8_t *sm,
                size_t *smlen,
                const uint8_t *m,
                size_t mlen,
                const uint8_t *ctx,
                size_t ctxlen,
                const uint8_t *sk)
{
  int ret;
  size_t i;

  for(i = 0; i < mlen; ++i) {
    sm[CRYPTO_BYTES + mlen - 1 - i] = m[mlen - 1 - i];
  }
  ret = crypto_sign_signature_ctx(sm, smlen, sm + CRYPTO_BYTES, mlen, ctx, ctxlen, sk);
  *smlen += mlen;
  return ret;
}

/*************************************************
* Name:        crypto_sign_verify
*
* Description: Verifies signature.
*
* Arguments:   - uint8_t *m: pointer to input signature
*              - size_t siglen: length of signature
*              - const uint8_t *m: pointer to message
*              - size_t mlen: length of message
*              - const uint8_t *ctx: pointer to context string
*              - size_t ctxlen: length of context string
*              - const uint8_t *pk: pointer to bit-packed public key
*
* Returns 0 if signature could be verified correctly and -1 otherwise
**************************************************/
int crypto_sign_verify_ctx(const uint8_t *sig,
                       size_t siglen,
                       const uint8_t *m,
                       size_t mlen,
                       const uint8_t *ctx,
                       size_t ctxlen,
                       const uint8_t *pk)
{
  unsigned int i;
  
  poly p;

  union {
    uint8_t w1_packed[POLYW1_PACKEDBYTES];
    uint8_t wcomp[768];
  } w1_packed_comp;
  uint8_t *w1_packed = &w1_packed_comp.w1_packed[0];
  uint8_t *wcomp  = &w1_packed_comp.wcomp[0];

  union {
    uint8_t ccomp[68];
    uint8_t mu[CRHBYTES];
  } ccomp_mu;
  uint8_t *ccomp = &ccomp_mu.ccomp[0];
  uint8_t *mu  = &ccomp_mu.mu[0];

  shake256incctx s256;

  union {
    uint8_t hint_ones[OMEGA];
    shake128incctx s128;
    uint8_t c2[CTILDEBYTES];
  } shake_hint;

  uint8_t *hint_ones   = &shake_hint.hint_ones[0];
  shake128incctx *s128 = &shake_hint.s128;
  uint8_t *c2          = &shake_hint.c2[0];

  if (ctxlen > 255 || siglen != CRYPTO_BYTES) {
      return -1;
  }

  /* Compute mu = CRH(H(rho, t1), 0, ctxlen, ctx, msg) */
  shake256_inc_init(&s256);
  shake256_inc_absorb(&s256, pk, CRYPTO_PUBLICKEYBYTES);
  shake256_inc_finalize(&s256);
  shake256_inc_squeeze(mu, CRHBYTES, &s256);
  shake256_inc_init(&s256);
  shake256_inc_absorb(&s256, mu, TRBYTES);
  mu[0] = 0;
  mu[1] = (uint8_t)ctxlen;
  shake256_inc_absorb(&s256, mu, 2);
  shake256_inc_absorb(&s256, ctx, ctxlen);
  shake256_inc_absorb(&s256, m, mlen);
  shake256_inc_finalize(&s256);
  shake256_inc_squeeze(mu, CRHBYTES, &s256);

  /* The challenge is sampled while the hash state and wcomp are unused,
   * so that neither a second state nor a buffer goes on the stack */
  poly_challenge_extbuf(&p, sig, &s256, wcomp);

  shake256_inc_init(&s256);
  shake256_inc_absorb(&s256, mu, CRHBYTES);

  /* Matrix-vector multiplication; compute Az - c2^dt1 */
  poly_challenge_compress(ccomp, &p); // overwrites mu

  for (size_t k_idx = 0; k_idx < K; k_idx++) {
    for(size_t widx=0;widx<768;widx++){
        wcomp[widx] = 0;
    }

    polyz_unpack(&p, sig + CTILDEBYTES);
    if(k_idx == 0 && poly_chknorm(&p, GAMMA1 - BETA))
      return -1;
    poly_ntt(&p);
    
    poly_uniform_pointwise_montgomery_polywadd_stack(wcomp, &p, pk, (k_idx << 8) + 0, s128);

    for (size_t l_idx = 1; l_idx < L; l_idx++) {
      polyz_unpack(&p, sig + CTILDEBYTES + l_idx*POLYZ_PACKEDBYTES);
      if(k_idx == 0 && poly_chknorm(&p, GAMMA1 - BETA))
        return -1;
      poly_ntt(&p);
      poly_uniform_pointwise_montgomery_polywadd_stack(wcomp, &p, pk, (k_idx << 8) + l_idx, s128);
    }
    polyw_unpack(&p, wcomp);
    poly_reduce(&p);
    poly_invntt_tomont(&p);
    polyw_pack(wcomp, &p);
    
    poly_schoolbook_t1(&p, ccomp, pk + SEEDBYTES + k_idx*POLYT1_PACKEDBYTES);

    polyw_sub(&p, wcomp, &p);
    poly_reduce(&p);

    /* Reconstruct w1 */
    poly_caddq(&p);

    if (unpack_sig_h_indices(hint_ones, &i, k_idx, sig) != 0)
    {
      return -1;
    }
    poly_use_hint_stack(&p, &p, hint_ones, i);

    polyw1_pack(w1_packed, &p);

    shake256_inc_absorb(&s256, w1_packed, POLYW1_PACKEDBYTES);
  }
  /* Call random oracle and verify challenge */
  shake256_inc_finalize(&s256);
  shake256_inc_squeeze(c2, CTILDEBYTES, &s256);
  for (i = 0; i < CTILDEBYTES; ++i) {
    if (sig[i] != c2[i])
      return -1;
  }

  return 0;
}

/*************************************************
* Name:        crypto_sign_open
*
* Description: Verify signed message.
*
* Arguments:   - uint8_t *m: pointer to output message (allocated
*                            array with smlen bytes), can be equal to sm
*              - size_t *mlen: pointer to output length of message
*              - const uint8_t *sm: pointer to signed message
*              - size_t smlen: length of signed message
*              - const uint8_t *ctx: pointer to context tring
*              - size_t ctxlen: length of context string
*              - const uint8_t *pk: pointer to bit-packed public key
*
* Returns 0 if signed message could be verified correctly and -1 otherwise
**************************************************/
int crypto_sign_open_ctx(uint8_t *m,
                     size_t *mlen,
                     const uint8_t *sm,
                     size_t smlen,
                     const uint8_t *ctx,
                     size_t ctxlen,
                     const uint8_t *pk)
{
  size_t i;

  if(smlen < CRYPTO_BYTES)
    goto badsig;

  *mlen = smlen - CRYPTO_BYTES;
  if(crypto_sign_verify_ctx(sm, CRYPTO_BYTES, sm + CRYPTO_BYTES, *mlen, ctx, ctxlen, pk))
    goto badsig;
  else {
    /* All good, copy msg, return 0 */
    for (i = 0; i < *mlen; ++i) {
      m[i] = sm[CRYPTO_BYTES + i];
    }
    return 0;
  }

badsig:
  /* Signature verification failed */
  *mlen = 0;
  for (i = 0; i < smlen; ++i) {
    m[i] = 0;
  }

  return -1;
}
