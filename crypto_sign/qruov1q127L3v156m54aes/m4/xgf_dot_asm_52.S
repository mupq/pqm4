.syntax unified
.thumb
.text
.align 2
.global xgf_dot_asm_52
.type xgf_dot_asm_52, %function
.thumb_func

/* 
  void xgf_dot_asm_52(xgf *res, const xgf *a, const xgf *b)
  r0 = res, r1 = a, r2 = b
  Fixed length: 52 (13 * 4).
 */

/* Macro for the 9 multiply-accumulate operations of one element. */
.macro XGF_ELEM9_MLA
    /* Extract the bits for a0, a1, and a2. */
    ubfx    r9,  r7, #0,  #7    /* a0 */
    ubfx    r10, r7, #8,  #7    /* a1 */
    ubfx    r11, r7, #16, #7    /* a2 */

    /* Extract the bits for b0, b1, and b2.
     *   r12=b1, r7=b2, r8=b0
     */
    ubfx    r12, r8,  #8,  #7   /* b1 */
    ubfx    r7,  r8, #16, #7    /* b2 */
    ubfx    r8,  r8, #0,  #7    /* b0 */

    /* Precompute b0+b2 first. */
    mla     r4,  r9,  r8,  r4     /* acc0 += a0*b0 */
    adds    r14, r8,  r7          /* r14 = b0 + b2 */

    /* Accumulate the products. */
    mla     r5,  r9,  r12, r5     /* acc1 += a0*b1 */
    mla     r6,  r9,  r7,  r6     /* acc2 += a0*b2 */
    mla     r4,  r10, r7,  r4     /* acc0 += a1*b2 */
    mla     r6,  r10, r12, r6     /* acc2 += a1*b1 */

    /* b1+b2 */
    adds    r7,  r12, r7          /* r7 = b1 + b2 */
    mla     r4,  r11, r12, r4     /* acc0 += a2*b1 */

    mla     r5,  r10, r14, r5     /* acc1 += a1*(b0+b2) */
    mla     r5,  r11, r7,  r5     /* acc1 += a2*(b1+b2) */
    mla     r6,  r11, r14, r6     /* acc2 += a2*(b0+b2) */
.endm

/* Load and multiply-accumulate one element. */
.macro XGF_ELEM9_PROC
    ldr     r7, [r1], #4
    ldr     r8, [r2], #4
    XGF_ELEM9_MLA
.endm

/* Macro for Barrett reduction. */
.macro BARRETT_REDUCE_ACC rX:req
    umull   r7,  r11, \rX,  r12
    mls     \rX,  r11, r2,  \rX
    cmp     \rX,  r2
    it      cs
    subcs   \rX,  \rX,  r2
.endm

xgf_dot_asm_52:
    push    {r4-r11, lr}

    /* Accumulators. */
    movs    r4, #0          /* acc0 */
    movs    r5, #0          /* acc1 */
    movs    r6, #0          /* acc2 */

    /* Iteration count: 13. */
    movs    r3, #13

.Lloop_52:
    /* Process 4 elements per iteration. */
    XGF_ELEM9_PROC
    XGF_ELEM9_PROC
    XGF_ELEM9_PROC
    XGF_ELEM9_PROC

    /* Update the loop counter. */
    subs    r3,  r3,  #1
    bne     .Lloop_52

    /* acc0/acc1/acc2 modulo 127 */
    movs    r2,  #127

    /* m = floor(2^32 / 127) = 0x02040810 */
    movw    r12, #0x0810
    movt    r12, #0x0204

    BARRETT_REDUCE_ACC r4
    BARRETT_REDUCE_ACC r5
    BARRETT_REDUCE_ACC r6

    orr     r4,  r4,  r5,  lsl #8
    orr     r4,  r4,  r6,  lsl #16
    str     r4,  [r0]

    pop     {r4-r11, pc}
.size xgf_dot_asm_52, . - xgf_dot_asm_52
