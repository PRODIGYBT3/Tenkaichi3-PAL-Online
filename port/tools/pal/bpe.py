"""The game's byte-pair decoder (src/sys/bpe.c, Bpe_Decode), for looking into packed menu sections."""
import struct


def decode(src):
    size, pack = struct.unpack_from("<ii", src, 0)
    base, ip, out = 8, 8, bytearray()
    while ip - base != pack:
        left = list(range(256))
        right = [0] * 256
        count = src[ip]; ip += 1
        c = 0
        while True:
            if count > 127:
                c += count - 127
                count = 0
            if c == 256:
                break
            for _ in range(count + 1):
                left[c] = src[ip]; ip += 1
                if c != left[c]:
                    right[c] = src[ip]; ip += 1
                c += 1
            if c == 256:
                break
            count = src[ip]; ip += 1
        block = src[ip] << 8 | src[ip + 1]; ip += 2
        stack = []
        while True:
            if stack:
                c = stack.pop()
            else:
                if block == 0:
                    break
                block -= 1
                c = src[ip]; ip += 1
            if c == left[c]:
                out.append(c)
            else:
                stack.append(right[c])
                stack.append(left[c])
    if len(out) != size:
        raise ValueError(f"BPE: {len(out)} bytes instead of {size}")
    return bytes(out)
