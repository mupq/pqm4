# SPDX-License-Identifier: Unlicense
# The instruction sets the tracers know. A tracer holds no knowledge of an instruction set:
# it loads one by name and uses the interface below.
#
# A module tracers/isa/<name>.py defines ISA, an object with:
#
#   name               the name it is loaded by
#   platform           the pqm4 PLATFORM the binaries are built for
#   emulator           the emulator's command line, up to the binary and the gdb stub options
#   addr2line          the toolchain's addr2line program
#   breakpoint_kind    the kind field of the gdb stub's software breakpoint packet
#   word               bytes in a pointer and in a size_t
#   code_bytes         bytes to read at a program counter to hold one instruction
#   slots              number of label slots: one per register that can carry data, and the flags
#
#   code_address(v)    the address of the code a function symbol's value v names
#   regs(stub)         the registers as the tracer passes them back to the methods below
#   pc(r)              the program counter
#   return_address(r)  at a function's entry: where it returns to
#   arg(r, i)          at a function's entry: its i-th integer or pointer argument
#   reg(r, name)       the value of the register a user names on a command line
#
#   store_at(code, r)  (address, bytes) the instruction in code stores with the registers r
#                      before it runs; None if it is not a store the module knows
#
#   decode(pc, code)   the instruction at pc, for effects(); an object the tracer caches by pc,
#                      with .text (its disassembly) and .unmodeled (true if its effect on
#                      labels is not modeled)
#   effects(insn, r)   (ops, tags): what the instruction does to labels with the registers r
#                      before it runs. tags are strings the tracer counts. ops is a list of
#                        ("set", dsts, srcs, mems)  each slot of dsts takes the strictest label
#                                                   of the slots srcs and of the memory ranges
#                                                   mems, a list of (address, bytes)
#                        ("or", dsts, srcs)         each slot of dsts keeps its label or takes
#                                                   the strictest of srcs, whichever is stricter
#                        ("store", addr, n, srcs)   the n bytes at addr take the strictest label
#                                                   of the slots srcs
#                        ("check", addr, n, f)      after the step, the n bytes at addr, read
#                                                   little-endian, must equal f(r after the
#                                                   step): the module's own test of an address
#                                                   it computed
import importlib

DEFAULT = "armv7m"


def load(name=DEFAULT):
    try:
        return importlib.import_module(f"{__name__}.{name}").ISA
    except ModuleNotFoundError as e:
        if e.name != f"{__name__}.{name}":
            raise  # the module exists; something it imports does not
        raise SystemExit(f"no instruction set {name!r} in tracers/isa/")
