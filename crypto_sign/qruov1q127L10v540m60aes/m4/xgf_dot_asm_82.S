#include "params.h"
#if SECURITY_LEVEL == 3 && QRUOV_L == 10
.syntax unified
.cpu cortex-m4
.thumb
.text
.align 2
.global xgf_dot_l10_asm_82
.type xgf_dot_l10_asm_82, %function
.thumb_func
/* Level 3 fixed-length V=82 entry, using the common L=10 arithmetic. */
xgf_dot_l10_asm_82:
    movs r3, #82
    b xgf_dot_l10_asm
.size xgf_dot_l10_asm_82, . - xgf_dot_l10_asm_82
#endif
.section .note.GNU-stack,"",%progbits
