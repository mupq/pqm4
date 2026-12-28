# pqm4

> [!WARNING]
> **Deprecation Notice:** [pqm4 is no longer under active maintenance and we plan to archive it as read-only in or after January 2027](https://github.com/mupq/pqm4/issues/409).
> Please open any remaining pull requests by **30 November 2026**.
>
> For maintained implementations of standardized PQC that also cater to embedded use cases, you may want to consider the [PQ Code Package](https://github.com/pq-code-package), in particular [mlkem-native](https://github.com/pq-code-package/mlkem-native) and [mldsa-native](https://github.com/pq-code-package/mldsa-native).

Collection of post-quantum cryptographic algorithms for the ARM Cortex-M4

## Introduction
The **pqm4** library, benchmarking and testing framework started as a result of the 
[PQCRYPTO](https://pqcrypto.eu.org) project funded by the European Commission in the H2020 program. 
It currently contains implementations of post-quantum key-encapsulation mechanisms
and post-quantum signature schemes targeting the ARM Cortex-M4 family of microcontrollers.
The design goals of the library are to offer
* automated functional testing on a widely available development board;
* automated generation of test vectors and comparison against output
  of a reference implementation running host-side (i.e., on the computer the
  development board is connected to);
* automated benchmarking for speed, stack usage, and code-size;
* automated profiling of cycles spent in symmetric primitives (SHA-2, SHA-3, AES);
* integration of clean implementations from [PQClean](https://github.com/PQClean/PQClean); and
* easy integration of new schemes and implementations into the framework.

## Scope of pqm4

The master branch of **pqm4** contains schemes that are
- standardized by NIST in [FIPS203](https://csrc.nist.gov/pubs/fips/203/final), [FIPS204](https://csrc.nist.gov/pubs/fips/204/final), or [FIPS205](https://csrc.nist.gov/pubs/fips/205/final),
- selected for standardization by NIST [in 2022](https://csrc.nist.gov/Projects/post-quantum-cryptography/selected-algorithms-2022) or [in 2025](https://csrc.nist.gov/news/2025/hqc-announced-as-a-4th-round-selection),
- part of the [4th round of the NIST PQC standardization process](https://csrc.nist.gov/Projects/post-quantum-cryptography/round-4-submissions),
- part of the [first](https://csrc.nist.gov/projects/pqc-dig-sig/round-1-additional-signatures) or [second](https://csrc.nist.gov/projects/pqc-dig-sig/round-2-additional-signatures) round of additional signatures of the NIST PQC standardization process,
- selected in the [KpqC competition](https://www.kpqc.or.kr/contents/03_exhibit/sub_03.html).

Implementations for previous NIST PQC rounds are available here:
- Signature Round 1: https://github.com/mupq/pqm4/releases/tag/SignatureRound1
- Round 3: https://github.com/mupq/pqm4/releases/tag/Round3
- Round 2: https://github.com/mupq/pqm4/releases/tag/Round2
- Round 1: https://github.com/mupq/pqm4/releases/tag/Round1

## Changes
- Since Round 4:
  - SLH-DSA (FIPS 205) is included through [mupq](https://github.com/mupq/mupq); SPHINCS+ is no longer built.
  - Reproduced benchmark results are in [results/](results/).
  - `--itm` on the `stm32f4discovery`: output over the ST-LINK, no USB-TTL converter.
  - `BAUD` and `MUPQ_BAUD` set the UART baud rate.
  - `MUPQ_OPENOCD_SERIAL` selects one of several ST-LINK adapters.
- Round 4 and Round 1 of additional signatures:
  - Nucleo-L4R5ZI became the default board for measurements,
  - the console output was overhauled.
- Rounds 2 and 3: see [CHANGES.md](CHANGES.md).

## Implementations in pqm4

For most of the schemes there are multiple implementations. 
The naming scheme for these implementations is as follows:
* `clean`: clean reference implementation from [PQClean](https://github.com/PQClean/PQClean),
* `ref`: the reference implementation submitted to NIST,
* `opt`: an optimized implementation in plain C (e.g., the optimized implementation submitted to NIST),
* `m4`: an implementation with Cortex-M4 specific optimizations (typically in assembly),
* `m4f`: an implementation with Cortex-M4F specific optimizations (typically assembly using floating-point registers),
* `m4speed`, `m4stack`: Cortex-M4 implementations optimized for speed and for stack usage, respectively,
* `m4fspeed`, `m4fstack`: the same two variants for the Cortex-M4F,
* `m4opt`: a Cortex-M4 implementation that combines the speed and the stack optimizations (CROSS),
* `mem_opt`: a memory-optimized implementation in plain C (AIMer).

## Setup/Installation
Supported boards, the toolchain and the tools to install, the wiring of the
`stm32f4discovery`, and how to obtain and build **pqm4** are described in
[docs/setup.md](docs/setup.md).

## API documentation
The **pqm4** library uses the NIST/SUPERCOP/[PQClean
API](https://github.com/PQClean/PQClean). It is mandated for all included
schemes.

KEMs need to define `CRYPTO_SECRETKEYBYTES`, `CRYPTO_PUBLICKEYBYTES`, `CRYPTO_BYTES`, and `CRYPTO_CIPHERTEXTBYTES` and implement 
```c
int crypto_kem_keypair(unsigned char *pk, unsigned char *sk);
int crypto_kem_enc(unsigned char *ct, unsigned char *ss, const unsigned char *pk);
int crypto_kem_dec(unsigned char *ss, const unsigned char *ct, const unsigned char *sk);
```

Signature schemes need to define `CRYPTO_SECRETKEYBYTES`, `CRYPTO_PUBLICKEYBYTES`, and `CRYPTO_BYTES` and implement
```c
int crypto_sign_keypair(unsigned char *pk, unsigned char *sk);
int crypto_sign(unsigned char *sm, size_t *smlen, 
                const unsigned char *msg, size_t len,
                const unsigned char *sk);
int crypto_sign_open(unsigned char *m, size_t *mlen,
                     const unsigned char *sm, size_t smlen,
                     const unsigned char *pk);
```


## Running tests and benchmarks

### Scripts
The **pqm4** framework automates testing and benchmarking for all schemes using Python3 scripts:
- `python3 test.py`: flashes all test binaries to the boards and checks that no errors occur.
- `python3 testvectors.py`: flashes all testvector binaries to the boards and writes the
  testvectors to `testvectors/`. Additionally, it executes the reference implementations on
  your host machine. Afterwards, it checks the testvectors of different implementations of
  the same scheme for consistency.
- `python3 benchmarks.py`: flashes the stack, speed and hashing binaries, measures the code
  size, and writes the results to `benchmarks/stack/`, `benchmarks/speed/`,
  `benchmarks/hashing/` and `benchmarks/size/`. You may want to execute this several times
  for certain schemes for which the execution time varies significantly.
- `python3 build_everything.py`: builds the target binaries without a connected board.
- `python3 convert_benchmarks.py md` or `python3 convert_benchmarks.py csv`: converts the
  results in `benchmarks/` to a markdown table or to csv.
- Without a board: `-p mps2-an386` runs the binaries in QEMU, e.g.,
  `python3 test.py -p mps2-an386 ml-kem-768`. Tests, testvectors, stack usage and code size
  can be obtained this way; cycle counts from QEMU are meaningless, so pass `--nospeed` and
  `--nohashing` to `benchmarks.py`.

### Options
`test.py`, `testvectors.py`, `benchmarks.py` and `build_everything.py` take the same options;
`convert_benchmarks.py` takes only `md` or `csv`.
- Platform and port:
  - `--platform <platformname>` or `-p <platformname>`: Sets the target platform, one of the
    following (described in [docs/setup.md](docs/setup.md)):
    - `stm32f4discovery` (default of the scripts),
    - `nucleo-l4r5zi` (default board for measurements),
    - `nucleo-l476rg`,
    - `cw308t-stm32f3`,
    - `cw308t-stm32f415`,
    - `mps2-an386` (QEMU).
  - `--uart <path>` or `-u <path>`: Sets the serial port of the board (default `/dev/ttyUSB0`).
  - `--itm`: Read the output over ITM/SWO with OpenOCD instead of the UART (`stm32f4discovery` only).
- Build:
  - `--opt {speed,size,debug}` or `-o {speed,size,debug}`: Sets optimization flags for compilation (default `speed`).
    When switching away from `size` or `debug`, run `make clean` to clear retained flags.
    Save your results first, as this deletes `benchmarks/` and `testvectors/`.
  - `--lto` or `-l`: Use link-time optimization during compilation.
  - `--no-aio`: Compile the source files of an implementation separately instead of as one translation unit.
- Benchmarks:
  - `--iterations <n>` or `-i <n>`: Sets the number of iterations for benchmarks (default 1); `test.py` always runs 30.
  - `--nostack`, `--nospeed`, `--nohashing`, `--nosize`: each skips one of the four measurements of `benchmarks.py`.
- Selection:
  - A list of schemes includes only these, e.g., `python3 test.py ml-kem-768 slh-dsa-shake-128f`.
  - `--exclude` with a list of schemes excludes these, e.g., `python3 test.py --exclude bikel1`.

### Binaries
The build system compiles six binaries for each implementation:
- `test`: tests if the scheme works as expected. For KEMs this tests if Alice and Bob derive
  the same shared key and for signature schemes it tests if a generated signature can be
  verified correctly. Several failure cases are also checked, see
  [mupq/crypto_kem/test.c](https://github.com/mupq/mupq/blob/master/crypto_kem/test.c) and
  [mupq/crypto_sign/test.c](https://github.com/mupq/mupq/blob/master/crypto_sign/test.c) for details.
- `speed`: measures the runtime of `crypto_kem_keypair`, `crypto_kem_enc`, and
  `crypto_kem_dec` for KEMs and `crypto_sign_keypair`, `crypto_sign`, and `crypto_sign_open`
  for signatures. See
  [mupq/crypto_kem/speed.c](https://github.com/mupq/mupq/blob/master/crypto_kem/speed.c) and
  [mupq/crypto_sign/speed.c](https://github.com/mupq/mupq/blob/master/crypto_sign/speed.c).
- `hashing`: measures the cycles spent in SHA-2, SHA-3, and AES of the same functions. See
  [mupq/crypto_kem/hashing.c](https://github.com/mupq/mupq/blob/master/crypto_kem/hashing.c) and
  [mupq/crypto_sign/hashing.c](https://github.com/mupq/mupq/blob/master/crypto_sign/hashing.c).
- `stack`: measures the stack consumption of each of the procedures involved. The memory
  allocated outside of the procedures (e.g., public keys, private keys, ciphertexts,
  signatures) is not included. See
  [mupq/crypto_kem/stack.c](https://github.com/mupq/mupq/blob/master/crypto_kem/stack.c) and
  [mupq/crypto_sign/stack.c](https://github.com/mupq/mupq/blob/master/crypto_sign/stack.c).
- `testvectors`: uses a deterministic random number generator to generate testvectors for
  the implementation. These can be used to cross-check different implementations of the same
  scheme. See
  [mupq/crypto_kem/testvectors.c](https://github.com/mupq/mupq/blob/master/crypto_kem/testvectors.c) and
  [mupq/crypto_sign/testvectors.c](https://github.com/mupq/mupq/blob/master/crypto_sign/testvectors.c).
- `testvectors` on the host: uses the same deterministic random number generator to create
  the testvectors on your host. See
  [mupq/crypto_kem/testvectors-host.c](https://github.com/mupq/mupq/blob/master/crypto_kem/testvectors-host.c) and
  [mupq/crypto_sign/testvectors-host.c](https://github.com/mupq/mupq/blob/master/crypto_sign/testvectors-host.c).
- Paths, for the `m4fspeed` implementation of [ML-KEM-768](https://pq-crystals.org/kyber/):
  - `bin/crypto_kem_ml-kem-768_m4fspeed_test.bin`, and likewise for `speed`, `hashing`,
    `stack` and `testvectors`;
  - `bin-host/crypto_kem_ml-kem-768_m4fspeed_testvectors` for the host;
  - an `elf` file for each binary is generated in the `elf/` folder if desired.

### Running a binary by hand
- On a board: the `elf` files or binaries can be flashed using an appropriate tool. For
  example, the `stm32f4discovery` platform uses `st-flash`, e.g.,
  `st-flash write bin/crypto_kem_ml-kem-768_m4fspeed_test.bin 0x8000000`. To receive the
  output, run `python3 hostside/host_unidirectional.py`.
- On QEMU: if you target the `mps2-an386` platform, you can also run the `elf` file using
  the QEMU ARM emulator:
  ```
  qemu-system-arm -M mps2-an386 -nographic -semihosting -kernel elf/crypto_kem_ml-kem-512_m4fspeed_test.elf
  ```
  The emulator should exit automatically when the test / benchmark completes. If
  you run into an error, you can exit QEMU pressing CTRL+A and then X.

### Tracing output buffers in QEMU
- Use `writes.py` to inspect repeated writes and temporary values, and `labels.py` to
  flag writes that violate an output buffer's secrecy policy. See the
  [tracer guide](tracers/README.md) for setup, example commands and expected output.

## Benchmarks
- Results:
  - [results/](results/): reproduced results, one folder per type (`speed`, `stack`,
    `hashing`, `size`). `summary.md` holds the reproduced rows, `legacy.md` the matching
    tables of `benchmarks.md`, one page per scheme family the conditions and the commands.
  - [benchmarks.md](benchmarks.md), [benchmarks.csv](benchmarks.csv): rows from different
    commits and toolchain versions; conditions not recorded per row.
  - `python3 results/build.py results/runs results` regenerates the pages under `results/`.
- Conditions, unless a page states otherwise:
  - Build: `benchmarks.py` defaults, i.e., `-O3`, one translation unit per implementation,
    no link-time optimization.
  - Clock: low enough that the flash needs no wait state (20 MHz on the `nucleo-l4r5zi`).
  - Executions: 100; fewer for slow schemes, given in parentheses.
  - Reported: minimum, maximum and average cycle counts.
- Code size:
  - Counts the code of the scheme implementation only; hashing and the C library are excluded.
  - Measured with `arm-none-eabi-size`; `.text`, `.data` and `.bss` are listed separately.

## Adding new schemes and implementations
How to add a scheme or an implementation, the tests it has to pass, the link flags
and their reasons, and the hashing and AES functions it can use are described in
[docs/adding.md](docs/adding.md).

## Bibliography

When referring to this framework in academic literature, please consider using the following bibTeX excerpt:

```
@misc{PQM4,
  title = {{PQM4}: Post-quantum crypto library for the {ARM} {Cortex-M4}},
  author = {Matthias J. Kannwischer and Richard Petri and Joost Rijneveld and Peter Schwabe and Ko Stoffelen},
  note = {\url{https://github.com/mupq/pqm4}}
}
```

**Please note** however, that pqm4 does not author the implementations that
are included in pqm4.  Most of the implementations that are included in the
collection originate from original research projects.  Moreover, many
implementations have been swapped out over the years.  When comparing or
improving implementations, please consider not only pqm4, but also cite
the publication corresponding to the implementation.

Sometimes it might not be entirely clear which paper to cite.  Feel free to
open an issue such that we can help you find it.

## License
Different parts of **pqm4** have different licenses. 
Each subdirectory containing implementations contains a LICENSE or COPYING file stating 
under what license that specific implementation is released. 
The files in common contain licensing information at the top of the file (and 
are currently either public domain or MIT). 
Clarifying the licenses of the files in common is work in progress.

All other code in this repository is dual-licensed under [Apache-2.0](https://www.apache.org/licenses/LICENSE-2.0) and under the conditions of [CC0](https://creativecommons.org/publicdomain/zero/1.0/).

