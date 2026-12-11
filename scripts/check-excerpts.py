#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Check that the kernel excerpts are verbatim (maintainers only).

    scripts/check-excerpts.py LINUX_V6_6_TREE

Each block of kernel/*.c that starts with a comment "/* v6.6 lines A-B */"
must equal lines A..B of the file named in the excerpt's header, once the
tutorial's own variants are removed: in "#ifndef TUTORIAL_X / #else /
#endif", the #ifndef branch is the kernel's text and is kept.
"""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
linux = Path(sys.argv[1])
bad = 0
for ex in sorted((root / "kernel").glob("*.c")):
    text = ex.read_text().split("\n")
    m = re.search(r"Excerpt from Linux v6\.6, ([\w/.-]+\.c)", ex.read_text())
    src = (linux / m.group(1)).read_text().split("\n")
    # drop tutorial variants, keep the original branch
    kept, mode = [], None
    for line in text:
        if re.match(r"#ifndef TUTORIAL_\w+$", line):
            mode = "orig"
            continue
        if mode and line.startswith("#else"):
            mode = "variant"
            continue
        if mode and line.startswith("#endif"):
            mode = None
            continue
        if mode != "variant":
            kept.append(line)
    blocks, cur = [], None
    for line in kept:
        mm = re.match(r"/\* v6\.6 lines (\d+)-(\d+) \*/$", line)
        if mm:
            cur = (int(mm.group(1)), int(mm.group(2)), [])
            blocks.append(cur)
        elif cur is not None:
            cur[2].append(line)
    for a, b, body in blocks:
        want = src[a - 1:b]
        got = body[:len(want)]
        ok = got == want
        print(f"{ex.name}: lines {a}-{b}: {'verbatim' if ok else 'DIFFERS'}")
        if not ok:
            bad += 1
            for i, (g, w) in enumerate(zip(got, want)):
                if g != w:
                    print(f"  first difference at v6.6 line {a + i}:")
                    print(f"    kernel:  {w!r}\n    excerpt: {g!r}")
                    break
sys.exit(1 if bad else 0)
