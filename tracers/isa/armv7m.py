# SPDX-License-Identifier: Unlicense
# Armv7-M (Thumb-2 with the single-precision FPU), as QEMU's mps2-an386 runs it.
# The interface is described in tracers/isa/__init__.py.
#
# Label slots: r0-r12, sp, lr (0-14), 15 unused, the flags (16), s0-s31 (17-48).
# How labels move:
#   - every register an instruction writes takes the label of every register and memory byte
#     it reads; a store gives the stored bytes the label of the stored registers;
#   - address registers pass no label on;
#   - the flags are one slot, read by every instruction in an IT block; an instruction in an
#     IT block that is not executed gives its destinations the label of the flags;
#   - eor x, x and sub x, x read nothing;
#   - branches are not followed.
# decode() needs the capstone Python package; store_at() does not.
import struct

M32 = 0xFFFFFFFF
FLAGS, S0 = 16, 17

A = None  # capstone's arm constants, loaded by the first decode()


def _load_capstone():
    global A, CS_AC_READ, CS_AC_WRITE, MD, LOAD, STORE, MULTI, NO_LABEL_EFFECT, COMPARE, CARRY_IN
    from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB, CS_MODE_MCLASS
    from capstone import CS_AC_READ, CS_AC_WRITE
    from capstone import arm as A
    MD = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS)
    MD.detail = True
    LOAD = {A.ARM_INS_LDR: 4, A.ARM_INS_LDRB: 1, A.ARM_INS_LDRH: 2, A.ARM_INS_LDRSB: 1,
            A.ARM_INS_LDRSH: 2, A.ARM_INS_VLDR: 0}
    STORE = {A.ARM_INS_STR: 4, A.ARM_INS_STRB: 1, A.ARM_INS_STRH: 2, A.ARM_INS_VSTR: 0}
    # multi-register instructions: (first list operand, is a load, where the block starts)
    MULTI = {A.ARM_INS_PUSH: (0, False, "sp-"), A.ARM_INS_POP: (0, True, "sp"),
             A.ARM_INS_VPUSH: (0, False, "sp-"), A.ARM_INS_VPOP: (0, True, "sp"),
             A.ARM_INS_LDM: (1, True, "base"), A.ARM_INS_LDMDB: (1, True, "base-"),
             A.ARM_INS_STM: (1, False, "base"), A.ARM_INS_STMDB: (1, False, "base-"),
             A.ARM_INS_VLDMIA: (1, True, "base"), A.ARM_INS_VLDMDB: (1, True, "base-"),
             A.ARM_INS_VSTMIA: (1, False, "base"), A.ARM_INS_VSTMDB: (1, False, "base-"),
             A.ARM_INS_LDRD: (0, True, "mem"), A.ARM_INS_STRD: (0, False, "mem")}
    NO_LABEL_EFFECT = {A.ARM_INS_IT, A.ARM_INS_NOP, A.ARM_INS_TBB, A.ARM_INS_TBH, A.ARM_INS_PLD}
    COMPARE = {A.ARM_INS_CMP, A.ARM_INS_CMN, A.ARM_INS_TST}
    CARRY_IN = {A.ARM_INS_ADC, A.ARM_INS_SBC, A.ARM_INS_RRX}


def label_idx(reg):
    """Label slots of a capstone register; () for the program counter and the rest."""
    if A.ARM_REG_R0 <= reg <= A.ARM_REG_R12:
        return (reg - A.ARM_REG_R0,)
    if reg == A.ARM_REG_SP:
        return (13,)
    if reg == A.ARM_REG_LR:
        return (14,)
    if reg in (A.ARM_REG_CPSR, A.ARM_REG_APSR, A.ARM_REG_APSR_NZCV):
        return (FLAGS,)
    if A.ARM_REG_S0 <= reg <= A.ARM_REG_S31:
        return (S0 + reg - A.ARM_REG_S0,)
    if A.ARM_REG_D0 <= reg <= A.ARM_REG_D15:
        k = S0 + 2 * (reg - A.ARM_REG_D0)
        return (k, k + 1)
    return ()


