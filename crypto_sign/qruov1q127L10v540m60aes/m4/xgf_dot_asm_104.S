#include "params.h"
#if SECURITY_LEVEL == 5 && QRUOV_L == 10
.syntax unified
.cpu cortex-m4
.thumb
.text
.align 2
.global xgf_dot_l10_asm_104
.type xgf_dot_l10_asm_104, %function
.thumb_func
/* Level 5 fixed-length V=104 entry, using the common L=10 arithmetic. */
xgf_dot_l10_asm_104:
    movs r3, #104
    b xgf_dot_l10_asm
.size xgf_dot_l10_asm_104, . - xgf_dot_l10_asm_104
#endif
.section .note.GNU-stack,"",%progbits
