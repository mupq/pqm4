.syntax unified
.thumb
.text
.align 2
.global xgf_dot_asm_102
.type xgf_dot_asm_102, %function
.thumb_func

/* 
 * void xgf_dot_asm_102(xgf *res, const xgf *a, const xgf *b)
 * r0 = res, r1 = a, r2 = b
 * Fixed length: 102.
 */

.macro XGF_ELEM_MLA
    /* Precondition: r7 = a[i], r8 = b[i]. */
    /* Extract the components of a. */
    ubfx    r9,  r7, #0,  #7     /* a0 */
    ubfx    r10, r7, #8,  #7     /* a1 */
    ubfx    r11, r7, #16, #7     /* a2 */
    /* Extract the components of b. */
    ubfx    r12, r8, #0,  #7     /* b0 */
    ubfx    r7,  r8, #8,  #7     /* b1 */
    ubfx    r8,  r8, #16, #7     /* b2 (overwrite r8). */

    /* acc0: a0*b0 + a1*b2 + a2*b1 */
    mla     r4, r9,  r12, r4
    mla     r4, r10, r8,  r4
    mla     r4, r11, r7,  r4

    /* acc1: a0*b1 + a1*b0 + a1*b2 + a2*b1 + a2*b2 */
    mla     r5, r9,  r7,  r5
    mla     r5, r10, r12, r5
    mla     r5, r10, r8,  r5
    mla     r5, r11, r7,  r5
    mla     r5, r11, r8,  r5

    /* acc2: a0*b2 + a1*b1 + a2*b0 + a2*b2 */
    mla     r6, r9,  r8,  r6
    mla     r6, r10, r7,  r6
    mla     r6, r11, r12, r6
    mla     r6, r11, r8,  r6
.endm

.macro XGF_ELEM_PROC
    ldr     r7, [r1], #4
    ldr     r8, [r2], #4
    XGF_ELEM_MLA
.endm

/* For len=102, Mersenne reduction is faster.
 * The accumulated sum can reach about 8 million, requiring 3 folds rather than 2.
 * Finish with a branchless correction that subtracts 127 only when the value is >=127.
 * - acc0: 3 multiplications/element: 3*126*126*102 = 4,858,056.
 * - acc1: 5 multiplications/element: 5*126*126*102 = 8,096,760.
 * - acc2: 4 multiplications/element: 4*126*126*102 = 6,477,408.
 * For the worst-case value x_max = 8,096,760:
 * - fold #1: floor(x_max/128) + 127 = 63,255 + 127 = 63,382
 * - fold #2: floor(63,382/128) + 127 = 495 + 127 = 622
 * - fold #3: floor(622/128) + 127 = 4 + 127 = 131
 * - last: subtract 127 only when >=127, leaving a value in [0,126].
 */
.macro REDUCE127 rX:req, rY:req
    /* fold #1 */
    and     \rY, \rX, #127
    lsrs    \rX, \rX, #7
    adds    \rX, \rX, \rY
    /* fold #2 */
    and     \rY, \rX, #127
    lsrs    \rX, \rX, #7
    adds    \rX, \rX, \rY
    /* fold #3 */
    and     \rY, \rX, #127
    lsrs    \rX, \rX, #7
    adds    \rX, \rX, \rY
    /* branchless correction: if (x >= 127) x -= 127; (127->0) */
    subs    \rX, \rX, #127
    asrs    \rY, \rX, #31
    and     \rY, \rY, #127
    adds    \rX, \rX, \rY
.endm

xgf_dot_asm_102:
    push    {r4-r11, lr}

    /* Initialize the accumulators. */
    movs    r4, #0      /* acc0 */
    movs    r5, #0      /* acc1 */
    movs    r6, #0      /* acc2 */

    /* 4 elements/iteration * 25 iterations = 100 elements. */
    movs    r3, #25
.Lloop_102_unroll4:
    XGF_ELEM_PROC        /* Element #0. */
    XGF_ELEM_PROC        /* Element #1. */
    XGF_ELEM_PROC        /* Element #2. */
    XGF_ELEM_PROC        /* Element #3. */
    subs    r3, r3, #1
    bne     .Lloop_102_unroll4

    /* Process the last 2 elements (102 - 100 = 2). */
    XGF_ELEM_PROC
    XGF_ELEM_PROC

    /* Reduce each accumulator modulo 127. */
    REDUCE127 r4, r7
    REDUCE127 r5, r7
    REDUCE127 r6, r7

    /* Pack res = acc0 | (acc1<<8) | (acc2<<16). */
    lsls    r5, r5, #8
    lsls    r6, r6, #16
    orrs    r4, r4, r5
    orrs    r4, r4, r6
    str     r4, [r0]

    pop     {r4-r11, pc}

.size xgf_dot_asm_102, . - xgf_dot_asm_102