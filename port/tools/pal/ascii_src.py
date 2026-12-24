#!/usr/bin/env python3
"""Keeps C sources plain ASCII (the build's tools read them in the system's code page): every non-ASCII character
inside a string literal becomes its UTF-8 bytes as \\x escapes (the literal split after them, so a following hex digit
is not taken into the escape); in comments and elsewhere it is replaced by a near ASCII letter.
    python port/tools/pal/ascii_src.py <file.c|file.h> ..."""
import sys, unicodedata

NEAR = {"«": "<<", "»": ">>", "→": "->", "●": "*", "□": "[]", "·": "-", "›": ">", "–": "-", "—": "-", "…": "...", "ª": "a", "º": "o"}


def near(ch):
    if ch in NEAR:
        return NEAR[ch]
    d = unicodedata.normalize("NFKD", ch)
    d = "".join(c for c in d if ord(c) < 128)
    return d or "?"


def convert(text):
    out, i, n = [], 0, len(text)
    state = None  # None code, '"' string, "'" char, "//" line comment, "/*" block comment
    while i < n:
        c = text[i]
        if state is None:
            if text.startswith("//", i):
                state = "//"; out.append("//"); i += 2; continue
            if text.startswith("/*", i):
                state = "/*"; out.append("/*"); i += 2; continue
            if c in "\"'":
                state = c
            out.append(c if ord(c) < 128 else near(c))
            i += 1
            continue
        if state in "\"'":
            if c == "\\":
                out.append(text[i:i + 2]); i += 2; continue
            if c == state:
                state = None; out.append(c); i += 1; continue
            if ord(c) >= 128:
                esc = "".join(f"\\x{b:02x}" for b in c.encode("utf-8"))
                nxt = text[i + 1] if i + 1 < n else ""
                out.append(esc + ('" "' if nxt and (nxt in "0123456789abcdefABCDEF") else ""))
                i += 1
                continue
            out.append(c); i += 1; continue
        if state == "//":
            if c == "\n":
                state = None
            out.append(c if ord(c) < 128 else near(c)); i += 1; continue
        if state == "/*":
            if text.startswith("*/", i):
                state = None; out.append("*/"); i += 2; continue
            out.append(c if ord(c) < 128 else near(c)); i += 1; continue
    return "".join(out)


for path in sys.argv[1:]:
    src = open(path, encoding="utf-8").read()
    dst = convert(src)
    open(path, "w", encoding="ascii", newline="").write(dst)
    print(f"{path}: {sum(1 for ch in src if ord(ch) >= 128)} non-ASCII characters made ASCII")
