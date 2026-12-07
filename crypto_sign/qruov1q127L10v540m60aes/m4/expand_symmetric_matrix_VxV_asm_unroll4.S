#include "params.h"
#if (SECURITY_LEVEL == 1 || SECURITY_LEVEL == 3 || SECURITY_LEVEL == 5) && QRUOV_L == 10
.syntax unified
.cpu cortex-m4
.thumb
.text
.align 2
#include "l10_matrix_asm.h"
l10_vxv_function expand_symmetric_matrix_VxV_l10_asm_unroll4, 4
#endif
.section .note.GNU-stack,"",%progbits
