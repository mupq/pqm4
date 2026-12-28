# Classifying data written to output buffers

- Treat a caller's output buffer as observable throughout the call. An observer could read a
  temporary value before the implementation overwrites it.
- Apply the policy to **every store** into a declared output, including stores from a signing
  attempt that later fails.

## Three levels and two output rules

| Level | Meaning             | Public output | Secret output | Example                   |
|-------|---------------------|---------------|---------------|---------------------------|
| P     | Public              | Allowed       | Allowed       | Public key                |
| C     | Classified          | Reported      | Allowed       | Secret key component      |
| A     | Intermediate secret | Reported      | Reported      | Fresh signing randomness  |

- A public output accepts only P. A secret output accepts P or C.
- A local temporary can hold any level. Its contents keep their level when copied.
- The order is P < C < A. A computed value inherits the strictest level of its inputs.
  Hashing or packing a value alone never lowers its level.
- The tracker starts with P for unmarked inputs. A missing input label can hide a violation.
- The Armv7-M tracker keeps one label per register and per byte of memory. It treats the
  flags as one register and reads them for instructions in an IT block. It tracks the data
  read by a load, excluding the register used only to select the address.

## Annotating a function

- Include [crypto_declassify.h](../../common/crypto_declassify.h). Each macro takes a pointer
  and a byte count.
- Declare each output before its first write and mark each secret before use.

| Macro                          | Effect on the named bytes                         |
|--------------------------------|---------------------------------------------------|
| `crypto_public_output(p, n)`   | Declare a destination for public data only.       |
| `crypto_secret_output(p, n)`   | Declare a destination for P or C.                 |
| `crypto_abs_classify(p, n)`    | Set the current value to A.                       |
| `crypto_classify(p, n)`        | Set the current value to C.                       |
| `crypto_declassify(p, n)`      | Set the current value to P.                       |

- An output declaration constrains future stores. It leaves the label of the contents alone.
- Label the source before copying it. Relabeling a buffer cannot undo a previous store or
  change a copy already held in another buffer or register.
- Explain every lowering at its call site. For A → C, identify the secret output component.
  For A → P or C → P, explain why the value can be public **at that point**.
- Normal builds compile these macros away. With `PQM4_TRACE_LABELS`, the tracker observes
  calls to the [marker functions](../../common/crypto_declassify.c).

### Example — packing a secret key component

- In [ML-DSA key generation](../../crypto_sign/ml-dsa-44/m4fstack/sign.c), the sampled
  polynomial inherits A from its seed. Allow its encoding in the secret key, then restore A
  before reusing the polynomial in the matrix product.

```c
/* This polynomial of s1 belongs in the secret key. */
crypto_classify(tC, sizeof(poly));
pack_sk_s1(sk, tC, j);
/* Further computations use it as an intermediate secret. */
crypto_abs_classify(tC, sizeof(poly));
```

## ML-DSA-44, ML-DSA-65 and ML-DSA-87

- The three parameter sets share [m4f](../../crypto_sign/ml-dsa-44/m4f/sign.c) and
  [m4fstack](../../crypto_sign/ml-dsa-44/m4fstack/sign.c) signing and key generation code.
- Key generation declares `pk` public and `sk` secret. The random seed starts at A.
  The public key contains `rho` and `t1` (P). Packing the secret key permits `key`, `s1`,
  `s2` and `t0` at C.
- ML-DSA signing inputs in `m4f` and `m4fstack`
  - `key`, `s1`, `s2` — classified with `crypto_classify`.
  - Fresh randomness `rnd` — intermediate secret, marked with
    `crypto_abs_classify(rnd, RNDBYTES)` immediately after `randombytes`.
    The tracker reports a store of `rnd` to either kind of declared output.
  - `rho` and the public key hash `tr` are public. Signing also treats `t0` as public
    under [FIPS 204 §6.1](https://nvlpubs.nist.gov/nistpubs/fips/nist.fips.204.pdf#page=32).
- Signing declares `sig` public. The packed commitment `w1` stays local. The commitment
  hash is declassified just before copying it to `sig` after the attempt succeeds.
  The separate length output `siglen` has no output declaration.

### Two assumptions about rejected attempts

- **Response z.** `m4f` releases the full vector after its norm check. `m4fstack` releases
  each passing polynomial immediately. The latter assumes that an observer can see the
  passing prefix and where a later polynomial fails without learning secret key information.
- **Hints h.** Both implementations release one row after its norm checks and the running
  hint count check. They assume that earlier rows can remain observable if a later row
  fails a norm check or takes the count above `OMEGA`.
  `m4fstack` checks all low bits first, then releases each row's packed indices and count.
- The tracker trusts these declassifications. A trace cannot justify either assumption.
  For example, [hint packing](../../crypto_sign/ml-dsa-44/m4fstack/stack.c) uses a branch
  to decide which indices to write. The tracker does not propagate that decision to the index.

## ML-KEM-512, ML-KEM-768 and ML-KEM-1024

- [Key generation](../../crypto_kem/ml-kem-768/m4fspeed/kem.c) declares `pk` public and
  `sk` secret. The first half of `coins` is the seed `d` (A). The second half is the
  rejection value `z` (C), which goes into the secret key.
- [m4fspeed](../../crypto_kem/ml-kem-768/m4fspeed/indcpa.c) and
  [m4fstack](../../crypto_kem/ml-kem-768/m4fstack/indcpa.c) release the matrix seed and
  each public key polynomial as P. Both mark the secret vector `skpv` as C before packing.
- Decapsulation declares the shared secret `ss` as a secret output. Its input key is
  unmarked on entry to a standalone trace. Encapsulation has no output declarations.
  The current annotations therefore cover key generation more fully than either operation.
