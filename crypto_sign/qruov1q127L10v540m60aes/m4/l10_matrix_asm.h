/* Assembly-only helpers. Copy exactly ten bytes without unaligned word
 * access or reading outside either vector. Inputs and outputs are disjoint. */
.macro l10_copy10 src, dst
    .set byte_index, 0
    .rept 10
        ldrb r7, [\src, #byte_index]
        strb r7, [\dst, #byte_index]
        .set byte_index, byte_index + 1
    .endr
.endm

.macro l10_mxv_function name, unroll
    .global \name
    .type \name, %function
    .thumb_func
\name:
    push {r4-r8, lr}
    mov r2, r0
    mov r5, r1
    movs r4, #QRUOV_M
    movs r6, #(QRUOV_M * QRUOV_L)
    movs r8, #QRUOV_V
.Lmxv_row\@:
    mov r3, r5
    mov r12, r8
.Lmxv_group\@:
    cmp r12, #\unroll
    blo .Lmxv_tail\@
    .rept \unroll
        l10_copy10 r3, r2
        add r3, r3, r6
        add r2, r2, #10
    .endr
    subs r12, r12, #\unroll
    b .Lmxv_group\@
.Lmxv_tail\@:
    cmp r12, #0
    beq .Lmxv_next\@
    l10_copy10 r3, r2
    add r3, r3, r6
    add r2, r2, #10
    subs r12, r12, #1
    b .Lmxv_tail\@
.Lmxv_next\@:
    add r5, r5, #10
    subs r4, r4, #1
    bne .Lmxv_row\@
    pop {r4-r8, pc}
    .size \name, . - \name
.endm

.macro l10_vxv_function name, unroll
    .global \name
    .type \name, %function
    .thumb_func
\name:
    push {r4-r9, lr}
    sub sp, sp, #4
    mov r2, r0
    mov r3, r1
    movs r4, #0
    movs r5, #QRUOV_V
    movw r6, #(QRUOV_V * QRUOV_L)
.Lvxv_row\@:
    add r8, r4, r4, lsl #2
    add r8, r2, r8, lsl #1
    mov r9, r8
    sub r12, r5, r4
.Lvxv_group\@:
    cmp r12, #\unroll
    blo .Lvxv_tail\@
    .rept \unroll
        l10_copy10 r3, r9
        l10_copy10 r3, r8
        add r3, r3, #10
        add r9, r9, #10
        add r8, r8, r6
    .endr
    subs r12, r12, #\unroll
    b .Lvxv_group\@
.Lvxv_tail\@:
    cmp r12, #0
    beq .Lvxv_next\@
    l10_copy10 r3, r9
    l10_copy10 r3, r8
    add r3, r3, #10
    add r9, r9, #10
    add r8, r8, r6
    subs r12, r12, #1
    b .Lvxv_tail\@
.Lvxv_next\@:
    add r2, r2, r6
    add r4, r4, #1
    cmp r4, r5
    blo .Lvxv_row\@
    add sp, sp, #4
    pop {r4-r9, pc}
    .size \name, . - \name
.endm
