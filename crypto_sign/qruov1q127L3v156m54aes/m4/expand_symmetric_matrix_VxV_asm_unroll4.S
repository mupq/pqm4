.syntax unified
.thumb
.text
.align 2
.global expand_symmetric_matrix_VxV_asm_unroll4
.type expand_symmetric_matrix_VxV_asm_unroll4, %function
.thumb_func

#include "params.h"

/*
  void expand_symmetric_matrix_VxV_asm(xgf *mat, const uint8_t *vec)
    r0 = mat (destination symmetric matrix, V x V words)
    r1 = vec (source bytes, length V*(V+1)/2 * L)

 Notes:
    - Use only when QRUOV_V is a multiple of 4.
*/

expand_symmetric_matrix_VxV_asm_unroll4:
    push    {r4-r9, lr}

    mov     r4, r1              /* r4 = src (vec + offset) */
    mov     r8, r0              /* r8 = mat */
    movw    r12, #(QRUOV_V * 4) /* r12 = V * sizeof(xgf) */
    movs    r3, #QRUOV_V        /* r3 = QRUOV_V */
    movs    r7, #0              /* r7 = i(= 0) */

    cmp     r3, #0
    bne     0f
    b.w     .Ldone4
0:

.Louter_i4:
    /* Inner loop count: V - i (C: for(j=i; j<V; ...)). */
    subs    r5, r3, r7          /* r5 = V - i */
    cmp     r5, #0
    bne     1f
    b.w     .Lnext_i4
1:

    /* dest1_ptr = &mat[i*V + j] */
    add     r2, r8, r7, lsl #2  /* r2 = dest1_ptr */

    /* dest2_ptr = &mat[i + i*V] */
    mov     r9, r2              /* r9 = dest2_ptr */

    /* Process 4 elements together. */
    lsrs    r5, r5, #2          /* Update the loop counter in r5. */

    /* If fewer than 4 elements remain, proceed to the tail. */
    cmp     r5, #0
    bne     2f
    bl      .Ltail_pairs4_entry
2:

.Linner_groups4:
    /* First j element (expand_xgf). */
    ldrh    r6, [r4]
    ldrb    r0, [r4, #2]
    orr     r6, r6, r0, lsl #16

    /* Save the first packed value. */
    mov     r1, r6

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

    /* Third j element (expand_xgf). */
    ldrh    r6, [r4, #(2 * QRUOV_L)]
    ldrb    r0, [r4, #((2 * QRUOV_L) + 2)]
    orr     r6, r6, r0, lsl #16

    mov     r1, r6
    str     r1, [r9]
    add     r9, r9, r12

    /* Fourth j element (expand_xgf). */
    ldrh    r6, [r4, #(3 * QRUOV_L)]
    ldrb    r0, [r4, #((3 * QRUOV_L) + 2)]
    orr     r6, r6, r0, lsl #16 /* r6 = pack3 */

    /* Store two words together. */
    stm     r2!, {r1, r6}

    /* Store the symmetric entry. */
    str     r6, [r9]
    add     r9, r9, r12

    /* Update src and the loop counter (offset += 4*L). */
    add     r4, r4, #(4 * QRUOV_L)
    subs    r5, r5, #1
    /* Check whether to continue the loop. */
    beq     4f
    b.w     .Linner_groups4
4:
    bl      .Ltail_pairs4_entry

.Ltail_pairs4_entry:
    /* Process the remaining 0 to 3 elements. */
    subs    r0, r3, r7          /* r0 = V - i */
    ands    r0, r0, #3          /* r0 = (V - i) & 3 */
    lsrs    r0, r0, #1          /* r0 = tail_pairs (0 or 1) */

    cmp     r0, #0
    bne     3f
    bl      .Lsingle4_entry
3:

    /* First element. */
    ldrh    r6, [r4]
    ldrb    r0, [r4, #2]
    orr     r6, r6, r0, lsl #16
    mov     r1, r6
    str     r1, [r9]
    add     r9, r9, r12

    /* Second element. */
    ldrh    r6, [r4, #QRUOV_L]
    ldrb    r0, [r4, #(QRUOV_L + 2)]
    orr     r6, r6, r0, lsl #16

    /* Store the packed pair together. */
    stm     r2!, {r1, r6}

    str     r6, [r9]
    add     r9, r9, r12

    /* Update src. */
    add     r4, r4, #(2 * QRUOV_L)

.Lsingle4_entry:
    /* unroll4_even requires QRUOV_V % 4 == 0, so QRUOV_V is always even.
       A single remaining element therefore occurs only when i is odd. */
    tst     r7, #1
    beq     .Lrow_done_i4

    /* Process the single remaining element. */
    ldrh    r6, [r4]
    ldrb    r0, [r4, #2]
    orr     r6, r6, r0, lsl #16
    str     r6, [r2], #4
    str     r6, [r9]

    add     r9, r9, r12
    add     r4, r4, #QRUOV_L

.Lrow_done_i4:
.Lnext_i4:
    /* Next row: i++, row_base += V*4. */
    adds    r7, r7, #1
    add     r8, r8, r12

    /* Continue the outer loop while i < V. */
    cmp     r7, r3
    bge     .Ldone4
    b.w     .Louter_i4

.Ldone4:
    pop     {r4-r9, pc}

.size expand_symmetric_matrix_VxV_asm_unroll4, . - expand_symmetric_matrix_VxV_asm_unroll4
