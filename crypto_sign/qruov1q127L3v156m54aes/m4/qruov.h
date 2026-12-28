#ifndef QRUOV_H
#define QRUOV_H

#include <stddef.h>
#include <stdbool.h>

#define QRUOV_ERROR (-1)
#define QRUOV_INVALID_INPUT (1)
#define QRUOV_SIGN_RETRY_EXHAUSTED (1)

int keygen(unsigned char *pk, unsigned char *sk);

int sign(unsigned char *sig, size_t *siglen,
         const unsigned char *m, size_t mlen,
         const unsigned char *sk);

int verify(const unsigned char *sig, size_t siglen,
           const unsigned char *m, size_t mlen,
           const unsigned char *pk);

#endif