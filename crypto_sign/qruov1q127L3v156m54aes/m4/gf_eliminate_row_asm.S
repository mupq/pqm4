.syntax unified
.thumb
.text
.align 2
.global gf_eliminate_row_asm
.type gf_eliminate_row_asm, %function
.thumb_func

/*
  void gf_eliminate_row_asm(
    uint8_t *__restrict row_target,
    const uint8_t *__restrict row_pivot,
    int start, int dim, uint8_t factor);

  Notes:
  - Assumes QRUOV_q=127; update r5 and bias if q changes.
*/

gf_eliminate_row_asm:
  push  {r4-r8, lr}

  /* Load the fifth argument, factor, after push {r4-r8,lr} consumes 24 stack bytes. */
  ldr   r4, [sp, #24]                   /* r4 = factor */

  /* Set up the parameters. */
  add   r0, r0, r2                      /* r0 = t = row_target + start */
  add   r1, r1, r2                      /* r1 = p = row_pivot + start */
  subs  r3, r3, r2                      /* r3 = n = dim - start */

  /* Set QRUOV_q and bias. */
  movs  r5, #127                      /* r5 = 127 */
  ldr   r6, =32512                      /* r6 = bias(QRUOV_q * 256) */
  /* m = floor(2^32 / 127) = 33818640 = 0x02040810 */
  movw  r8, #0x0810
  movt  r8, #0x0204

  /* Return if n <= 0. */
  cmp   r3, #0
  ble   .Ldone

  /* Unroll the loop by 4 elements. */
  cmp   r3, #4
  blt   .Ltail

.Lloop4:
  /* First element. */
  ldrb  r12, [r1]                       /* r12 = row_pivot[k] */
  ldrb  r7,  [r0]                       /* r7  = row_target[k] */
  mul   r2,  r4,  r12                   /* r2  = prod = factor * pivot */
  adds  r7,  r7,  r6                    /* r7  = t + bias */  
  subs  r2,  r7,  r2                    /* r2  = val = (t + bias) - prod */
  umull r7,  r12, r2,  r8               /* r12 = q = high32(val * m) */
  mls   r2,  r12, r5,  r2               /* r2 = val - q*127 */
  cmp   r2,  r5
  it    cs
  subcs r2,  r2,  r5
  strb  r2,  [r0]                       /* row_target[k] = r */

  /* Second element. */
  ldrb  r12, [r1, #1]                   /* r12 = row_pivot[k+1] */
  ldrb  r7,  [r0, #1]                   /* r7  = row_target[k+1] */
  mul   r2,  r4,  r12
  adds  r7,  r7,  r6
  subs  r2,  r7,  r2
  umull r7,  r12, r2,  r8               /* q = high32(val * m) */
  mls   r2,  r12, r5,  r2               /* r = val - q*127 */
  cmp   r2,  r5
  it    cs
  subcs r2,  r2,  r5
  strb  r2,  [r0, #1]

  /* Third element. */
  ldrb  r12, [r1, #2]                   /* r12 = row_pivot[k+2] */
  ldrb  r7,  [r0, #2]                   /* r7  = row_target[k+2] */
  mul   r2,  r4,  r12
  adds  r7,  r7,  r6
  subs  r2,  r7,  r2
  umull r7,  r12, r2,  r8               /* q = high32(val * m) */
  mls   r2,  r12, r5,  r2               /* r = val - q*127 */
  cmp   r2,  r5
  it    cs
  subcs r2,  r2,  r5
  strb  r2,  [r0, #2]

  /* Fourth element. */
  ldrb  r12, [r1, #3]                   /* r12 = row_pivot[k+3] */
  ldrb  r7,  [r0, #3]                   /* r7  = row_target[k+3] */
  mul   r2,  r4,  r12
  adds  r7,  r7,  r6
  subs  r2,  r7,  r2
  umull r7,  r12, r2,  r8               /* q = high32(val * m) */
  mls   r2,  r12, r5,  r2               /* r = val - q*127 */
  cmp   r2,  r5
  it    cs
  subcs r2,  r2,  r5
  strb  r2,  [r0, #3]

  /* Update the loop counter and the source pointer. */
  add   r1,  r1,  #4                    /* p += 4 */
  add   r0,  r0,  #4                    /* t += 4 */
  subs  r3,  r3,  #4                    /* n -= 4 */
  cmp   r3,  #4
  bge   .Lloop4

  /* Process the remaining elements. */
.Ltail:
  cmp   r3,  #0
  beq   .Ldone

.Lloop1:
  /* Process each remaining element individually. */
  ldrb  r12, [r1]                       /* r12 = row_pivot[k] */
  ldrb  r7,  [r0]                       /* r7  = row_target[k] */
  mul   r2,  r4,  r12                   /* prod = factor * pivot */
  adds  r7,  r7,  r6                    /* t + bias */
  subs  r2,  r7,  r2                    /* val = (t + bias) - prod */
  umull r7,  r12, r2,  r8               /* q = high32(val * m) */
  mls   r2,  r12, r5,  r2               /* r = val - q*127 */
  cmp   r2,  r5
  it    cs
  subcs r2,  r2,  r5
  strb  r2,  [r0]                       /* store */

  add   r1,  r1,  #1                    /* p++ */
  add   r0,  r0,  #1                    /* t++ */
  subs  r3,  r3,  #1                    /* n-- */
  cmp   r3,  #0
  bne   .Lloop1

.Ldone:
  pop   {r4-r8, pc}

.size gf_eliminate_row_asm, . - gf_eliminate_row_asm
