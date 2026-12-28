// SPDX-License-Identifier: Unlicense
#ifndef PQM4_CRYPTO_DECLASSIFY_H
#define PQM4_CRYPTO_DECLASSIFY_H

/* Secrecy labels.
 *  crypto_abs_classify(ptr, len):  the memory holds an intermediate secret from
 *                                  here on (a seed, a nonce, a noise value): no
 *                                  output may receive it, public or secret.
 *  crypto_classify(ptr, len):      the memory holds secret data from here on,
 *                                  which a secret output may receive. On an
 *                                  intermediate secret it states that the value
 *                                  is part of a secret output; every such use
 *                                  states why.
 *  crypto_declassify(ptr, len):    the memory's content is public from here
 *                                  on; every use states why.
 *  crypto_public_output(ptr, len): an output that is public (a public key, a
 *                                  signature, a ciphertext); it must only ever
 *                                  receive public data.
 *  crypto_secret_output(ptr, len): an output that is secret (a secret key, a
 *                                  shared secret); it may receive classified
 *                                  data, never an intermediate secret.
 *
 * Levels: public < classified < intermediate secret. A level changes only
 * through a label; data computed from labeled data carries the strictest
 * level of its inputs.
 *
 *   from                 to                   label                 condition
 *   public               classified           crypto_classify       none (raise)
 *   public               intermediate secret  crypto_abs_classify   none (raise)
 *   classified           intermediate secret  crypto_abs_classify   none (raise)
 *   intermediate secret  classified           crypto_classify       LOWER: state why the
 *                                                                   value is part of a
 *                                                                   secret output
 *   classified           public               crypto_declassify     LOWER: state why the
 *   intermediate secret  public               crypto_declassify     value is public
 *
 * The rules checked: no classified value is stored into a public output, and
 * no intermediate secret is stored into any output.
 *
 * They compile to nothing. With PQM4_TRACE_LABELS defined, each is a call to
 * an empty function that the tracer in tracers/ watches. */

#ifdef PQM4_TRACE_LABELS

#include <stddef.h>

void crypto_label_abs_classify(const void *ptr, size_t len);
void crypto_label_classify(const void *ptr, size_t len);
void crypto_label_declassify(const void *ptr, size_t len);
void crypto_label_public_output(const void *ptr, size_t len);
void crypto_label_secret_output(const void *ptr, size_t len);

#define crypto_abs_classify(ptr, len) crypto_label_abs_classify((ptr), (len))
#define crypto_classify(ptr, len) crypto_label_classify((ptr), (len))
#define crypto_declassify(ptr, len) crypto_label_declassify((ptr), (len))
#define crypto_public_output(ptr, len) crypto_label_public_output((ptr), (len))
#define crypto_secret_output(ptr, len) crypto_label_secret_output((ptr), (len))

#else

#define crypto_abs_classify(ptr, len)
#define crypto_classify(ptr, len)
#define crypto_declassify(ptr, len)
#define crypto_public_output(ptr, len)
#define crypto_secret_output(ptr, len)

#endif

#endif
