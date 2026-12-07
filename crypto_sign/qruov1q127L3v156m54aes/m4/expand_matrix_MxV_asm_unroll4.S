.syntax unified
.thumb
.text
.align 2
.global expand_matrix_MxV_asm_unroll4
.type expand_matrix_MxV_asm_unroll4, %function
.thumb_func

#include "params.h"

/*
  void expand_matrix_MxV_asm_unroll4(xgf *mat, const uint8_t *vec)
    r0 = mat (destination matrix, V words per row, M rows)
    r1 = vec (source bytes, length L * V * M)

 Notes:
    - Use only when QRUOV_V is a multiple of 4.
*/

expand_matrix_MxV_asm_unroll4:
    push    {r4-r11, lr}

    mov     r2, r0              /* r2 = row_ptr (mat) */
    mov     r9, r1              /* r9 = vec */

    /* Outer loop count (QRUOV_M). */
    movs    r3, #QRUOV_M
    cbz     r3, .Ldone

    /* Keep the source stride M * L. */
    movw    r8, #(QRUOV_M * QRUOV_L)

.Louter:
    mov     r4, r9              /* r4 = src */

    /* Inner loop count (V/4 groups of 4 elements). */
    movs    r5, #QRUOV_V
    lsrs    r5, r5, #2
    cbz     r5, .Lrow_done

.Linner4:
    /* First pair: lane0=src, lane1=src+stride. */
    add     r12, r4, r8         /* lane1 = src + stride. */
    ldrh    r0, [r4]            /* a0 | (a1<<8) */
    ldrb    r6, [r4, #2]        /* a2 */
    orr     r0, r0, r6, lsl #16 /* pack0 */

    ldrh    r6, [r12]           /* a0' | (a1'<<8) */
    ldrb    r7, [r12, #2]       /* a2' */
    orr     r6, r6, r7, lsl #16 /* pack1 */

    stm     r2!, {r0, r6}       /* Store two words together. */

    /* Advance src by 2 * stride. */
    add     r4, r4, r8
    add     r4, r4, r8

    /* Second pair: lane2=src, lane3=src+stride. */
    add     r12, r4, r8         /* lane3 = src + stride. */
    ldrh    r0, [r4]
    ldrb    r6, [r4, #2]
    orr     r0, r0, r6, lsl #16 /* pack2 */

    ldrh    r6, [r12]
    ldrb    r7, [r12, #2]
    orr     r6, r6, r7, lsl #16 /* pack3 */

    stm     r2!, {r0, r6}       /* Store two words together in the row. */

    /* Advance src by 2 * stride (4 * stride in total). */
    add     r4, r4, r8
    add     r4, r4, r8

    /* Check whether to continue the loop. */
    subs    r5, r5, #1
    bne     .Linner4

.Lrow_done:
    /* src += L */
    adds    r9, r9, #QRUOV_L

    /* Check the outer loop counter. */
    subs    r3, r3, #1
    bne     .Louter

.Ldone:
    pop     {r4-r11, pc}
.size expand_matrix_MxV_asm_unroll4, . - expand_matrix_MxV_asm_unroll4
