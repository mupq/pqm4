.syntax unified
.thumb
.text
.align 2
.global xgf_dot_asm
.type xgf_dot_asm, %function
.thumb_func

/* 
  void xgf_dot_asm(xgf *res, const xgf *a, const xgf *b, int len)
  r0 = res, r1 = a, r2 = b, r3 = len

  Notes:
    - XGF_DOT selects xgf_dot_asm_unroll4_even when len is a multiple of 4.
 */

xgf_dot_asm:
    push    {r4-r11, lr}
    mov     r11, r0

    /* Accumulators. */
    movs    r4, #0          /* acc0 */
    movs    r5, #0          /* acc1 */
    movs    r6, #0          /* acc2 */

.Lloop:
    /* Load xgf(a,b). */
    ldr     r7, [r1], #4    /* a[t] */
    ldr     r8, [r2], #4    /* b[t] */

    /* Extract the bits for a0, a1, and a2. */
    ubfx    r9,  r7, #0,  #7    /* a0 */
    ubfx    r10, r7, #8,  #7    /* a1 */
    ubfx    r0,  r7, #16, #7    /* a2 */

    /* Extract the bits for b0, b1, and b2. */
    ubfx    r7,  r8, #16, #7    /* b2 */
    ubfx    r12, r8, #8,  #7    /* b1 */
    ubfx    r8,  r8, #0,  #7    /* b0 */

    /* Multiply-accumulate operations:
       acc1 = a0*b1 + a1*(b0+b2) + a2*(b1+b2)
       acc2 = a0*b2 + a1*b1 + a2*(b0+b2)
       acc0 = a0*b0 + a1*b2 + a2*b1 */

    /* Precompute b0+b2. */
    adds    r14, r8,  r7          /* r14 = b0 + b2 */

    /* Accumulate the products. */
    mla     r4,  r9,  r8,  r4     /* acc0 += a0*b0 */
    mla     r5,  r9,  r12, r5     /* acc1 += a0*b1 */
    mla     r6,  r9,  r7,  r6     /* acc2 += a0*b2 */

    mla     r4,  r10, r7,  r4     /* acc0 += a1*b2 */
    mla     r6,  r10, r12, r6     /* acc2 += a1*b1 */

    /* Precompute b1+b2. */
    adds    r7,  r12, r7          /* r7 = b1 + b2 */
    subs    r3,  r3,  #1          /* Update the loop counter. */

    mla     r4,  r0,  r12, r4     /* acc0 += a2*b1 */

    mla     r5,  r10, r14, r5     /* acc1 += a1*(b0+b2) */
    mla     r5,  r0,  r7,  r5     /* acc1 += a2*(b1+b2) */
    mla     r6,  r0,  r14, r6     /* acc2 += a2*(b0+b2) */

    bne     .Lloop

.Ldone:
    /* acc0/acc1/acc2 modulo 127 */
    movs    r0,  #127

    /* m = floor(2^32 / 127) = 33818640 = 0x02040810 */
    movw    r12, #0x0810
    movt    r12, #0x0204

    /* q = high32(x * m) for r4, r5, r6 first */
    umull   r8,  r7,  r4,  r12     /* q4 = r7 */
    umull   r9,  r3,  r5,  r12     /* q5 = r3 */
    umull   r10, r14, r6,  r12     /* q6 = r14 */

    mls     r4,  r7,  r0,  r4      /* r4 -= q4*127 */
    cmp     r4,  r0
    it      cs
    subcs   r4,  r4,  r0

    mls     r5,  r3,  r0,  r5      /* r5 -= q5*127 */
    cmp     r5,  r0
    it      cs
    subcs   r5,  r5,  r0

    mls     r6,  r14, r0,  r6      /* r6 -= q6*127 */
    cmp     r6,  r0
    it      cs
    subcs   r6,  r6,  r0

    /* Pack acc0 | (acc1 << 8) | (acc2 << 16) and store. */
    orr     r4,  r4,  r5,  lsl #8
    orr     r4,  r4,  r6,  lsl #16
    str     r4,  [r11]

    pop     {r4-r11, pc}
.size xgf_dot_asm, . - xgf_dot_asm
