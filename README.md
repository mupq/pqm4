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
The testing and benchmarking framework of **pqm4** targets several development
boards, all featuring an ARM Cortex-M4 chip:

* `nucleo-l4r5zi` (default board for measurements): The [NUCLEO-L4R5ZI board](https://www.st.com/en/evaluation-tools/nucleo-l4r5zi.html)
  featuring 2MB of Flash and 640KB of RAM. This board does not require a
  separate USB serial interface converter.
* `stm32f4discovery`: The [STM32F4 Discovery board](https://www.st.com/en/evaluation-tools/stm32f4discovery.html)
  featuring 1MB of Flash, and 192KB of RAM. The output is read either through a
  USB-TTL converter on USART2 (with a 2-pin dupont / jumper cable), or over the
  on-board ST-LINK with `--itm`, which needs the mini-USB cable only.
* `nucleo-l476rg`: The [NUCLEO-L476RG board](https://www.st.com/en/evaluation-tools/nucleo-l476rg.html)
  featuring 1MB of Flash and 128KB of RAM. This board does not require a
  separate USB serial interface converter.
* `cw308t-stm32f3`: The ChipWhisperer [CW308-STM32F3 target board](https://rtfm.newae.com/Targets/UFO%20Targets/CW308T-STM32F/)
  (in the F3 configuration) featuring 256KB of Flash and 40KB of RAM.
* `cw308t-stm32f415`: The ChipWhisperer CW308 target board with an STM32F415RGT6,
  featuring 1MB of Flash and 192KB of RAM (128KB main RAM and 64KB CCM).
* `mps2-an386`: The ARM MPS2(+) FPGA prototyping board when used with the
  ARM-Cortex M4 bitstream (see [ARM AN386](https://developer.arm.com/documentation/dai0386/c))
  featuring two 4MB RAM blocks, one used in lieu of Flash one as RAM. This board
  can also be simulated with the QEMU 5.2 simulator (the cycle counts are,
  however, meaningless in this case).

### Installing the ARM toolchain
The **pqm4** build system assumes that you have the [arm-none-eabi toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
toolchain installed. All benchmarks are performed using this toolchain.
The CI builds with Arm GNU Toolchain 15.3.Rel1.
On most Linux systems, the correct toolchain gets installed when you install the `arm-none-eabi-gcc` (or `gcc-arm-none-eabi`) package.  
On some Linux distributions, you will also have to explicitly install `libnewlib-arm-none-eabi` .

### Installing stlink
To flash binaries onto most development boards, **pqm4** is using [stlink](https://github.com/texane/stlink). 
Depending on your operating system, stlink may be available in your package manager -- if not, please
refer to the stlink Github page for instructions on how to [compile it from source](https://github.com/texane/stlink/blob/master/doc/compiling.md) 
(in that case, be careful to use libusb-1.0.0-dev, not libusb-0.1).

### Installing OpenOCD
For the `nucleo-l4r5zi` board, and for `--itm` on the `stm32f4discovery`, [OpenOCD](http://openocd.org) (tested with version 0.12) is used for flashing binaries.
Depending on your operating system, OpenOCD may be available in your package manager -- if not, please
refer to the OpenOCD README for instructions on how to [compile it from source](http://openocd.org/doc-release/README).

### Python3
The benchmarking scripts used in **pqm4** require Python >= 3.8.

### Installing pyserial
The host-side Python code for most platforms requires the [pyserial](https://github.com/pyserial/pyserial) module.
Your package repository might offer `python3-serial` (Debian, Ubuntu) or `python-pyserial` (Arch) or `python3-pyserial` (Fedora, openSUSE) or `pyserial` (Slack, CentOS, Gentoo) or `py3-pyserial` (Alpine) directly.
Alternatively, this can be easily installed from PyPA by calling `pip3 install -r requirements.txt`.
If you do not have `pip3` installed yet, you can typically find it as `python3-pip` (Debian, Ubuntu) or `python-pip` (Arch) using your package manager.

### Installing ChipWhisperer
The host-side Python code for the `cw308t-stm32f3` and `cw308t-stm32f415` boards requires the [chipwhisperer](https://chipwhisperer.readthedocs.io/en/latest/installing.html#install-repo-pypi) module.
If you don't target these boards, you can skip the installation.

### Installing QEMU >=5.2
The `mps2-an386` platform is simulated with the [QEMU](https://www.qemu.org/)
ARM system emulator. You'll need at least the version 5.2.
If you don't target this platform, you can skip the installation.

### Connecting the STM32F4 Discovery board to the host
Connect the board to your host machine using the mini-USB port. 
This provides it with power, and allows you to flash binaries onto the board. 
It should show up in `lsusb` as `STMicroelectronics ST-LINK/V2`.

If you are using a UART-USB connector that has a PL2303 chip on board (which appears to be the most common), 
the driver should be loaded in your kernel by default. If it is not, it is typically called `pl2303`. 
On macOS, you will still need to [install it](http://www.prolific.com.tw/US/ShowProduct.aspx?p_id=229&pcid=41) (and reboot). 
When you plug in the device, it should show up as `Prolific Technology, Inc. PL2303 Serial Port` when you type `lsusb`.

Using dupont / jumper cables, connect the `TX`/`TXD` pin of the USB connector to the `PA3` pin on the board, and connect `RX`/`RXD` to `PA2`. 
Depending on your setup, you may also want to connect the `GND` pins.

Without a USB-TTL converter, pass `--itm` to the scripts, e.g.,
`python3 test.py -p stm32f4discovery --itm ml-kem-768`. The firmware is then built
with `SERIAL_ITM=1` and sends its output over ITM stimulus port 0 (SWO, 2 MHz),
which [OpenOCD](http://openocd.org) captures through the ST-LINK.

### Downloading pqm4 and libopencm3
Finally, obtain the **pqm4** library and the submodules:
```
git clone --recursive https://github.com/mupq/pqm4.git
```

Now you may pick your platform and compile the code (adapt the `PLATFORM`
variable to your chosen platform and the number of threads in `-j4` to your PC accordingly):
```
make -j4 PLATFORM=stm32f4discovery
```

On the `stm32f4discovery`, `STACK_IN_CCM=1` places the stack in the 64 KiB CCM
instead of the main RAM, e.g., `make -j4 PLATFORM=stm32f4discovery STACK_IN_CCM=1`.
Implementations whose stack exceeds the CCM will fault.

On the libopencm3 platforms, `BAUD` sets the UART baud rate (default 38400), e.g.,
`make -j4 PLATFORM=nucleo-l4r5zi BAUD=115200`. Like `PLATFORM`, the value is kept until
`make clean`. The host scripts read at the rate in
the environment variable `MUPQ_BAUD`, which must match. The scripts build through `make`,
which takes `BAUD` from the environment as well:
```
export BAUD=115200
export MUPQ_BAUD=115200
python3 test.py -p nucleo-l4r5zi -u /dev/ttyACM0 ml-kem-768
```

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
The build system compiles six binaries for each implementation which can be used to test and benchmark the schemes. For example, for the `m4fspeed` implementation of [ML-KEM-768](https://pq-crystals.org/kyber/) the following binaries are assembled: 
 - `bin/crypto_kem_ml-kem-768_m4fspeed_test.bin` tests if the scheme works as expected. For KEMs this tests if Alice and Bob derive the same shared key and for signature schemes it tests if a generated signature can be verified correctly. Several failure cases are also checked, see [mupq/crypto_kem/test.c](https://github.com/mupq/mupq/blob/master/crypto_kem/test.c) and [mupq/crypto_sign/test.c](https://github.com/mupq/mupq/blob/master/crypto_sign/test.c) for details.
 - `bin/crypto_kem_ml-kem-768_m4fspeed_speed.bin` measures the runtime of `crypto_kem_keypair`, `crypto_kem_enc`, and `crypto_kem_dec` for KEMs and `crypto_sign_keypair`, `crypto_sign`, and `crypto_sign_open` for signatures. See [mupq/crypto_kem/speed.c](https://github.com/mupq/mupq/blob/master/crypto_kem/speed.c) and [mupq/crypto_sign/speed.c](https://github.com/mupq/mupq/blob/master/crypto_sign/speed.c).
 - `bin/crypto_kem_ml-kem-768_m4fspeed_hashing.bin` measures the cycles spent in SHA-2, SHA-3, and AES of `crypto_kem_keypair`, `crypto_kem_enc`, and `crypto_kem_dec` for KEMs and `crypto_sign_keypair`, `crypto_sign`, and `crypto_sign_open` for signatures. See [mupq/crypto_kem/hashing.c](https://github.com/mupq/mupq/blob/master/crypto_kem/hashing.c) and [mupq/crypto_sign/hashing.c](https://github.com/mupq/mupq/blob/master/crypto_sign/hashing.c).
 - `bin/crypto_kem_ml-kem-768_m4fspeed_stack.bin` measures the stack consumption of each of the procedures involved. The memory allocated outside of the procedures (e.g., public keys, private keys, ciphertexts, signatures) is not included. See [mupq/crypto_kem/stack.c](https://github.com/mupq/mupq/blob/master/crypto_kem/stack.c) and [mupq/crypto_sign/stack.c](https://github.com/mupq/mupq/blob/master/crypto_sign/stack.c).
 - `bin/crypto_kem_ml-kem-768_m4fspeed_testvectors.bin` uses a deterministic random number generator to generate testvectors for the implementation. These can be used to cross-check different implemenatations of the same scheme. See [mupq/crypto_kem/testvectors.c](https://github.com/mupq/mupq/blob/master/crypto_kem/testvectors.c) and [mupq/crypto_sign/testvectors.c](https://github.com/mupq/mupq/blob/master/crypto_sign/testvectors.c).
- `bin-host/crypto_kem_ml-kem-768_m4fspeed_testvectors` uses the same deterministic random number generator to create the testvectors on your host. See [mupq/crypto_kem/testvectors-host.c](https://github.com/mupq/mupq/blob/master/crypto_kem/testvectors-host.c) and [mupq/crypto_sign/testvectors-host.c](https://github.com/mupq/mupq/blob/master/crypto_sign/testvectors-host.c).
- An `elf` file for each binary is generated in the `elf/` folder if desired.

The `elf` files or binaries can be flashed to your board using an appropriate
tool. For example, the `stm32f4discovery` platform uses `st-flash`, e.g., `st-flash write bin/crypto_kem_ml-kem-768_m4fspeed_test.bin 0x8000000`. To receive the output, run `python3 hostside/host_unidirectional.py`. 

If you target the `mps2-an386` platform, you can also run the `elf` file using
the QEMU ARM emulator:
```
qemu-system-arm -M mps2-an386 -nographic -semihosting -kernel elf/crypto_kem_ml-kem-512_m4fspeed_test.elf
```
The emulator should exit automatically when the test / benchmark completes. If
you run into an error, you can exit QEMU pressing CTRL+A and then X.

The **pqm4** framework automates testing and benchmarking for all schemes using Python3 scripts: 
- `python3 test.py`: flashes all test binaries to the boards and checks that no errors occur. 
- `python3 testvectors.py`: flashes all testvector binaries to the boards and writes the testvectors to `testvectors/`. Additionally, it executes the reference implementations on your host machine. Afterwards, it checks the testvectors of different implementations of the same scheme for consistency. 
- `python3 benchmarks.py`: flashes the stack, speed and hashing binaries, measures the code size, and writes the results to `benchmarks/stack/`, `benchmarks/speed/`, `benchmarks/hashing/` and `benchmarks/size/`. `--nostack`, `--nospeed`, `--nohashing` and `--nosize` each skip one of the four. You may want to execute this several times for certain schemes for which the execution time varies significantly.

The scripts take a number of command line arguments, which you'll need to adapt:
- `--platform <platformname>` or `-p <platformname>`: Sets the target platform (default `stm32f4discovery`).
- `--opt {speed,size,debug}` or `-o {speed,size,debug}`: Sets optimization flags for compilation (default `speed`).
- `--lto` or `-l`: Use link-time optimization during compilation.
- `--no-aio`: Compile the source files of an implementation separately instead of as one translation unit.
- `--itm`: Read the output over ITM/SWO with OpenOCD instead of the UART (`stm32f4discovery` only).
- `--uart <path>` or `-u <path>`: Sets the serial port of the board (default `/dev/ttyUSB0`).
- `--iterations <n>` or `-i <n>`: Sets the number of iterations for benchmarks (default 1).

If you change any of these values, you'll need to run `make clean` (the build
system will remind you).

In case you don't want to include all schemes, pass a list of schemes you want to include to any of the scripts, e.g., `python3 test.py ml-kem-768 slh-dsa-shake-128f`. 
In case you want to exclude certain schemes pass `--exclude`, e.g., `python3 test.py --exclude bikel1`.

The benchmark results (in `benchmarks/`) created by 
`python3 benchmarks.py` can be automatically converted to a markdown table using `python3 convert_benchmarks.py md` or to csv using `python3 convert_benchmarks.py csv`.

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
The **pqm4** build system is designed to make it very easy to add new schemes
and implementations, if these implementations follow the NIST/SUPERCOP/PQClean API.

In case you want to contribute a reference implementation, please open a pull request to [PQClean](https://github.com/PQClean/PQClean).
In case you want to contribute an optimized C implementation, please open a pull request to [mupq](https://github.com/mupq/mupq).
In case you want to add an implementation optimized for the Cortex-M4, please open a pull request here.

In the following we consider the example of adding an M4-optimized implementation
of [NewHope-512-CPA-KEM](https://newhopecrypto.org) to **pqm4**:

1. Create a subdirectory for the new scheme under `crypto_kem/`; in the following we assume that this subdirectory is called `newhope512cpa`.
1. Create a subdirectory `m4` under `crypto_kem/newhope512cpa/`.
1. Copy all files of the implementation into this new subdirectory `crypto_kem/newhope512cpa/m4/`,
   except for the file implementing the `randombytes` function (typically `PQCgenKAT_kem.c`).
1. Tell the build and the scripts where the implementation does not fit. The two lists are
   independent; relating them is work in progress:
   - `skiplist.py`: an entry with the scheme, the implementation and its estimated memory
     use in bytes (`estmemory`). The scripts (`test.py`, `testvectors.py`, `benchmarks.py`,
     `build_everything.py`) skip it on every platform with less RAM.
   - `EXCLUDED_SCHEMES` in `mk/<platform>.mk`: a pattern for each platform on which the
     implementation does not link. It applies to `make PLATFORM=…` (and to CI) only; the
     scripts do not read it.

The procedure for adding a signature scheme is the same, except that it starts with creating a
new subdirectory under `crypto_sign/`.

### Tests a new implementation has to pass
- Signing in place (`sm == m`), signature schemes, `test` binary:
  - Check: `crypto_sign` writes into the message buffer; the result is opened there and compared.
  - Failure: `ERROR Signature signed in place (sm == m) did not verify correctly!`
  - Fix: `memmove` where the buffers may overlap; `memcpy` requires that they do not.

### Link flags and their reasons
- `-ffreestanding`: `memset`, `memcpy` and `memmove` stay calls.
  - Effect: implies `-fno-builtin`; GCC neither inlines nor removes these calls.
  - Reason: a `memset` that clears a secret is kept; as a built-in, GCC may remove it
    ([#403](https://github.com/mupq/pqm4/pull/403)).
  - Inlining wanted: write `__builtin_memcpy` or `__builtin_memset`; never to clear a secret.
  - Not with `--no-aio`: objects are compiled without the flag; built-ins are enabled.
- `-Wl,--wrap=_sbrk`, `--wrap=_write` and the other `--wrap` flags: system calls come from the HAL.
  - Effect: `_sbrk`, `_close`, `_isatty`, `_kill`, `_lseek`, `_read`, `_write`, `_fstat`,
    `_getpid` link to the `__wrap_` versions in `common/hal-opencm3.c` and `common/hal-mps2.c`.
  - Reason: no operating system; the HAL provides the heap (`_sbrk`) and stubs for the rest.

### Using optimized FIPS202 (Keccak, SHA3, SHAKE)
   Many schemes submitted to NIST use SHA-3, SHAKE or cSHAKE for hashing. 
   This is why **pqm4** comes with highly optimized Keccak code that is accessible
   from all KEM and signature implementations. 
   Functions from the FIPS202 standard are defined in `mupq/common/fips202.h` as follows:

   ```c
  void shake128_absorb(shake128ctx *state, const uint8_t *input, size_t inlen);
  void shake128_squeezeblocks(uint8_t *output, size_t nblocks, shake128ctx *state);
  void shake128(uint8_t *output, size_t outlen, const uint8_t *input, size_t inlen);

  void shake128_inc_init(shake128incctx *state);
  void shake128_inc_absorb(shake128incctx *state, const uint8_t *input, size_t inlen);
  void shake128_inc_finalize(shake128incctx *state);
  void shake128_inc_squeeze(uint8_t *output, size_t outlen, shake128incctx *state);

  void shake256_absorb(shake256ctx *state, const uint8_t *input, size_t inlen);
  void shake256_squeezeblocks(uint8_t *output, size_t nblocks, shake256ctx *state);
  void shake256(uint8_t *output, size_t outlen, const uint8_t *input, size_t inlen);

  void shake256_inc_init(shake256incctx *state);
  void shake256_inc_absorb(shake256incctx *state, const uint8_t *input, size_t inlen);
  void shake256_inc_finalize(shake256incctx *state);
  void shake256_inc_squeeze(uint8_t *output, size_t outlen, shake256incctx *state);

  void sha3_256_inc_init(sha3_256incctx *state);
  void sha3_256_inc_absorb(sha3_256incctx *state, const uint8_t *input, size_t inlen);
  void sha3_256_inc_finalize(uint8_t *output, sha3_256incctx *state);

  void sha3_256(uint8_t *output, const uint8_t *input, size_t inlen);

  void sha3_512_inc_init(sha3_512incctx *state);
  void sha3_512_inc_absorb(sha3_512incctx *state, const uint8_t *input, size_t inlen);
  void sha3_512_inc_finalize(uint8_t *output, sha3_512incctx *state);

  void sha3_512(uint8_t *output, const uint8_t *input, size_t inlen);
   ```

  Functions from the related publication SP 800-185 (cSHAKE) are defined in `mupq/common/sp800-185.h`:

  ```c
  void cshake128_inc_init(shake128incctx *state, const uint8_t *name, size_t namelen, const uint8_t *cstm, size_t cstmlen);
  void cshake128_inc_absorb(shake128incctx *state, const uint8_t *input, size_t inlen);
  void cshake128_inc_finalize(shake128incctx *state);
  void cshake128_inc_squeeze(uint8_t *output, size_t outlen, shake128incctx *state);

  void cshake128(uint8_t *output, size_t outlen, const uint8_t *name, size_t namelen, const uint8_t *cstm, size_t cstmlen, const uint8_t *input, size_t inlen);

  void cshake256_inc_init(shake256incctx *state, const uint8_t *name, size_t namelen, const uint8_t *cstm, size_t cstmlen);
  void cshake256_inc_absorb(shake256incctx *state, const uint8_t *input, size_t inlen);
  void cshake256_inc_finalize(shake256incctx *state);
  void cshake256_inc_squeeze(uint8_t *output, size_t outlen, shake256incctx *state);

  void cshake256(uint8_t *output, size_t outlen, const uint8_t *name, size_t namelen, const uint8_t* cstm, size_t cstmlen, const uint8_t *input, size_t inlen);
  ```

   Implementations that want to make use of these optimized routines simply include 
   `fips202.h` (or `sp800-185.h`). The API for `sha3_256` and `sha3_512` follows the 
   [SUPERCOP hash API](https://bench.cr.yp.to/call-hash.html).
   The API for `shake128` and `shake256` is very similar, except that it supports variable-length output.
   The SHAKE functions are also accessible via the absorb-squeezeblocks functions, which offer incremental
   output generation (but not incremental input handling).
   The variants with `_inc_` offer both incremental input handling and output generation.

   The headers declare more than is listed in this and the next two sections: `sha3_384`,
   the `cshake*_simple` functions, `*_ctx_release` for every context and `*_ctx_clone` for
   the hash contexts.

### Using optimized SHA-2

  Some schemes submitted to NIST use SHA-224, SHA-256, SHA-384, or SHA-512 for hashing.
  We've experimented with assembly-optimized SHA-512, but found that the speed-up
  achievable with this compared to the C implementation from
  [SUPERCOP](https://bench.cr.yp.to/) is negligible
  when compiled using `arm-none-eabi-gcc-8.3.0`.
  For older compiler versions (e.g. `5.4.1`) hand-optimized assembly implementations
  were significantly faster.
  We've therefore decided to only include a C version of the SHA-2 variants.
  The available functions are:
   ```c
  void sha224_inc_init(sha224ctx *state);
  void sha224_inc_blocks(sha224ctx *state, const uint8_t *in, size_t inblocks);
  void sha224_inc_finalize(uint8_t *out, sha224ctx *state, const uint8_t *in, size_t inlen);
  void sha224(uint8_t *out, const uint8_t *in, size_t inlen);

  void sha256_inc_init(sha256ctx *state);
  void sha256_inc_blocks(sha256ctx *state, const uint8_t *in, size_t inblocks);
  void sha256_inc_finalize(uint8_t *out, sha256ctx *state, const uint8_t *in, size_t inlen);
  void sha256(uint8_t *out, const uint8_t *in, size_t inlen);

  void sha384_inc_init(sha384ctx *state);
  void sha384_inc_blocks(sha384ctx *state, const uint8_t *in, size_t inblocks);
  void sha384_inc_finalize(uint8_t *out, sha384ctx *state, const uint8_t *in, size_t inlen);
  void sha384(uint8_t *out, const uint8_t *in, size_t inlen);

  void sha512_inc_init(sha512ctx *state);
  void sha512_inc_blocks(sha512ctx *state, const uint8_t *in, size_t inblocks);
  void sha512_inc_finalize(uint8_t *out, sha512ctx *state, const uint8_t *in, size_t inlen);
  void sha512(uint8_t *out, const uint8_t *in, size_t inlen);
  ```
  Implementations can use these by including `sha2.h`.

### Using optimized AES

  Some schemes submitted to NIST make use of AES as a subroutine.
  We included assembly-optimized implementations of AES-128 and AES-256 in ECB mode and in CTR mode.

  Up until January 2021, pqm4 relied on the [t-table implementation](https://github.com/Ko-/aes-armcortexm) by Schwabe and Stoffelen published at [SAC2016](https://eprint.iacr.org/2016/714.pdf).
  On Cortex-M4 platforms with a data cache, this implementation may be vulnerable to cache attacks.
  Hence, pqm4 is now using the [bitsliced implementation](https://github.com/aadomn/aes) by Adomnicai and Peyrin published in [TCHES2021/1](https://eprint.iacr.org/2020/1123.pdf).

  The functions that can be used are stated in `common/aes.h` as follows:
  ```c
  void aes128_ecb_keyexp(aes128ctx *r, const unsigned char *key);
  void aes128_ctr_keyexp(aes128ctx *r, const unsigned char *key);
  void aes128_ecb(unsigned char *out, const unsigned char *in, size_t nblocks, const aes128ctx *ctx);
  void aes128_ctr(unsigned char *out, size_t outlen, const unsigned char *iv, const aes128ctx *ctx);

  void aes256_ecb_keyexp(aes256ctx *r, const unsigned char *key);
  void aes256_ctr_keyexp(aes256ctx *r, const unsigned char *key);
  void aes256_ecb(unsigned char *out, const unsigned char *in, size_t nblocks, const aes256ctx *ctx);
  void aes256_ctr(unsigned char *out, size_t outlen, const unsigned char *iv, const aes256ctx *ctx);
  ```
  Implementations can use these by including `aes.h`.

  Some post-quantum schemes use AES with only public inputs (e.g., Kyber and FrodoKEM) and, consequently, do not need a constant-time AES implementation.
  As those schemes would be unfairly penalized by switching to a slower constant-time implementation, we additionally provide the t-table implementation.
  The functions that can be used are stated in `common/aes-publicinputs.h` as follows:
 ```c
  void aes128_ecb_keyexp_publicinputs(aes128ctx_publicinputs *r, const unsigned char *key);
  void aes128_ctr_keyexp_publicinputs(aes128ctx_publicinputs *r, const unsigned char *key);
  void aes128_ecb_publicinputs(unsigned char *out, const unsigned char *in, size_t nblocks, const aes128ctx_publicinputs *ctx);
  void aes128_ctr_publicinputs(unsigned char *out, size_t outlen, const unsigned char *iv, const aes128ctx_publicinputs *ctx);

  void aes192_ecb_keyexp_publicinputs(aes192ctx_publicinputs *r, const unsigned char *key);
  void aes192_ctr_keyexp_publicinputs(aes192ctx_publicinputs *r, const unsigned char *key);
  void aes192_ecb_publicinputs(unsigned char *out, const unsigned char *in, size_t nblocks, const aes192ctx_publicinputs *ctx);
  void aes192_ctr_publicinputs(unsigned char *out, size_t outlen, const unsigned char *iv, const aes192ctx_publicinputs *ctx);

  void aes256_ecb_keyexp_publicinputs(aes256ctx_publicinputs *r, const unsigned char *key);
  void aes256_ctr_keyexp_publicinputs(aes256ctx_publicinputs *r, const unsigned char *key);
  void aes256_ecb_publicinputs(unsigned char *out, const unsigned char *in, size_t nblocks, const aes256ctx_publicinputs *ctx);
  void aes256_ctr_publicinputs(unsigned char *out, size_t outlen, const unsigned char *iv, const aes256ctx_publicinputs *ctx);
 ```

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
The files in common contain licensing information at the top of the file.

All other code in this repository is dual-licensed under [Apache-2.0](https://www.apache.org/licenses/LICENSE-2.0) and under the conditions of [CC0](https://creativecommons.org/publicdomain/zero/1.0/).

