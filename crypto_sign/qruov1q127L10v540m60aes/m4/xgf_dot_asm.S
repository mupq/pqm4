/* Level 1/3/5 L=10 counterpart of the packed L=3 xgf_dot_asm.S.
 * AAPCS: r0=out, r1=a, r2=b, r3=len. All coefficients are 0..126.
 * Supports production lengths through N=115 (also len <= 0).
 * Pair coefficients into signed 16-bit lanes for Cortex-M4 SMLAD.
 * Both lanes are nonnegative, so signed and unsigned products agree.
 * Inputs/outputs may be byte-aligned; only our aligned stack uses word loads.
 * Stack: 200 bytes including saved registers. Output may alias either input.
 */
#include "params.h"
#if (SECURITY_LEVEL == 1 || SECURITY_LEVEL == 3 || SECURITY_LEVEL == 5) && QRUOV_L == 10
.syntax unified
.cpu cortex-m4
.thumb
.text
.align 2
.global xgf_dot_l10_asm
.type xgf_dot_l10_asm, %function
.thumb_func
xgf_dot_l10_asm:
    push {r4-r11, lr}
    sub sp, sp, #164
    str r0, [sp, #156]
    str r3, [sp, #160]
    mov r10, r1
    mov r11, r2
    mov r0, sp
    movs r1, #0
    movs r2, #19
.Lzero_acc:
    str r1, [r0], #4
    subs r2, r2, #1
    bne .Lzero_acc
    cmp r3, #0
    ble .Lreduce

.Ldot_element:
    /* A[i] = a_i | (a_(i+1) << 16), with zero beyond degree 9. */
    ldrb r7, [r10]
    .set ai, 0
    .rept 9
        ldrb r8, [r10, #(ai + 1)]
        orr r9, r7, r8, lsl #16
        str r9, [sp, #(76 + 4 * ai)]
        mov r7, r8
        .set ai, ai + 1
    .endr
    str r7, [sp, #112]
    /* B[j] = b_j | (b_(j-1) << 16), with zero below degree 0. */
    movs r7, #0
    .set bj, 0
    .rept 10
        ldrb r8, [r11, #bj]
        orr r9, r8, r7, lsl #16
        str r9, [sp, #(116 + 4 * bj)]
        mov r7, r8
        .set bj, bj + 1
    .endr

    /* Unroll the 19 convolution coefficients, two products per SMLAD.
     * Accumulate across all elements BEFORE the polynomial reduction. */
    .set degree, 0
    .rept 19
        .if degree < 10
            .set first, 0
        .else
            .set first, degree - 9
        .endif
        .if degree < 10
            .set last, degree
        .else
            .set last, 9
        .endif
        ldr r6, [sp, #(4 * degree)]
        .set term, first
        .rept ((last - first + 1) / 2)
            ldr r7, [sp, #(76 + 4 * term)]
            ldr r8, [sp, #(116 + 4 * (degree - term))]
            smlad r6, r7, r8, r6
            .set term, term + 2
        .endr
        .if ((last - first + 1) % 2)
            ldr r7, [sp, #(76 + 4 * term)]
            ldr r8, [sp, #(116 + 4 * (degree - term))]
            uxth r7, r7
            uxth r8, r8
            mla r6, r7, r8, r6
        .endif
        str r6, [sp, #(4 * degree)]
        .set degree, degree + 1
    .endr
    add r10, r10, #10
    add r11, r11, #10
    ldr r3, [sp, #160]
    subs r3, r3, #1
    str r3, [sp, #160]
    bne .Ldot_element

.Lreduce:
    /* x^10 = 1 + 2*x^3; descending order includes second reductions. */
    .set degree, 18
    .rept 9
        ldr r6, [sp, #(4 * degree)]
        ldr r7, [sp, #(4 * (degree - 10))]
        ldr r8, [sp, #(4 * (degree - 7))]
        add r7, r7, r6
        add r8, r8, r6, lsl #1
        str r7, [sp, #(4 * (degree - 10))]
        str r8, [sp, #(4 * (degree - 7))]
        .set degree, degree - 1
    .endr
    /* Same reciprocal reduction as L=3: floor(2^32 / 127). */
    movw r12, #0x0810
    movt r12, #0x0204
    movs r2, #127
    ldr r0, [sp, #156]
    .set coefficient, 0
    .rept 10
        ldr r6, [sp, #(4 * coefficient)]
        umull r8, r9, r6, r12
        mls r6, r9, r2, r6
        cmp r6, r2
        it cs
        subcs r6, r6, r2
        strb r6, [r0, #coefficient]
        .set coefficient, coefficient + 1
    .endr
    /* Clear the accumulator and coefficient-pair workspace. */
    mov r0, sp
    movs r1, #0
    movs r2, #39
.Lwipe:
    str r1, [r0], #4
    subs r2, r2, #1
    bne .Lwipe
    add sp, sp, #164
    pop {r4-r11, pc}
.size xgf_dot_l10_asm, . - xgf_dot_l10_asm
#endif
.section .note.GNU-stack,"",%progbits
