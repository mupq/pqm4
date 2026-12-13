# Tracers for output buffers

Two tools that watch what an implementation stores into its output buffers (a signature, a
ciphertext, a key) while it runs under QEMU on the `mps2-an386` platform. Both only report:
they fail no build and no test.

| Tool | Question it answers | Needs in the source |
|---|---|---|
| `writes.py` | Is a byte of an output written more than once, and does it ever hold a value other than its final one? | nothing |
| `labels.py` | Is data derived from a secret stored into an output before the code declares it public? | secrecy labels |

`sweep.py` runs `writes.py` over the signing function of many signature implementations.

## Requirements

- `qemu-system-arm` and the Arm GNU toolchain, as for the `mps2-an386` platform.
- For `labels.py` also the capstone Python package (`pip install capstone`).

Both tools talk to QEMU's gdb stub over a socket and need no gdb.

## The write tracer

`writes.py` attaches to QEMU's gdb stub, sets a write watchpoint on each output buffer for
the duration of one call, and records every store.

```sh
make PLATFORM=mps2-an386 elf/crypto_sign_ml-dsa-44_m4fstack_test.elf
python3 tracers/writes.py elf/crypto_sign_ml-dsa-44_m4fstack_test.elf crypto_sign_ctx sig=r0:2420
```

- The arguments after the binary are the function to trace and one `name=register:length`
  per output buffer; the register is the argument register that holds the buffer's address.
- A length of `@r1-32` is read from a first run: the 32-bit value the function leaves at the
  pointer in `r1`, minus 32. It gives a signature's length in the `test` binary, which signs
  a 32-byte message.
- `--calls N` traces the first N calls of the function.

For each buffer it prints how many bytes were never written, written once, and written more
than once, and warns about

- bytes written more than once, split into those that only ever held bits of their final
  value (a byte built by two stores) and those that held another value;
- stores of a value that is not a bitwise subset of the final byte.

The `RESULT` line carries the same numbers, tab-separated. The self-check compares the
tracer's copy of the buffer with its content at the function's return.

For compiled C, the number of stores per byte is the compiler's choice, so a byte written
twice is a prompt to read the code, not a defect by itself.

```sh
python3 tracers/sweep.py crypto_sign/ml-dsa-44 mupq/crypto_sign/hawk512
```

`sweep.py` builds the `test` binary of every implementation of the given signature schemes
and traces the first signing call. It appends one line per implementation to
`tracers/out/sweep.tsv` and keeps each trace in `tracers/out/logs/`. Without arguments it
takes one parameter set per signature family.

## The label tracker

### Labels

`common/crypto_declassify.h` defines five labels, each taking a pointer and a length:

| Label | Meaning |
|---|---|
| `crypto_abs_classify` | the memory holds an intermediate secret from here on (a seed, a nonce, a noise value); no output may receive it |
| `crypto_classify` | the memory holds secret data from here on, which a secret output may receive; on an intermediate secret, the call site says why the value is part of a secret output |
| `crypto_declassify` | the memory's content is public from here on; the call site says why |
| `crypto_public_output` | an output that is public (a public key, a signature, a ciphertext); it must only ever receive public data |
| `crypto_secret_output` | an output that is secret (a secret key, a shared secret); it may receive classified data, never an intermediate secret |

A level changes only through a label. Computation never lowers one: a result takes the
strictest level of its inputs.

| From | To | Label | Direction | Condition |
|---|---|---|---|---|
| public | classified | `crypto_classify` | raise | none |
| public | intermediate secret | `crypto_abs_classify` | raise | none |
| classified | intermediate secret | `crypto_abs_classify` | raise | none |
| intermediate secret | classified | `crypto_classify` | **lower** | the call site states why the value is part of a secret output |
| classified | public | `crypto_declassify` | **lower** | the call site states why the value is public |
| intermediate secret | public | `crypto_declassify` | **lower** | the call site states why the value is public |

The tracker checks two rules at every store of the traced call:

| Stored value | into a public output | into a secret output | elsewhere |
|---|---|---|---|
| public | allowed | allowed | allowed |
| classified | reported | allowed | allowed |
| intermediate secret | reported | reported | allowed |

A value that is packed into a secret output and used afterwards is bracketed:
`crypto_classify` before the packing, `crypto_abs_classify` after it.

The labels compile to nothing. With `PQM4_TRACE_LABELS` defined, each is a call to an empty
function in `common/crypto_declassify.c`, which the tracker watches.

### Running it

```sh
python3 tracers/labels.py crypto_sign/ml-dsa-44/m4fstack
```

`labels.py` builds the implementation's `test` binary with `PQM4_TRACE_LABELS`, keeps it in
`tracers/out/`, and rebuilds the normal binary. It then runs the kept binary under QEMU and
single-steps one call of the function that makes the first label call. `--function` names
another function and `--calls N` traces its first N calls.

Stepping runs at about ten thousand instructions per second, so one signing call takes
minutes. A binary needs one run.

The report lists each label call site with the number of bytes it named and how many of
them carried a label at that moment, and then every instruction that stored classified
data into a public output or an intermediate secret into a secret output, with the
function, the source line and the range of offsets.

After every load and store, the tracker compares the address it computed with the effect
of the instruction; the report counts these address checks and their failures, and names
every instruction with a memory operand that it does not model.

`--no-declassify` is a control run: `crypto_declassify` is ignored, so the report shows
everything derived from classified data that reaches an output. A `crypto_declassify` whose
removal changes nothing in that run is not exercised by the tracker.

`--no-lower` is the control run for intermediate secrets: `crypto_classify` does not lower
an intermediate secret, so the report shows everything derived from one that reaches a
secret output.

### How labels propagate

The tracker keeps one label per register and per byte of memory: none, classified or
intermediate secret. For each stepped instruction, every register it writes takes the
strictest label of the registers and memory bytes it reads; a store gives the stored bytes
the strictest label of the stored registers.

- Address registers do not pass their label on, so a table lookup at a secret index yields
  unlabeled data.
- The flags are one register: an instruction in an IT block also reads them.
- Branches are not followed: a value chosen by a branch on secret data carries no label.
- Interrupts are not modeled.
- The operands of each instruction come from the capstone disassembler.
- Only the code the traced call executes is checked.
- Only declared outputs are checked: memory that is not an output, such as the stack after
  the call returns, is not.
