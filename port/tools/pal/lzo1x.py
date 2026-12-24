"""LZO1X decompressor in pure Python (the format of minilzo's lzo1x_decompress_safe), for unpacking
SjCRUNCH-packed PS2 executables. Raises ValueError on a damaged stream."""

M2_MAX_OFFSET = 0x0800


def decompress(src, start=0, max_out=64 << 20):
    """Returns (output bytes, index in src just past the end-of-stream marker)."""
    s = memoryview(bytes(src))
    out = bytearray()
    ip = start

    def lit(n):
        nonlocal ip
        if ip + n > len(s):
            raise ValueError("literal run past the end of the input")
        out.extend(s[ip:ip + n])
        ip += n

    def back(dist, n):
        p = len(out) - dist
        if p < 0:
            raise ValueError("match before the start of the output")
        if dist >= n:
            out.extend(out[p:p + n])
        else:
            for k in range(n):
                out.append(out[p + k])

    def ext(t, base):
        nonlocal ip
        while s[ip] == 0:
            t += 255
            ip += 1
        t += base + s[ip]
        ip += 1
        return t

    state = "start"
    t = 0
    while True:
        if len(out) > max_out:
            raise ValueError("output larger than expected")
        if state == "start":
            t = s[ip]
            if t > 17:
                ip += 1
                t -= 17
                if t < 4:
                    state = "match_next"
                    continue
                lit(t)
                state = "first_literal_run"
                continue
            state = "loop"
            continue
        if state == "loop":
            t = s[ip]; ip += 1
            if t >= 16:
                state = "match"
                continue
            if t == 0:
                t = ext(t, 15)
            lit(t + 3)
            state = "first_literal_run"
            continue
        if state == "first_literal_run":
            t = s[ip]; ip += 1
            if t >= 16:
                state = "match"
                continue
            dist = 1 + M2_MAX_OFFSET + (t >> 2) + (s[ip] << 2); ip += 1
            back(dist, 3)
            state = "match_done"
            continue
        if state == "match":
            if t >= 64:
                dist = 1 + ((t >> 2) & 7) + (s[ip] << 3); ip += 1
                back(dist, (t >> 5) - 1 + 2)
            elif t >= 32:
                t &= 31
                if t == 0:
                    t = ext(t, 31)
                dist = 1 + ((s[ip] | (s[ip + 1] << 8)) >> 2); ip += 2
                back(dist, t + 2)
            elif t >= 16:
                dist = (t & 8) << 11
                t &= 7
                if t == 0:
                    t = ext(t, 7)
                dist += (s[ip] | (s[ip + 1] << 8)) >> 2; ip += 2
                if dist == 0:
                    if t != 1:
                        raise ValueError("bad end-of-stream marker")
                    return bytes(out), ip
                back(dist + 0x4000, t + 2)
            else:
                dist = 1 + (t >> 2) + (s[ip] << 2); ip += 1
                back(dist, 2)
            state = "match_done"
            continue
        if state == "match_done":
            t = s[ip - 2] & 3
            if t == 0:
                state = "loop"
                continue
            state = "match_next"
            continue
        if state == "match_next":
            lit(t)
            t = s[ip]; ip += 1
            state = "match"
            continue
