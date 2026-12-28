// SPDX-License-Identifier: Unlicense
#include <stddef.h>

/* The marker functions behind the secrecy labels of crypto_declassify.h in a
 * build with PQM4_TRACE_LABELS. They do nothing; a tracer reads their
 * arguments. A build without PQM4_TRACE_LABELS never references them. */

#define LABEL_MARKER(name)                                        \
    void name(const void *ptr, size_t len);                       \
    __attribute__((noipa, used)) void name(const void *ptr, size_t len) { \
        (void)ptr;                                                \
        (void)len;                                                \
        __asm__ volatile("");                                     \
    }

LABEL_MARKER(crypto_label_classify)
LABEL_MARKER(crypto_label_declassify)
LABEL_MARKER(crypto_label_public_output)
LABEL_MARKER(crypto_label_secret_output)
LABEL_MARKER(crypto_label_abs_classify)