def value_idx(reg):
    """Index of a core register in the register dump; None if it is not one."""
    if A.ARM_REG_R0 <= reg <= A.ARM_REG_R12:
        return reg - A.ARM_REG_R0
    return {A.ARM_REG_SP: 13, A.ARM_REG_LR: 14, A.ARM_REG_PC: 15}.get(reg)


class Insn:
    __slots__ = ("pc", "size", "text", "skip", "src", "dst", "sets_flags", "compare", "mem",
                 "load", "store", "multi", "check_reg", "unmodeled")


def cond_holds(cond, x):
    """Whether condition code cond holds under the flags of the program status register x."""
    n, z, c, v = x >> 31 & 1, x >> 30 & 1, x >> 29 & 1, x >> 28 & 1
    r = (z, c, n, v, c and not z, n == v, n == v and not z, 1)[cond >> 1]
    return bool(r) != bool(cond & 1 and cond != 15)


class Armv7m:
    name = "armv7m"
    platform = "mps2-an386"
    emulator = ["qemu-system-arm", "-M", "mps2-an386", "-nographic", "-semihosting"]
    addr2line = "arm-none-eabi-addr2line"
    breakpoint_kind = 2
    word = 4
    code_bytes = 4
    slots = 49

    # --- registers and the calling convention -------------------------------------------

    def code_address(self, value):
        return value & ~1  # a function symbol carries the Thumb bit

    def regs(self, stub):
        """r0-r15 and xpsr."""
        return struct.unpack("<17I", bytes.fromhex(stub.cmd(b"g")[:136].decode()))

    def pc(self, r):
        return r[15] & ~1

    def return_address(self, r):
        return r[14] & ~1

    def arg(self, r, i):
        if i > 3:
            raise ValueError("only the four register arguments are read")
        return r[i]

    def reg(self, r, name):
        if name[:1] != "r" or not name[1:].isdigit() or int(name[1:]) > 15:
            raise SystemExit(f"{name}: not a register of {self.name} (r0..r15)")
        return r[int(name[1:])]

    # --- stores, for the write tracer -----------------------------------------------------

    def store_at(self, code, r):
        """(address, bytes) written by the Thumb store instruction in code with the registers
        r before it runs; None if the instruction is not a store this decoder knows."""
        h1, h2 = struct.unpack("<HH", bytes(code[:4]))
        pop = lambda x: bin(x).count("1")
        if h1 < 0xE800:  # 16-bit encodings
            rn, rm, imm5 = r[(h1 >> 3) & 7], r[(h1 >> 6) & 7], (h1 >> 6) & 31
            if h1 & 0xFE00 == 0x5000:
                return (rn + rm) & M32, 4  # STR [Rn, Rm]
            if h1 & 0xFE00 == 0x5200:
                return (rn + rm) & M32, 2  # STRH [Rn, Rm]
            if h1 & 0xFE00 == 0x5400:
                return (rn + rm) & M32, 1  # STRB [Rn, Rm]
            if h1 & 0xF800 == 0x6000:
                return (rn + 4 * imm5) & M32, 4  # STR [Rn, #imm]
            if h1 & 0xF800 == 0x7000:
                return (rn + imm5) & M32, 1  # STRB [Rn, #imm]
            if h1 & 0xF800 == 0x8000:
                return (rn + 2 * imm5) & M32, 2  # STRH [Rn, #imm]
            if h1 & 0xF800 == 0x9000:
                return (r[13] + 4 * (h1 & 0xFF)) & M32, 4  # STR [SP, #imm]
            if h1 & 0xFE00 == 0xB400:
                k = 4 * pop(h1 & 0x1FF)
                return (r[13] - k) & M32, k  # PUSH
            if h1 & 0xF800 == 0xC000:
                return r[(h1 >> 8) & 7], 4 * pop(h1 & 0xFF)  # STMIA
            return None
        rn = r[h1 & 0xF]
        if h1 & 0xFF10 == 0xF800 and (h1 >> 5) & 3 < 3:  # STRB, STRH, STR
            size = 1 << ((h1 >> 5) & 3)
            if h1 & 0x80:
                return (rn + (h2 & 0xFFF)) & M32, size  # [Rn, #imm12]
            if h2 & 0x800:
                off = (h2 & 0xFF) if h2 & 0x200 else -(h2 & 0xFF)
                return (rn + off if h2 & 0x400 else rn) & M32, size  # imm8, pre- or post-indexed
            if h2 & 0xFC0 == 0:
                return (rn + (r[h2 & 0xF] << ((h2 >> 4) & 3))) & M32, size  # [Rn, Rm, LSL #n]
            return None
        if h1 & 0xFE50 == 0xE840 and h1 & 0x0120:  # STRD
            off = 4 * (h2 & 0xFF) if h1 & 0x80 else -4 * (h2 & 0xFF)
            return (rn + off if h1 & 0x100 else rn) & M32, 8
        if h1 & 0xFE50 == 0xE800 and (h1 >> 7) & 3 in (1, 2):  # STM, STMDB, PUSH
            k = 4 * pop(h2 & 0x5FFF)
            return (rn if (h1 >> 7) & 3 == 1 else rn - k) & M32, k
        if h2 & 0x0E00 == 0x0A00:
            if h1 & 0xFF30 == 0xED00:  # VSTR
                off = 4 * (h2 & 0xFF) if h1 & 0x80 else -4 * (h2 & 0xFF)
                return (rn + off) & M32, 8 if h2 & 0x100 else 4
            if h1 & 0xFE10 == 0xEC00:  # VSTM, VPUSH
                k = 4 * (h2 & 0xFF)
                return (rn - k if h1 & 0x100 else rn) & M32, k
        return None

    # --- labels, for the label tracker ----------------------------------------------------

    def decode(self, pc, code):
        """The label-relevant content of the instruction at pc."""
        if A is None:
            _load_capstone()
        d = Insn()
        d.pc, d.skip, d.src, d.dst, d.mem, d.multi = pc, False, [], [], None, None
        d.load = d.store = 0
        d.sets_flags = d.compare = d.unmodeled = False
        d.check_reg = None
        ins = next(MD.disasm(bytes(code), pc), None)
        if ins is None:
            d.size, d.text, d.skip, d.unmodeled = 2, "?", True, True
            return d
        d.size, d.text = ins.size, f"{ins.mnemonic} {ins.op_str}"
        if ins.id in NO_LABEL_EFFECT:
            d.skip = True
            return d
        ops = list(ins.operands)
        mem = next((o for o in ops if o.type == A.ARM_OP_MEM), None)
        if mem is not None:
            d.mem = (value_idx(mem.mem.base), value_idx(mem.mem.index) if mem.mem.index else None,
                     mem.mem.lshift or (mem.shift.value if mem.shift.type == A.ARM_SFT_LSL else 0),
                     mem.mem.disp, -1 if mem.subtracted else 1,
                     bool(ins.post_index))
        if ins.id in MULTI:
            first, is_load, start = MULTI[ins.id]
            regs = [o for o in ops[first:] if o.type == A.ARM_OP_REG]
            if ins.id in (A.ARM_INS_LDRD, A.ARM_INS_STRD):
                regs = regs[:2]
            slots = []
            for o in regs:
                slots.extend(label_idx(o.reg) or (None,))  # the program counter takes a slot too
            base = value_idx(ops[0].reg) if start.startswith("base") else None
            d.multi = (is_load, start, base, slots)
            return d
        for o in ops:
            if o.type != A.ARM_OP_REG:
                continue
            if o.access & CS_AC_READ:
                d.src.extend(label_idx(o.reg))
            if o.access & CS_AC_WRITE:
                d.dst.extend(label_idx(o.reg))
            if A.ARM_SFT_ASR_REG <= o.shift.type <= A.ARM_SFT_RRX_REG:
                d.src.extend(label_idx(o.shift.value))
        d.src.extend(i for r in ins.regs_read for i in label_idx(r))
        d.dst.extend(i for r in ins.regs_write for i in label_idx(r) if i != FLAGS)
        d.sets_flags = bool(ins.update_flags) or any(FLAGS in label_idx(r) for r in ins.regs_write)
        d.compare = ins.id in COMPARE
        if ins.id in CARRY_IN:
            d.src.append(FLAGS)
        if ins.id in (A.ARM_INS_EOR, A.ARM_INS_SUB):  # x ^ x and x - x are constants
            r = [o for o in ops if o.type == A.ARM_OP_REG]
            if len(ops) == len(r) and len(r) in (2, 3) and r[-1].reg == r[-2].reg \
                    and r[-1].shift.type == A.ARM_SFT_INVALID:
                d.src = []
        if ins.id in LOAD or ins.id in STORE:
            size = LOAD.get(ins.id) or STORE.get(ins.id)
            if not size:  # vldr, vstr: by the register's width
                size = 8 if A.ARM_REG_D0 <= ops[0].reg <= A.ARM_REG_D15 else 4
            d.load, d.store = (size, 0) if ins.id in LOAD else (0, size)
            if d.mem and d.mem[5] and d.store:
                # a post-indexed store lists its offset register as read; only operand 0 is data
                d.src = list(label_idx(ops[0].reg))
            d.check_reg = value_idx(ops[0].reg) if size <= 4 else None
            if d.check_reg == 15:
                d.check_reg = None
        elif mem is not None:
            d.unmodeled = True
        return d

    def effects(self, d, r):
        x = r[16]
        if not x >> 24 & 1:
            raise SystemExit("the register dump does not carry xpsr where expected")
        it = (x >> 8 & 0xFC) | (x >> 25 & 3)
        in_it = bool(it & 0xF)
        runs = cond_holds(it >> 4, x) if in_it else True
        tags = ()
        if in_it:
            tags = ("in an IT block",) if runs else ("in an IT block", "in an IT block, not executed")
        if d.skip:
            return [], tags

        def address():
            base, index, lshift, disp, sign, post = d.mem
            b = (d.pc + 4) & ~3 if base == 15 else r[base]
            if post:
                return b
            off = disp + (sign * (r[index] << lshift) if index is not None else 0)
            return (b + off) & M32

        if d.multi:
            is_load, start_at, base, slots = d.multi
            if not runs:
                return [], tags
            n = 4 * len(slots)
            ad = {"sp": r[13], "sp-": r[13] - n, "base": r[base] if base is not None else 0,
                  "base-": (r[base] if base is not None else 0) - n,
                  "mem": address() if d.mem else 0}[start_at] & M32
            ops = []
            for k, idx in enumerate(slots):
                if is_load:
                    if idx is not None:
                        ops.append(("set", [idx], [], [(ad + 4 * k, 4)]))
                else:
                    ops.append(("store", ad + 4 * k, 4, [idx] if idx is not None else []))
            return ops, tags

        srcs = d.src + [FLAGS] if in_it else d.src
        if not runs:
            return [("or", d.dst, [FLAGS])], tags
        if d.store:
            ad = address()
            ops = [("store", ad, d.store, srcs)]
            if d.check_reg is not None:
                want = r[d.check_reg] & ((1 << 8 * d.store) - 1)
                ops.append(("check", ad, d.store, lambda after, want=want: want))
            return ops, tags
        mems, ops = [], []
        if d.load and d.mem[0] != 15:  # a literal load reads code, which carries no label
            ad = address()
            mems = [(ad, d.load)]
            if d.check_reg is not None:
                mask, reg = (1 << 8 * d.load) - 1, d.check_reg
                ops.append(("check", ad, d.load, lambda after: after[reg] & mask))
        # a 16-bit instruction in an IT block does not set the flags, a comparison excepted
        flags_too = d.sets_flags and not (in_it and d.size == 2 and not d.compare)
        ops.insert(0, ("set", d.dst + [FLAGS] if flags_too else d.dst, srcs, mems))
        return ops, tags


ISA = Armv7m()
