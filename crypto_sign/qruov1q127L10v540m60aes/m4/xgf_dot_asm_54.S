#include "params.h"
#if SECURITY_LEVEL == 1 && QRUOV_L == 10
.syntax unified
.cpu cortex-m4
.thumb
.text
.align 2
.global xgf_dot_l10_asm_54
.type xgf_dot_l10_asm_54, %function
.thumb_func
/* Fixed-length V=54 entry, as in the L=3 parameter-specific kernels. */
xgf_dot_l10_asm_54:
    movs r3, #54
    b xgf_dot_l10_asm
.size xgf_dot_l10_asm_54, . - xgf_dot_l10_asm_54
#endif
.section .note.GNU-stack,"",%progbits
