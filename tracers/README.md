# Tracers for output buffers

- Run these scripts from the pqm4 root. Each starts QEMU for the Cortex-M4 `mps2-an386`.
- Read the report. A warning alone does not change the exit status.

| Script                    | What it reports                                          |
|---------------------------|----------------------------------------------------------|
| [writes.py](writes.py)    | Repeated writes and temporary values in a watched buffer |
| [labels.py](labels.py)    | Stores that violate a declared output's secrecy policy   |
| [sweep.py](sweep.py)      | Write traces across signature implementations            |

- [Setup](#setup) — host tools, Python environment and test binary.
- [Tracer user guide](docs/guide.md) — sampler commands, expected output and troubleshooting.
- [Classification reference](docs/classification.md) — secrecy levels and output rules.
- [Adding an instruction set](#adding-an-instruction-set) — the `--isa` interface.

## Setup

### Check the host tools

- Run the examples in Bash from the pqm4 root, in one shell. Use a fresh checkout if
  your current build targets a different platform. Run one build at a time.
- Install Git, GNU Make, Python 3 with `venv` and pip, the Arm GNU bare-metal toolchain
  with Newlib and binutils, and QEMU's Arm system emulator with the `mps2-an386` machine.
- The scripts start QEMU and connect to its GDB stub on localhost. No board or GDB client
  is required. All three tools default to `--isa armv7m`.
- The sample output uses pqm4 `9640f5b`, GNU Make 3.81, Arm GNU Toolchain 15.3.Rel1,
  QEMU 11.1.0 and Python 3.14.7.

```bash
git submodule update --init --recursive
make --version | head -1
arm-none-eabi-gcc --version | head -1
command -v arm-none-eabi-addr2line
qemu-system-arm --version | head -1
qemu-system-arm -machine help | grep mps2-an386
python3 --version
```

### Install Capstone for the label tracker (optional for write traces)

- Only `labels.py` needs the Capstone Python package. The examples use version 5.0.7.

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install capstone==5.0.7
python3 -c 'import capstone; print(capstone.__version__)'
```

### Build the ML-DSA-44 test binary

- Keep the ELF symbols. The build's `Using a non-random randombytes` warning is expected
  for this deterministic test binary. Use test inputs only.

```bash
elf=elf/crypto_sign_ml-dsa-44_m4fstack_test.elf
make PLATFORM=mps2-an386 "$elf"
```

- Continue in the same shell with the [sampler examples](docs/guide.md#running).

## Adding an instruction set

- **Optional.** For the supplied Cortex-M4 target, skip to [Running](docs/guide.md#running).
- All three tools accept `--isa NAME`. The [loader](isa/__init__.py)
  imports `tracers/isa/NAME.py` and reads its `ISA` object. There is no registration list.

| File under `tracers/` | Responsibility                                               |
|-----------------------|--------------------------------------------------------------|
| `writes.py`           | Watch buffers, count byte stores and compare final contents. |
| `labels.py`           | Apply label effects, check output rules and report stores.   |
| `sweep.py`            | Build implementations and run `writes.py` on each one.       |
| `gdbstub.py`          | Read ELF symbols, start QEMU and speak the GDB protocol.     |
| `isa/__init__.py`     | Define the interface and load the selected module.           |
| `isa/armv7m.py`       | Implement the interface for the Cortex-M4 on `mps2-an386`.   |

1. Use [armv7m.py](isa/armv7m.py) as an example. In the new module, export
   an instance named `ISA`. Set `name`, the pqm4 `platform`, the `emulator` command list
   and the toolchain's `addr2line`. The GDB stub helper appends `-kernel`, `-S` and `-gdb`.
2. Set `breakpoint_kind`, pointer size `word`, instruction fetch size `code_bytes` and
   label slot count `slots`. The shared ELF reader currently accepts little-endian ELF32.
3. Implement `code_address`, `regs`, `pc`, `return_address`, `arg` and `reg` for the target's
   symbol addresses, register layout and calling convention.
4. For write traces, implement `store_at(code, r)`. Use the registers before execution
   to return the destination address and length in bytes. Return `None` for unknown stores.
5. For label traces, implement `decode(pc, code)` and `effects(insn, r)`. The decoded
   instruction carries `.text` and `.unmodeled`. Return the operations below and any tags
   to count. Document how the target handles address registers, flags and conditional execution.

| Operation | Effect on the trace                                              |
|-----------|------------------------------------------------------------------|
| `set`     | Assign the strictest input label to each destination slot.       |
| `or`      | Combine each destination's old label with the input labels.      |
| `store`   | Write the strictest source label to each destination byte.       |
| `check`   | Compare memory at the computed address with the expected result. |

- Test module loading from the repository root. Replace `armv7m` with your module name
  to check the new target.

```bash
PYTHONPATH=tracers python3 -B -c 'import isa; target=isa.load("armv7m"); print(target.name, target.platform, target.emulator[0])'
```

- Expected output for the supplied module

```text
armv7m mps2-an386 qemu-system-arm
```

- Build an ELF for the new platform. Run the [sampler and label examples](docs/guide.md#running)
  with `--isa NAME` and the target's symbols and argument registers. Inspect the write
  self-check, address checks and both label controls.
- The sweep uses `r0` and `r1` for the signed message and its length. Adapt those register
  names in [sweep.py](sweep.py) if the target uses another calling convention.
