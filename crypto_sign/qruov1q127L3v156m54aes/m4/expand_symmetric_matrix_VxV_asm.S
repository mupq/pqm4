.syntax unified
.thumb
.text
.align 2
.global expand_symmetric_matrix_VxV_asm
.type expand_symmetric_matrix_VxV_asm, %function
.thumb_func

#include "params.h"

/*
  void expand_symmetric_matrix_VxV_asm(xgf *mat, const uint8_t *vec)
    r0 = mat (destination symmetric matrix, V x V words)
    r1 = vec (source bytes, length V*(V+1)/2 * L)
*/

expand_symmetric_matrix_VxV_asm:
    push    {r4-r11, lr}

    mov     r4, r1              /* r4 = src (vec + offset) */
    mov     r8, r0              /* r8 = mat */
    movw    r12, #(QRUOV_V * 4) /* r12 = V * sizeof(xgf) */
    movs    r3, #QRUOV_V        /* r3 = QRUOV_V */
    movs    r7, #0              /* r7 = i(= 0) */

    cbz     r3, .Ldone

.Louter_i:
    /* Inner loop count: V - i (C: for(j=i; j<V; ...)). */
    subs    r5, r3, r7          /* r5 = V - i */
    cbz     r5, .Lnext_i

    /* dest1_ptr = &mat[i*V + j] */
    add     r2, r8, r7, lsl #2  /* r2 = dest1_ptr */

    /* dest2_ptr = &mat[i + i*V] */
    mov     r9, r2              /* r9 = dest2_ptr */

    /* Process 2 elements at a time; handle a single remaining element separately. */
    mov     r6, r5              /* Save V - i in r6. */
    lsrs    r5, r5, #1          /* r5 = (V - i) >> 1 */
    beq     .Linner_single_j    /* Handle the single remaining element. */

.Linner_pairs_j:
    /* First j element (expand_xgf). */
    ldrh    r6, [r4]            /* Load a0 | (a1<<8) as a halfword. */
    ldrb    r0, [r4, #2]        /* Load a2 separately. */
    orr     r6, r6, r0, lsl #16

    /* Save the first packed value. */
    mov     r1, r6              /* r1 = first packed value. */

    /* Store mat[j*V + i], then advance by V*4. */
    str     r1, [r9]
    add     r9, r9, r12

    /* Second j element (expand_xgf). */
    ldrh    r6, [r4, #QRUOV_L]
    ldrb    r0, [r4, #(QRUOV_L + 2)]
    orr     r6, r6, r0, lsl #16

    /* Store mat[i*V + j] and mat[i*V + (j+1)] together. */
    stm     r2!, {r1, r6}

    /* Store mat[(j+1)*V + i]. */
    str     r6, [r9]
    add     r9, r9, r12

    /* Update src and the counter (offset += 2*L). */
    add     r4, r4, #(2 * QRUOV_L)
    subs    r5, r5, #1
    bne     .Linner_pairs_j

    /* Proceed to the remaining-element check. */
    b       .Linner_single_j

.Linner_single_j:
    /* Check for a remaining element once; the parity depends on V because the inner loop starts at j=i. */
#if ((QRUOV_V & 1) == 0)
    /* For even V, a single remaining element occurs only when i is odd. */
    tst     r7, #1
    beq     .Lrow_done_i
#else
    /* For odd V, a single remaining element occurs only when i is even. */
    tst     r7, #1
    bne     .Lrow_done_i
#endif

    /* Process the remaining element. */
    ldrh    r6, [r4]
    ldrb    r0, [r4, #2]
    orr     r6, r6, r0, lsl #16
    str     r6, [r2], #4
    str     r6, [r9]

    add     r9, r9, r12
    add     r4, r4, #QRUOV_L
    b       .Lrow_done_i

.Lrow_done_i:
.Lnext_i:
    /* Next row: i++, row_base += V*4. */
    adds    r7, r7, #1
    add     r8, r8, r12

    /* Continue the outer loop while i < V. */
    cmp     r7, r3
    blt     .Louter_i

.Ldone:
    pop     {r4-r11, pc}

.size expand_symmetric_matrix_VxV_asm, . - expand_symmetric_matrix_VxV_asm
