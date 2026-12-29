"""Makes the game's sums come out the same on a console and in xemu, bit for bit: the campaign over a network only works that way.

- rsqrtss, rcpss, rcpps give a rough value on the console's processor and an exact one in xemu. They become a division, exact everywhere.
- sines and the like (fsin, fpatan, fyl2x ...) are calculated to 64 bits by the console and to fewer by xemu. Sines, tangents and arc tangents are
  rounded to a float, logarithms and powers to what the arithmetic is set to.
Each place gets a jump to a piece of code in our own section, which also holds the instructions that the jump covers."""
import re, struct
import capstone
ROUGH = {"rsqrtss", "rcpss", "rcpps"}; ANGLES = {"fsin", "fcos", "fsincos", "fptan", "fpatan"}; POWERS = {"fyl2x", "f2xm1"}
LIBRARY = 0xB7000                                                                    # the C library: it calculates to 64 bits inside and rounds at the end
LOW, HIGH = b"\x8D\x64\x24\xF0", b"\x8D\x64\x24\x10"                                # esp down and up by 16, flags untouched
ROUND = b"\x8D\x64\x24\xFC\xD9\x1C\x24\xD9\x04\x24\x8D\x64\x24\x04"                # st(0) as a float and back
NOISE = b"\x8D\x64\x24\xF4\xDB\x3C\x24\xF6\x14\x24\xDB\x2C\x24\x8D\x64\x24\x0C"    # tests: the last 8 of its 64 bits turned over, as if another processor had done it

def rough(name, b, ones):
    """1 / sqrt(source) or 1 / source; the rest of the register and all others stay as they are"""
    p = 3 if name != "rcpps" else 2; m = b[p]; mod, d, rm = m >> 6, m >> 3 & 7, m & 7; t = 0 if d else 1
    r = lambda a, c: bytes([0xC0 | a << 3 | c]); save, back = LOW + bytes([0x0F, 0x11, t << 3 | 4, 0x24]), bytes([0x0F, 0x10, t << 3 | 4, 0x24]) + HIGH
    one = lambda op: op + bytes([t << 3 | 5]) + struct.pack("<I", ones)
    if name == "rcpps":
        assert mod == 3 and rm == d; return save + one(b"\x0F\x28") + b"\x0F\x5E" + r(t, d) + b"\x0F\x28" + r(d, t) + back
    if name == "rsqrtss": first, by = b"\xF3\x0F\x51" + b[3:], r(t, d)                 # the root into the register itself, before esp moves
    elif mod == 3: first, by = b"" if rm == d else b"\xF3\x0F\x10" + r(d, rm), r(t, d)
    else:
        first = b""; by = bytearray(b[3:]); by[0] = by[0] & 0xC7 | t << 3
        if rm == 4 and by[1] & 7 == 4:                                                 # from the stack: it is 16 further away now
            disp = {0: 0, 1: struct.unpack("<b", bytes(by[2:3]))[0] if mod == 1 else 0, 2: struct.unpack("<i", bytes(by[2:6]))[0] if mod == 2 else 0}[mod]
            by = bytes([0x80 | t << 3 | 4, by[1]]) + struct.pack("<i", disp + 16)
    return first + save + one(b"\xF3\x0F\x10") + b"\xF3\x0F\x5E" + bytes(by) + b"\xF3\x0F\x10" + r(d, t) + back

def curve(name, b, ones, noise):
    fix = (NOISE if noise else b"") + (ROUND if name in ANGLES else b"\xD8\x0D" + struct.pack("<I", ones)); x = b"\xD9\xC9"
    return b + {"fsincos": fix + x + fix + x, "fptan": x + fix + x}.get(name, fix)

def steady(text, va, others, here, taken, noise=False):
    """text: the game's code at va; others: the sections with data; here: where the new code goes; taken: (address, size) of other changes.
    Returns the new code and {address: jump}"""
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.skipdata = True; ins = []
    for a, n, m, o in md.disasm_lite(text, va): ins.append((a, n, m, o))
    end = va + len(text); targets = {int(o, 16) for _, _, m, o in ins if (m[0] == "j" or m.startswith(("call", "loop"))) and re.fullmatch("0x[0-9a-f]+", o)}
    for d in others: targets.update(v for (v,) in struct.iter_unpack("<I", d[:len(d) // 4 * 4]) if va <= v < end)          # pointers to code
    for a, _, m, o in ins:                                                              # tables of jumps, which lie between the functions
        t = re.search(r"\*4 \+ (0x[0-9a-f]+)\]", o) if m == "jmp" else None; t = int(t[1], 16) if t else end
        while va <= t < end - 4 and va <= (v := struct.unpack_from("<I", text, t - va)[0]) < end and abs(v - a) < 0x10000: targets.add(v); t += 4
    ones = here = (here + 15) & ~15; tail = bytearray(struct.pack("<4f", 1, 1, 1, 1)); skipped = []; jumps = {}; count = {}; done = set(); wanted = ROUGH | ANGLES | POWERS
    busy = {x for a, n in taken for x in range(a, a + n)}; raw = lambda i: text[ins[i][0] - va:ins[i][0] - va + ins[i][1]]
    solid = lambda x: x[2][0] != "j" and x[2] not in ("ret", "int3", ".byte", "leave") and not x[2].startswith(("loop", "ret")) and (x[2] != "call" or x[1] == 5)      # a plain call can move
    leap = lambda x: x[2] == "jmp" and re.fullmatch("0x[0-9a-f]+", x[3])                # a plain jump may be the last one that moves
    for k in range(len(ins)):
        if ins[k][2] not in wanted or k in done: continue
        def fits(i, j): return i >= 0 and sum(x[1] for x in ins[i:j]) >= 5 and all(map(solid, ins[i:j - 1])) and (solid(ins[j - 1]) or leap(ins[j - 1])) and not any(x[0] in targets for x in ins[i + 1:j]) and not done & set(range(i, j)) and not any(x[0] + y in busy for x in ins[i:j] for y in range(x[1]))
        spans = [(i, i + n) for n in range(1, 6) for i in range(k, k - n, -1) if fits(i, i + n)]; pick = min(spans, key=lambda s: any(x[2] == "call" for x in ins[s[0]:s[1]]), default=None)
        if not pick and ins[k][2] in POWERS and ins[k][0] >= LIBRARY: skipped.append(hex(ins[k][0])); continue
        if not pick: raise ValueError("no room for a jump at " + "; ".join(f"{x[0]:#x} {x[2]} {x[3]}" for x in ins[k - 3:k + 4]))
        i, j = pick; at = here + len(tail); out = bytearray()
        for q in range(i, j):
            done.add(q); m = ins[q][2]
            if m == "call": out += b"\xE8" + struct.pack("<i", int(ins[q][3], 16) - (at + len(out) + 5)); continue
            if m == "jmp": out += b"\xE9" + struct.pack("<i", int(ins[q][3], 16) - (at + len(out) + 5)); continue
            if m in wanted: count[m] = count.get(m, 0) + 1
            out += rough(m, raw(q), ones) if m in ROUGH else curve(m, raw(q), ones, noise) if m in wanted else raw(q)
        a = ins[i][0]; n = sum(x[1] for x in ins[i:j]); out += b"\xE9" + struct.pack("<i", a + n - (at + len(out) + 5)); tail += out
        jumps[a] = b"\xE9" + struct.pack("<i", at - a - 5) + b"\x90" * (n - 5)
    if skipped: count["left in the C library: " + " ".join(skipped)] = len(skipped)
    return here, bytes(tail), jumps, count
