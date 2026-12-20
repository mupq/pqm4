# Changes in earlier rounds

The changes since Round 4 and in Round 4 are in the [README](README.md).

- Round 3 of the NIST PQC process:
  - the build process was overhauled to support multiple target boards,
  - the QEMU simulator is used to measure the stack usage of larger schemes.
- Round 2 of the NIST PQC process (see [#78](https://github.com/mupq/pqm4/pull/78)):
  - common code was moved to [mupq](https://github.com/mupq/mupq) for reuse in [pqriscv](https://github.com/mupq/pqriscv),
  - much simpler build process,
  - automated profiling of cycles spent in symmetric primitives (SHA-2, SHA-3, AES),
  - reporting of code-size,
  - integration of clean implementations from [PQClean](https://github.com/PQClean/PQClean).
