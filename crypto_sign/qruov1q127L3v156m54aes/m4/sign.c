#include <string.h>
#include <stddef.h>
#include "qruov.h"
#include "api.h"

/* Preserve the base return convention: 0 is success, nonzero is failure.
 * R3 signing failure leaves *smlen zero. Verification output is unchanged. */

int crypto_sign_keypair(unsigned char *pk, unsigned char *sk)
{

    int r = keygen(pk, sk);
    if (r != 0)
    {
        return r;
    }

    return 0;
}

int crypto_sign(unsigned char *sm, size_t *smlen,
                const unsigned char *m, size_t mlen,
                const unsigned char *sk)
{
#ifdef QRUOV_R3_PORT
    *smlen = 0;
#endif
    size_t siglen;

    /* Keep the base message backup: it already prevents input overwrite.
     * A temporary signature buffer is not required for Round3 equivalence. */
    unsigned char m_copy[mlen];
    (void)memcpy(m_copy, m, mlen);

    int r = sign(sm, &siglen, m_copy, mlen, sk);
    if (r != 0)
    {
        return r;
    }

    (void)memcpy(sm + siglen, m_copy, mlen);
    *smlen = siglen + mlen;

    return 0;
}

int crypto_sign_open(unsigned char *m, size_t *mlen,
                     const unsigned char *sm, size_t smlen,
                     const unsigned char *pk)
{
    if (smlen < CRYPTO_BYTES)
    {
        return QRUOV_ERROR;
    }

    int r = verify(sm, CRYPTO_BYTES, sm + CRYPTO_BYTES, smlen - CRYPTO_BYTES, pk);
    if (r != 0)
    {
        return r;
    }

    (void)memmove(m, sm + CRYPTO_BYTES, smlen - CRYPTO_BYTES);
    *mlen = smlen - CRYPTO_BYTES;

    return 0;
}
