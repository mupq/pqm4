.syntax unified
.thumb
.text
.align  2

.global acc_bilinear_127
.type   acc_bilinear_127, %function
.thumb_func
/*
    uint32_t acc_bilinear_127(const uint8_t *sij, const uint8_t *vec, int len);
 */

acc_bilinear_127:
    push    {r4-r7, lr}
    stmdb   sp!, {r8, r9}
    movs    r3, #0

    /* 4/8-element loops: process blocks of 8, then blocks of 4. */
    cmp     r2, #8
    blt     .Lloop4_entry

.Lloop8:
    /* Process 8 elements together to reduce pipeline stalls. */
    ldr     r4, [r0], #4
    ldr     r5, [r1], #4
    ldr     r8, [r0], #4
    ldr     r9, [r1], #4

    /* First 4 elements. */
    uxtb16  r6, r4
    uxtb16  r7, r5
    smlad   r3, r6, r7, r3
    uxtb16  r6, r4, ror #8
    uxtb16  r7, r5, ror #8
    smlad   r3, r6, r7, r3

    /* Last 4 elements. */
    uxtb16  r6, r8
    uxtb16  r7, r9
    smlad   r3, r6, r7, r3
    uxtb16  r6, r8, ror #8
    uxtb16  r7, r9, ror #8
    smlad   r3, r6, r7, r3

    subs    r2, r2, #8
    cmp     r2, #8
    bge     .Lloop8

.Lloop4_entry:
    cmp     r2, #4
    blt     .Ltail

.Lloop4:
    /* Load 4 bytes at a time. */
    ldr     r4, [r0], #4        /* p3 p2 p1 p0 (byte order depends on endianness; use UXTB16 and ROR #8 to extract the lanes). */
    ldr     r5, [r1], #4        /* q3 q2 q1 q0 */

    /* Extract bytes 0 and 2 into halfwords: [15:0]=byte0, [31:16]=byte2. */
    uxtb16  r6, r4
    uxtb16  r7, r5
    smlad   r3, r6, r7, r3      /* r3 += p0*q0 + p2*q2 */

    /* Extract bytes 1 and 3 into halfwords with UXTB16 and ROR #8 on Rm. */
    uxtb16  r6, r4, ror #8
    uxtb16  r7, r5, ror #8
    smlad   r3, r6, r7, r3      /* r3 += p1*q1 + p3*q3 */

    subs    r2, r2, #4
    cmp     r2, #4
    bge     .Lloop4

.Ltail:
    /* Process the remaining elements. */
    cmp     r2, #2
    blt     .Ltail1
    ldrh    r4, [r0], #2        /* p1 p0 */
    ldrh    r5, [r1], #2        /* q1 q0 */
    /* p0 = r4 & 0xFF, p1 = (r4 >> 8) & 0xFF */
    uxtb    r6, r4              /* p0 */
    lsrs    r4, r4, #8
    uxtb    r7, r4              /* p1 */
    /* Extract q0 and q1 in the same way. */
    uxtb    r12, r5             /* q0 */
    lsrs    r5, r5, #8
    uxtb    r5, r5              /* q1 */
    /* r3 += p0*q0 + p1*q1 */
    mla     r3, r6, r12, r3
    mla     r3, r7, r5, r3
    subs    r2, r2, #2

.Ltail1:
    /* Process the remaining element. */
    cmp     r2, #1
    blt     .Lreduce
    ldrb    r4, [r0], #1
    ldrb    r5, [r1], #1
    mla     r3, r4, r5, r3

    /* GF(q) reduction: q=127=2^7-1.
     * Repeat t = (x & 0x7F) + (x >> 7), then subtract 127 at most twice.
     * This yields t = x mod 127.
     */
.Lreduce:
    mov     r0, r3          /* r0 = accumulated sum. */

    /* Fold 4 times (ceil(26/7)=4). */
    movs    r12, #4
.LfoldN:
    and     r1, r0, #0x7F   /* r1 = (r0 & 127) */
    lsrs    r0, r0, #7      /* r0 = (r0 >> 7)  */
    adds    r0, r0, r1      /* r0 = (r0 >> 7) + (r0 & 127) */
    subs    r12, r12, #1
    bne     .LfoldN

    /* Normalize to [0,126] using conditional subtraction (IT) without branches. */
    cmp     r0, #127
    it      hs
    subhs   r0, r0, #127
    cmp     r0, #127
    it      hs
    subhs   r0, r0, #127

.Lret:
    ldmia   sp!, {r8, r9}
    pop     {r4-r7, pc}

    .size   acc_bilinear_127, .-acc_bilinear_127
