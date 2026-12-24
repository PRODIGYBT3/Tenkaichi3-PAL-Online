"""The unpacked PAL program as an address-indexed image, and the addresses its code refers to.

    img = PalImage(path)          (the output of sjcrunch.py: load address 0x000FFF00)
    img.word(addr), img.bytes(addr, n)
    img.gp                        $gp set by the start-up code
    img.refs                      set of addresses formed by lui/addiu|ori|load|store pairs and $gp-relative accesses"""
import struct

LOAD = 0x000FFF00
GP_NTSC = 0x00304270


def s16(x):
    return x - 0x10000 if x & 0x8000 else x


class PalImage:
    def __init__(self, path, load=LOAD, code_end=None):
        self.data = open(path, "rb").read()
        self.load = load
        self.W = struct.unpack_from(f"<{len(self.data) // 4}I", self.data)
        self.gp = self._find_gp()
        self.refs = self._refs(code_end)

    def word(self, a):
        i = (a - self.load) // 4
        return self.W[i] if 0 <= i < len(self.W) and not (a & 3) else None

    def bytes(self, a, n):
        o = a - self.load
        if o < 0 or o + n > len(self.data):
            return None
        return self.data[o:o + n]

    def _find_gp(self):
        """The start-up code's `daddu gp, rX, zero` (the PS2 SDK crt0), rX built by lui/addiu just before."""
        for i in range(min(len(self.W), 0x400)):
            w = self.W[i]
            if w >> 26 == 0 and (w & 63) == 45 and (w >> 11) & 31 == 28 and (w >> 16) & 31 == 0:
                r = (w >> 21) & 31
                hi = lo = None
                for j in range(i - 1, max(0, i - 16), -1):
                    v = self.W[j]
                    if v >> 26 == 9 and (v >> 16) & 31 == r and lo is None:
                        lo = s16(v & 0xFFFF)
                    if v >> 26 == 15 and (v >> 16) & 31 == r:
                        hi = (v & 0xFFFF) << 16
                        break
                if hi is not None:
                    return hi + (lo or 0)
        return None

    def _refs(self, code_end):
        refs = set()
        n = len(self.W) if code_end is None else (code_end - self.load) // 4
        hi = {}
        for i in range(n):
            w = self.W[i]
            op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
            if op == 15:  # lui
                hi[rt] = (w & 0xFFFF) << 16
                continue
            if op in (9, 13) or op in (32, 33, 35, 36, 37, 39, 40, 41, 43, 49, 55, 57, 63, 30, 31, 53, 61):
                lo = w & 0xFFFF
                if rs == 28 and self.gp is not None:
                    refs.add((self.gp + s16(lo)) & 0xFFFFFFFF)
                elif rs in hi:
                    refs.add((hi[rs] + (lo if op == 13 else s16(lo))) & 0xFFFFFFFF)
            # a branch or jump ends what is known about the registers only loosely: keep it simple
            if op in (2, 3) or (op == 0 and (w & 63) in (8, 9)):
                hi.clear()
        return refs
