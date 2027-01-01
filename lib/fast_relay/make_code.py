#!/usr/bin/env python3
"""Turns relay.o into relay_code.h: the instructions of each program, and where the tables belong in them. `make kernel` calls it."""
import struct, sys
d = open(sys.argv[1], "rb").read()
shoff, = struct.unpack_from("<Q", d, 40); shnum, names = struct.unpack_from("<HH", d, 60)
sec = [struct.unpack_from("<IIQQQQIIQQ", d, shoff + 64 * i) for i in range(shnum)]
text = lambda s, at: d[s[4] + at:d.index(b"\0", s[4] + at)].decode()
by = {text(sec[names], s[0]): (i, s) for i, s in enumerate(sec)}
xi, x = by["xdp"]; mi, m = by["maps"]; sym = by[".symtab"][1]; strs = sec[sym[6]]
syms = [struct.unpack_from("<IBBHQQ", d, sym[4] + 24 * i) for i in range(sym[5] // 24)]
maps = sorted((s[4], text(strs, s[0])) for s in syms if s[3] == mi and s[1] & 15 == 1)
progs = [(text(strs, s[0]), s[4], s[5]) for s in syms if s[3] == xi and s[1] & 15 == 2]
rel = by[".relxdp"][1]
places = [(o, text(strs, syms[i >> 32][0])) for o, i in (struct.unpack_from("<QQ", d, rel[4] + 16 * k) for k in range(rel[5] // 16))]
out = ["/* Made from relay.bpf.c by `make kernel`. Do not edit. */", "static const struct { const char *name; u32 type, key, value, entries, flags; } table_defs[] = {"]
out += ['    {"%s", %d, %d, %d, %d, %d},' % ((n,) + struct.unpack_from("<5I", d, m[4] + at)) for at, n in maps] + ["};"]
order = [n for _, n in maps]
for n, at, size in progs:
    code = struct.unpack_from("<%dQ" % (size // 8), d, x[4] + at)
    out.append("static const u64 code_%s[] = {" % n)
    out += ["    " + " ".join("0x%xull," % c for c in code[i:i + 8]) for i in range(0, len(code), 8)] + ["};"]
    out.append("static const struct { u32 at, table; } places_%s[] = {%s{0xffffffffu, 0}};" % (n, "".join("{%d, %d}, " % ((o - at) // 8, order.index(t)) for o, t in places if at <= o < at + size)))
open(sys.argv[2], "w").write("\n".join(out) + "\n")
