#ifndef QRUOV_L10_ASM_H
#define QRUOV_L10_ASM_H

#include <stdint.h>
#include "params.h"

/* C-stage representation; L=3 packed-word assembly cannot consume this type. */
typedef struct { uint8_t c[QRUOV_L]; } xgf;

/* Level 1/3/5 on a Cortex-M4 DSP target select the L=10 kernels.
 * Host builds and -DQRUOV_L10_FORCE_C retain the original C path. */
#if (SECURITY_LEVEL == 1 || SECURITY_LEVEL == 3 || SECURITY_LEVEL == 5) && QRUOV_L == 10 && \
    defined(__ARM_FEATURE_DSP) && !defined(QRUOV_L10_FORCE_C)
#define QRUOV_L10_ASM_ENABLED 1
void xgf_dot_l10_asm(xgf *out, const xgf *a, const xgf *b, int len);
void xgf_dot_l10_asm_54(xgf *out, const xgf *a, const xgf *b, int len);
void xgf_dot_l10_asm_82(xgf *out, const xgf *a, const xgf *b, int len);
void xgf_dot_l10_asm_104(xgf *out, const xgf *a, const xgf *b, int len);
void expand_matrix_MxV_l10_asm(xgf *out, const uint8_t *in);
void expand_matrix_MxV_l10_asm_unroll4(xgf *out, const uint8_t *in);
void expand_symmetric_matrix_VxV_l10_asm(xgf *out, const uint8_t *in);
void expand_symmetric_matrix_VxV_l10_asm_unroll4(xgf *out, const uint8_t *in);
#else
#define QRUOV_L10_ASM_ENABLED 0
#endif

#endif
