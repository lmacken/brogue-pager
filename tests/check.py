#!/usr/bin/env python3
"""check.py - what tests/run cannot see with grep

    check.py engine ROOT            without what is between #ifdef PAGER and #endif,
                every file of upstream's is as tests/upstream.sha256 has it
    check.py turns BEFORE AFTER LEAST MOST      two states of a game, as the log has
                them: so many turns are between them
    check.py moved BEFORE AFTER DX DY           the hero went that way
    check.py wav FILE               "peak rms limited": the loudest, how loud, and
                how much of it is at the limit, in 1/1000
    check.py damage FILE N          FILE with something wrong in it, on standard
                output; N says what
    check.py press PIPE BUTTON..    button presses as the Pager sends them; - waits
    check.py docs ROOT              what the READMEs link to is there

It ends with status 0 if all is well, and says on standard error what is not.

Copyright (C) 2026 Luke Macken. GNU Affero General Public License, version 3 or later.
"""
import array
import hashlib
import random
import re
import struct
import sys
import time
from pathlib import Path


def engine(root):
    root = Path(root)
    listed, wrong, blocks = set(), [], 0
    for line in (root / "tests/upstream.sha256").read_text().splitlines():
        digest, name = line.split("  ", 1)
        listed.add(name)
        if not (root / name).is_file():
            wrong.append(f"{name} is missing")
            continue
        out, inside = [], False
        for row in (root / name).read_bytes().splitlines(keepends=True):
            if row == b"#ifdef PAGER\n":
                if inside:
                    wrong.append(f"{name}: one in another")
                inside, blocks = True, blocks + 1
            elif inside:
                if row.startswith(b"#e"):
                    inside = False
                    if row != b"#endif\n":
                        wrong.append(f"{name}: {row.decode().strip()}")
            else:
                out.append(row)
        if hashlib.sha256(b"".join(out)).hexdigest() != digest:
            wrong.append(f"{name} is not upstream's")
    for place in ("engine/src", "engine/external"):
        for f in (root / place).rglob("*"):
            if f.is_file() and str(f.relative_to(root)) not in listed:
                wrong.append(f"{f.relative_to(root)} is not upstream's at all")
    said = (root / "engine/UPSTREAM").read_text()
    for name in sorted(listed):
        if b"#ifdef PAGER\n" in (root / name).read_bytes() and name.removeprefix("engine/") not in said:
            wrong.append(f"{name} is not in UPSTREAM")
    if not blocks:
        wrong.append("nothing is there for the Pager")
    if wrong:
        sys.exit("; ".join(wrong))


def state(text):
    m = re.match(r"depth (\d+) turn (\d+) hp (-?\d+)/(\d+) at (-?\d+),(-?\d+) ", text)
    if not m:
        sys.exit(f"no state of a game: {text!r}")
    return tuple(map(int, m.groups()))


def turns(before, after, least, most):
    n = state(after)[1] - state(before)[1]
    if not int(least) <= n <= int(most):
        sys.exit(f"{n} turns")


def moved(before, after, dx, dy):
    a, b = state(before), state(after)
    if (b[4] - a[4], b[5] - a[5]) != (int(dx), int(dy)):
        sys.exit(f"from {a[4:]} to {b[4:]}")


def green(path):
    """much of what is written on that picture is green, as what was won is"""
    data = open(path, "rb").read().split(b"\n", 3)[3]
    n = sum(g > 150 and r < 120 and b < 120 for r, g, b in zip(data[0::3], data[1::3], data[2::3]))
    if n < 1000:
        sys.exit(f"{n} green dots")


def wav(path):
    data = Path(path).read_bytes()
    s = array.array("h", data[44:])
    if sys.byteorder == "big":
        s.byteswap()
    if not s:
        sys.exit("no sound in it")
    peak = max(max(s), -min(s))
    print(peak, int((sum(v * v for v in s) / len(s)) ** .5), 1000 * sum(abs(v) >= 32767 for v in s) // len(s))


def damage(path, n):
    data, n = bytearray(Path(path).read_bytes()), int(n)
    r = random.Random(n)
    kind = n % 10
    if kind == 0:
        data = data[:r.randrange(len(data))]                    # cut off
    elif kind == 1:
        data = data[:r.randrange(40)]                           # in its header
    elif kind == 2:
        data = bytearray()                                      # nothing at all
    elif kind == 3:
        data = bytearray(r.randbytes(len(data)))                # nothing but noise
    elif kind == 4:
        data += r.randbytes(300)                                # something after its end
    elif kind == 5:
        for _ in range(3):                                      # wrong at the beginning,
            data[r.randrange(min(36, len(data)))] = r.randrange(256)
    elif kind == 6:
        at = r.randrange(len(data))                             # a piece is missing
        del data[at:at + 1 + r.randrange(50)]
    elif kind == 7:
        data[len(data) // 2:] = bytes(len(data) - len(data) // 2)       # zeros
    else:
        for _ in range(1 + r.randrange(9)):                     # or somewhere
            data[r.randrange(len(data))] ^= 1 << r.randrange(8)
    sys.stdout.buffer.write(data)


def press(path, *buttons):
    codes = {"up": 103, "down": 108, "left": 105, "right": 106, "red": 304, "green": 305, "power": 116}
    with open(path, "wb", buffering=0) as f:
        def event(kind, code, value):
            f.write(struct.pack("<IIHHi", 0, 0, kind, code, value))
        for b in buttons:
            if b != "-":
                for value in (1, 0):
                    event(1, codes[b], value)
                    event(0, 0, 0)
                    time.sleep(.1)
            time.sleep(1.5)


def docs(root):
    root, wrong = Path(root), []
    for name in ("README.md", "tests/README.md"):
        text = (root / name).read_text()
        for link in re.findall(r"\]\(([^)\s]+)\)|(?:src|href)=\"([^\"]+)\"", text):
            link = link[0] or link[1]
            if link.startswith(("http:", "https:")):
                continue
            path, _, anchor = link.partition("#")
            if path and not (root / name).parent.joinpath(path).exists():
                wrong.append(f"{name}: {path}")
            if anchor and not path:
                heads = [re.sub(r"[^\w\- ]", "", h.strip().lower()).replace(" ", "-") for h in re.findall(r"^#+ (.*)", text, re.M)]
                if anchor not in heads:
                    wrong.append(f"{name}: #{anchor}")
    if wrong:
        sys.exit(", ".join(wrong))


if __name__ == "__main__":
    {f.__name__: f for f in (engine, turns, moved, green, wav, damage, press, docs)}[sys.argv[1]](*sys.argv[2:])
