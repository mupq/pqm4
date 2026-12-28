# Tracing output buffers under QEMU

- Use `writes.py` to count writes to each byte during a call, even in unannotated code.
- Use `labels.py` to check whether a store violates a declared output's secrecy policy.
- Use `sweep.py` to run the write tracer across signature implementations.
- **Read the report.** A warning alone does not change the exit status.

## Setup

- Follow the [tracer setup](../README.md#setup) for software requirements and build commands.
  Keep the same shell open at the pqm4 root so `$elf` points to the test binary.

## Running

### Trace the key generation and signing samplers

- Watch the first polynomial returned by each sampler. The first argument (`r0`) points
  to 256 signed 32-bit coefficients, or 1,024 bytes. The names `poly` and `y` label the reports.
- For other functions, give the ELF symbol and one `name=register:length` per buffer.
  The tracer reads each pointer at function entry and counts stores until return.
- The filters show the first ten tab-separated fields. Omit the pipes to see the full
  reports. Progress goes to standard error.

```bash
python3 tracers/writes.py "$elf" pqcrystals_dilithium_poly_uniform_eta poly=r0:1024 |
  grep '^RESULT' | cut -f1-10
python3 tracers/writes.py "$elf" poly_uniform_gamma1_stack y=r0:1024 |
  grep '^RESULT' | cut -f1-10
```

- Expect one write per byte in both sampler buffers.

```text
RESULT	1	poly	1024	passed	1024	0	1024	0	1
RESULT	1	y	1024	passed	1024	0	1024	0	1
```

- Read left to right — `RESULT`, call number, buffer name, size in bytes, self-check,
  byte stores, bytes never written, written once, written repeatedly, maximum writes per byte.
- A byte store counts one byte touched. The first sampler used 256 store instructions
  and the second used 128. Both wrote 1,024 bytes.
- `passed` means the tracer's reconstructed buffer matches memory at return. It says
  nothing about the distribution of the samples or whether the contents are public.

### Trace a signature

- Watch just the 2,420 signature bytes at the start of the signed message.

```bash
python3 tracers/writes.py "$elf" crypto_sign_ctx sig=r0:2420 | grep '^RESULT' | cut -f1-10
```

```text
RESULT	1	sig	2420	passed	7039	0	105	2315	4
```

- Of 2,420 bytes, 105 were written once and 2,315 repeatedly. In the full report,
  129 of those 2,315 only held bits present in the final byte. The other 2,186 held
  at least one bit absent from the final byte. Inspect the listed functions and offsets.
- With the deferred hint computation from `4f3dd6d` integrated into `classifying`, the
  same command produced the following result. Both samplers still wrote each byte once.

```text
RESULT	1	sig	2420	passed	7028	0	116	2304	4
```

- A rewrite can come from packing or a retry. Store counts alone cannot classify the data.
  Counts, addresses and elapsed times can vary with the build and execution path.
- Replace `sig=r0:2420` with `sig=r0:@r1-32` to probe the length in a separate run.
  The test signs a 32-byte message. Subtracting 32 from the returned length at the pointer
  passed in `r1` leaves the signature length. This assumes the runs repeat the same inputs.

### Check the labels on ML-KEM-512 key generation

- Public outputs accept only public data (P). Secret outputs also accept classified
  data (C). Neither accepts intermediate secrets (A).
- A label can lower A to C when a value belongs in the secret key. Declassification
  allows a value to become P. The tracker trusts both decisions.
- The tracker builds a test ELF with `PQM4_TRACE_LABELS`, copies it to `tracers/out/`,
  rebuilds the normal target and single-steps the saved ELF. Give it the implementation
  directory and the function to trace. Without `--function` it selects the first marker's caller.

```bash
kem=crypto_kem/ml-kem-512/m4fstack
python3 tracers/labels.py "$kem" --function crypto_kem_keypair
```

- Expect an 800-byte public key, a 1,632-byte secret key and these final lines.

```text
stores of classified data into a public output: 0 stores, 0 bytes, at 0 program counters
stores of an intermediate secret into a secret output: 0 stores, 0 bytes, at 0 program counters
```

- Check the output sizes and marker list before interpreting zeros. Each marker row counts
  calls, bytes named and bytes already labeled immediately before the call.
- Look for `0 failed` in the address checks. The tracker compares the bytes at each
  computed address with the corresponding instruction's effect.
- A warning groups stores by instruction address. Use the function, source line and output
  offsets to locate the write. A multi-byte store can account for several bytes.

### Check that the two rules trigger (optional)

- Repeat the same call with one kind of lowering disabled at a time. The warnings are
  intentional. The options change how the tracker handles markers.

```bash
python3 tracers/labels.py "$kem" --function crypto_kem_keypair --no-lower
python3 tracers/labels.py "$kem" --function crypto_kem_keypair --no-declassify
```

- `--no-lower` prevents `crypto_classify` from changing A to C. The secret vector stays
  at A when packed into the secret key. Expect this warning and function total.

```text
WARNING: stores of an intermediate secret into a secret output: 768 stores, 768 bytes, at 3 program counters
  bytes by function: poly_tobytes 768
```

- `--no-declassify` ignores `crypto_declassify`. The public key retains its input labels.
  The secret key also receives a copy of that public key and its hash. Expect these two
  warning summaries.

```text
WARNING: stores of classified data into a public output: 776 stores, 800 bytes, at 7 program counters
WARNING: stores of an intermediate secret into a secret output: 208 stores, 832 bytes, at 22 program counters
```

### Trace ML-DSA signing (optional)

- Select the signing function explicitly to include the labels on the key, randomness
  and signature. The sample call took about 14 minutes to single-step.

```bash
python3 tracers/labels.py crypto_sign/ml-dsa-44/m4fstack --function crypto_sign_signature_ctx
```

- Expect a 2,420-byte public output and no declared secret output. The run at `9640f5b`
  counted 7,039 bytes stored, matching that revision's write trace. All 2,818,137 address
  checks passed. Newer `m4fstack` code labels packed hint indices and row counts separately.

| Declassification site | Calls | Bytes named | Bytes already labeled |
|-----------------------|------:|------------:|----------------------:|
| Response polynomial   |    12 |      12,288 |                12,288 |
| Hint row              |     5 |       5,120 |                 5,120 |
| Commitment hash       |     1 |          32 |                    32 |

- The first two rows count unpacked polynomials across attempts. The hash was released
  once, after acceptance. The final lines apply to the releases the code declared.

```text
stores of classified data into a public output: 0 stores, 0 bytes, at 0 program counters
stores of an intermediate secret into a secret output: 0 stores, 0 bytes, at 0 program counters
```

### Compare signature implementations (optional)

- Build both ML-DSA-44 implementations and trace the first signing call in each.

```bash
python3 tracers/sweep.py crypto_sign/ml-dsa-44 | cut -f1,2,4-7
```

- Expect these rows in either order. The last two columns show the self-check and byte stores.

```text
crypto_sign/ml-dsa-44/m4f	ok	crypto_sign_ctx	2420	passed	4735
crypto_sign/ml-dsa-44/m4fstack	ok	crypto_sign_ctx	2420	passed	7039
```

- `ok` means the tracer produced a result. Inspect the self-check column and the full log.
- With no scheme arguments, the script uses its built-in list. `--jobs` defaults to 4
  workers and `--timeout` to 900 seconds per trace.

### Diagnose incomplete results

- **No GDB connection.** Check the QEMU machine and local TCP access. Use `--port` to
  change the default for writes (47123) or labels (47181). Sweeps start at 47200.
- **Missing function.** Check the symbol spelling with `arm-none-eabi-nm "$elf"`.
  A label trace also needs an implementation that calls the marker functions.
- **Incomplete trace.** Check for early stops, a failed self-check, undecoded stores,
  failed address checks or unmodeled instructions. An undecoded store only contributes
  bytes whose values changed, so repeated writes of the same value can go uncounted.
- **Scope.** Both tracers default to one call. `--calls N` selects more and `--top N`
  limits reported sites. `--max-stops` for writes and `--max-steps` for labels truncate
  the run. Use unrestricted runs for the comparisons above.
- **Limits.** The label tracker follows data on the executed path and checks declared
  outputs only. It omits address dependencies, implicit flows through branches and interrupts.
  A clean report cannot establish constant-time execution or memory erasure.

## Closing

### Locate the results

- Each tracer stops its QEMU process. Individual reports go to the terminal.
- `labels.py` keeps `tracers/out/labels_*_test.elf`. Each sweep appends rows to
  `tracers/out/sweep.tsv` and replaces the corresponding files in `tracers/out/logs/`.
  Save any logs you want to compare before repeating a sweep.

### Leave the Python environment

- If you activated the virtual environment, leave it after the last trace.

```bash
deactivate
```
