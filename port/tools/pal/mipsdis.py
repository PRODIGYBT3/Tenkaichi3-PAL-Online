"""A small MIPS (R5900 subset) disassembler, enough to read loaders and compare code between builds.
dis(word, pc) -> text."""
R = ["zero", "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
     "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra"]
SPECIAL = {0: "sll", 2: "srl", 3: "sra", 4: "sllv", 6: "srlv", 7: "srav", 8: "jr", 9: "jalr", 10: "movz", 11: "movn",
           12: "syscall", 13: "break", 15: "sync", 16: "mfhi", 17: "mthi", 18: "mflo", 19: "mtlo", 20: "dsllv", 22: "dsrlv",
           23: "dsrav", 24: "mult", 25: "multu", 26: "div", 27: "divu", 32: "add", 33: "addu", 34: "sub", 35: "subu", 36: "and",
           37: "or", 38: "xor", 39: "nor", 42: "slt", 43: "sltu", 44: "dadd", 45: "daddu", 46: "dsub", 47: "dsubu",
           56: "dsll", 58: "dsrl", 59: "dsra", 60: "dsll32", 62: "dsrl32", 63: "dsra32"}
IMM = {8: "addi", 9: "addiu", 10: "slti", 11: "sltiu", 12: "andi", 13: "ori", 14: "xori", 24: "daddi", 25: "daddiu"}
MEM = {32: "lb", 33: "lh", 34: "lwl", 35: "lw", 36: "lbu", 37: "lhu", 38: "lwr", 39: "lwu", 40: "sb", 41: "sh", 42: "swl",
       43: "sw", 46: "swr", 49: "lwc1", 55: "ld", 57: "swc1", 63: "sd", 26: "ldl", 27: "ldr", 44: "sdl", 45: "sdr", 30: "lq", 31: "sq"}
BR = {4: "beq", 5: "bne", 6: "blez", 7: "bgtz", 20: "beql", 21: "bnel", 22: "blezl", 23: "bgtzl"}


def s16(x):
    return x - 0x10000 if x & 0x8000 else x


def dis(w, pc=0):
    op, rs, rt, rd, sa, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 63
    imm = w & 0xFFFF
    if w == 0:
        return "nop"
    if op == 0:
        n = SPECIAL.get(fn, f"special.{fn}")
        if fn in (0, 2, 3, 56, 58, 59, 60, 62, 63):
            return f"{n} {R[rd]}, {R[rt]}, {sa}"
        if fn == 8:
            return f"jr {R[rs]}"
        if fn == 9:
            return f"jalr {R[rd]}, {R[rs]}"
        if fn in (16, 18):
            return f"{n} {R[rd]}"
        if fn in (24, 25, 26, 27):
            return f"{n} {R[rs]}, {R[rt]}"
        return f"{n} {R[rd]}, {R[rs]}, {R[rt]}"
    if op == 1:
        n = {0: "bltz", 1: "bgez", 2: "bltzl", 3: "bgezl", 16: "bltzal", 17: "bgezal"}.get(rt, f"regimm.{rt}")
        return f"{n} {R[rs]}, 0x{(pc + 4 + (s16(imm) << 2)) & 0xFFFFFFFF:08X}"
    if op in (2, 3):
        return f"{'j' if op == 2 else 'jal'} 0x{((pc + 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2):08X}"
    if op in BR:
        return f"{BR[op]} {R[rs]}, {R[rt]}, 0x{(pc + 4 + (s16(imm) << 2)) & 0xFFFFFFFF:08X}"
    if op == 15:
        return f"lui {R[rt]}, 0x{imm:04X}"
    if op in IMM:
        v = imm if op in (12, 13, 14) else s16(imm)
        return f"{IMM[op]} {R[rt]}, {R[rs]}, {v:#x}" if v >= 0 else f"{IMM[op]} {R[rt]}, {R[rs]}, -{-v:#x}"
    if op in MEM:
        return f"{MEM[op]} {R[rt]}, {s16(imm):#x}({R[rs]})"
    return f".word 0x{w:08X}"
