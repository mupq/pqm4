.syntax unified
.thumb
.text
.align 2
.global expand_matrix_MxV_asm
.type expand_matrix_MxV_asm, %function
.thumb_func

#include "params.h"

/*
  void expand_matrix_MxV_asm(xgf *mat, const uint8_t *vec)
    r0 = mat (destination matrix, V words per row, M rows)
    r1 = vec (source bytes)
  Assembly implementation of expand_matrix_MxV:
*/

expand_matrix_MxV_asm:
    push    {r4-r11, lr}

    mov     r2, r0              /* r2 = row_ptr (mat) */
    mov     r9, r1              /* r9 = vec */

    /* Outer loop count (QRUOV_M). */
    movs    r3, #QRUOV_M
    cbz     r3, .Ldone

    /* Keep the inner-loop source stride M * L and the value V. */
    movw    r8, #(QRUOV_M * QRUOV_L)
    movs    r10, #QRUOV_V

.Louter:
    mov     r4, r9              /* r4 = src */

    /* Inner loop count (QRUOV_V). */
    mov     r5, r10
    cbz     r5, .Lrow_done

.Linner2:
    /* Process 2 elements at a time; handle a single remaining element separately. */
    cmp     r5, #1
    beq     .Linner_single

    add     r12, r4, r8         /* r12 = src + stride. */

    /* First element. */
    /* expand_xgf: load src[0..1] as a halfword and load a2 separately. */
    ldrh    r6, [r4]            /* r6 = a0 | (a1<<8) */
    ldrb    r0, [r4, #2]        /* a2 */
    orr     r6, r6, r0, lsl #16

    /* Save the first packed value for the subsequent two-word store. */
    mov     r0, r6

    /* Second element. */
    ldrh    r6, [r12]           /* r6 = a0' | (a1'<<8) */
    ldrb    r1, [r12, #2]       /* a2' */
    orr     r6, r6, r1, lsl #16

    /* Store two consecutive words, r0 followed by r6. */
    stm     r2!, {r0, r6}

    /* Advance src by 2 * stride and decrement the counter by 2. */
    add     r4, r4, r8
    add     r4, r4, r8
    subs    r5, r5, #2
    bne     .Linner2
    b       .Lrow_done

.Linner_single:
    /* Process the single remaining element. */
    ldrh    r6, [r4]            /* r6 = a0 | (a1<<8) */
    ldrb    r0, [r4, #2]        /* a2 */
    orr     r6, r6, r0, lsl #16

    str     r6, [r2], #4
    add     r4, r4, r8
    subs    r5, r5, #1
    bne     .Linner2


.Lrow_done:
    /* src += L */
    adds    r9, r9, #QRUOV_L

    /* Check the outer loop counter. */
    subs    r3, r3, #1
    bne     .Louter

.Ldone:
    pop     {r4-r11, pc}
.size expand_matrix_MxV_asm, . - expand_matrix_MxV_asm
