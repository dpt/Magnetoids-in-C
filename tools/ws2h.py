#!/usr/bin/env python3
"""ws2h.py -- write the workspace fields of both games as C source.

Usage: python3 tools/ws2h.py names.txt full/names.txt OUTDIR

Each "ws OFFSET SIZE NAME # comment" line of either names file becomes a
member of wsfields_t in OUTDIR/Workspace.h, with its size and comment, and
a macro ws_NAME that reads the offset for the game that is loaded.
OUTDIR/Workspace.c holds the two tables of offsets: the demo's and the full
game's. A field that one game lacks has WS_NONE there. The files hold only
names and offsets, none of the game's data.
"""

import os
import sys


def read(path):
    """{name: (offset, size, comment)} from the ws lines of a names file."""
    fields = {}
    for line in open(path):
        if not line.startswith("ws "):
            continue
        body, _, comment = line.partition("#")
        _, off, size, name = body.split()[:4]
        fields[name] = (int(off, 0), int(size, 0), comment.strip())
    return fields


def wrap(text, indent):
    """Lines of at most 80 columns."""
    out = []
    width = 80 - len(indent)
    while len(text) > width:
        cut = text.rfind(" ", 0, width)
        out.append(indent + text[:cut])
        text = "   " + text[cut + 1:]
    out.append(indent + text)
    return out


def main():
    demo = read(sys.argv[1])
    full = read(sys.argv[2])
    out = sys.argv[3]
    # Demo order, then the full game's own fields.
    names = sorted(demo, key=lambda n: demo[n][0])
    names += sorted((n for n in full if n not in demo), key=lambda n: full[n][0])

    h = ["/* Workspace.h -- workspace field offsets",
         " *",
         " * Generated from names.txt and full/names.txt by tools/ws2h.py.",
         " * Do not edit.",
         " *",
         " * Offsets are from the workspace base WS (r12 in the original). They",
         " * differ between the demo and the full game, so ws_NAME reads the",
         " * offset for the game that is loaded: it needs a state in scope.",
         " */",
         "",
         "#ifndef MAGNETOIDS_WORKSPACE_H",
         "#define MAGNETOIDS_WORKSPACE_H",
         "",
         '#include "C99/Types.h"',
         "",
         "/** The offset of a field that this game does not have. */",
         "#define WS_NONE 0xFFFFFFFFu",
         "",
         "typedef struct wsfields",
         "{"]
    for n in names:
        off, size, comment = demo.get(n) or full[n]
        text = "/* %d bytes%s */" % (size, ": " + comment if comment else "")
        if n not in demo:
            text = "/* Full game only. " + text[3:]
        elif n not in full:
            text = "/* Demo only. " + text[3:]
        h += wrap(text, "  ")
        h.append("  u32 %s;" % n)
    h += ["}",
          "wsfields_t;",
          "",
          "extern const wsfields_t ws_demo_fields;",
          "extern const wsfields_t ws_full_fields;",
          ""]
    for n in names:
        h.append("#define %-24s (state->layout->fields->%s)" % ("ws_" + n, n))
    h += ["", "#endif /* MAGNETOIDS_WORKSPACE_H */", ""]

    c = ["/* Workspace.c -- workspace field offsets of the demo and the full game",
         " *",
         " * Generated from names.txt and full/names.txt by tools/ws2h.py.",
         " * Do not edit.",
         " */",
         "",
         '#include "Workspace.h"',
         ""]
    for var, table in (("ws_demo_fields", demo), ("ws_full_fields", full)):
        c += ["const wsfields_t %s =" % var, "{"]
        for n in names:
            value = "0x%05Xu" % table[n][0] if n in table else "WS_NONE"
            c.append("  %-9s /* %s */" % (value + ",", n))
        c += ["};", ""]

    open(os.path.join(out, "Workspace.h"), "w").write("\n".join(h))
    open(os.path.join(out, "Workspace.c"), "w").write("\n".join(c))


if __name__ == "__main__":
    main()
