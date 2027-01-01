"""Builds Gauntlet Dark Legacy DX from your own default.xbe and the code in src/ and netplay/.

usage: python build.py [--test] [--noise] [--iso]
  out/default.xbe is written. --test: rooms are opened from outside, by tools that write to memory (src/bf_room.c)
  --lan=1.2.3.4 with --test: the relay is there, port 7475, so that a real console finds it too
  --noise for tests: sines and the like are wrong in their last bits, as if another processor had calculated them. Made as out/noise.xbe
          (and dx-noise.iso); has to stay in step with the normal one
  out/console.xbe is the same with its own title number, for a hard disk; out/debug.xbe the same for a debug console
  --as=1  it takes itself for build 1, to try the way to a newer one
  --iso   also a test disc, dx.iso in the folder "discs" of config.json (a copy; your disc image is only read)

The game's code and data stay where they are. Ours goes into a new section behind them; some calls of the game go through ours."""
import hashlib, json, os, shutil, struct, subprocess, sys, zlib
from steady import steady
HERE = os.path.dirname(os.path.abspath(__file__)); C = json.load(open(os.path.join(HERE, "config.json")))
XBE_SHA = "0982be1a51a045af36032dc98e3a3af37fcadae9f103d1443bd480700a4c6e76"
BASE, NEW_VA, SECTION, SECTOR = 0x10000, 0xC01000, b"GDDX", 2048
FLAGS = ["/nologo", "/c", "/O2", "/G6", "/arch:SSE", "/Gy", "/GF", "/MT", "/W3", "/D_XBOX", "/DNDEBUG", "/DNP_MAX_PEERS=3", "/we4013"]
SOURCES = [("src/gd_start.c", []), ("src/gd_pads.c", []), ("src/gd_step.c", []), ("src/gd_lock.c", []), ("src/gd_saves.c", []), ("src/gd_draw.c", []), ("src/gd_screens.c", []), ("src/gd_room.c", []), ("src/gd_friends.c", []), ("src/gd_update.c", []), ("src/gd_score.c", []), ("src/online_latest.c", []), ("src/gd_sdk.c", []),
           ("netplay/game/online_net.c", []), ("netplay/game/online_store.c", []), ("netplay/game/online_netplay.cpp", ["/TP"])]
LIBS = ["xnet.lib", "xapilib.lib", "libcmt.lib"]
GAME = {"_GetLastError@0": 0xB38F5, "_SetLastError@4": 0xB391D, "__tls_index": 0x1A7D64}                                                                      # the game's own, for each thread
CALLS = {}
EDITS = {}
HOOKS = {**{a: (0x57060, "_gd_list") for a in (0x5753A, 0x57586, 0x57710, 0x57970, 0x57B61, 0x57D9A)},                 # heroes on the hard disk
         **{a: (0x75FA0, "_gd_entries") for a in (0x77C52, 0x77D8D, 0x7802D, 0x78198, 0x78343, 0x7846A)}, 0x7607A: (0x75F50, "_gd_freeFile"),
         0x786C9: (0x57CA0, "_gd_addFile"), 0x6B3F5: (0x56C30, "_gd_load"), 0x6918A: (0x56E20, "_gd_save"), 0x782B0: (0x57550, "_gd_create"),
         **{a: (0x575F0, "_gd_freeBytes") for a in (0x76E49, 0x78281)}, 0x17236: (0x57200, "_gd_possible"), **{a: (0x57CF0, "_gd_options") for a in (0x57DA7, 0x6B415)},
         0xB3883: (0x11C10, "_gd_main"), 0x96174: (0xC26A0, "_gd_swap@4"),   # the start of the game; the end of a frame
         0x11B76: (0x10F4A4, "_gd_XGetDevices@4"), 0x11BBA: (0x10F199, "_gd_XInputOpen@16"), 0x11BC6: (0x10F1FB, "_gd_XInputGetCapabilities@8"),
         0xABEAA: (0x10F447, "_gd_XInputSetState@8"),
         0x1157C: (0x10F4C6, "_gd_XGetDeviceChanges@12"), 0x115B0: (0x10F1EF, "_gd_XInputClose@4"), 0x115DB: (0x10F199, "_gd_XInputOpen@16"),      # the controllers: the game sees those of all consoles
         0x115F0: (0x10F1FB, "_gd_XInputGetCapabilities@8"), 0x11606: (0x10F3D8, "_gd_XInputGetState@8"),
         0xA9311: (0xB1B72, "_gd_clock"), 0x95FE2: (0xA9310, "_gd_wait"),       # its only clock; the wait at the end of a frame
         0x2F5EE: (0xABED0, "_gd_step"),                                        # once a frame, just before it looks at the controllers
         0x604D4: (0x5E830, "_gd_menuShow"), 0x604DC: (0x5F470, "_gd_menuChoice"),              # the game's own menus: ours are on the one of the title
         **{a: (0xB1750, "_gd_movie") for a in (0x16F8B, 0x1BA92, 0x1BAAD, 0x1BACE)}}
TABLES = {}
TEST_HOOKS = {}
RECORD_HOOKS = {}
JUMPS = {0x78526: ("8b940800dfbc00", "_gd_usedFile")}
DATA, BSS, WRITE, CODE = 0x40, 0x80, 0x80000000, 0x20
up = lambda n, a: (n + a - 1) & ~(a - 1)
class Refused(Exception): pass

class Obj:
    def __init__(self, d, src):
        self.src = src; self.secs = []; self.syms = {}
        _, ns, _, sp, n, opt, _ = struct.unpack_from("<HHIIIHH", d); st = sp + n * 18; i = 0
        name = lambda b: d[(o := st + struct.unpack("<I", b[4:])[0]):d.index(b"\0", o)].decode() if b[:4] == b"\0" * 4 else b.rstrip(b"\0").decode()
        while i < n:
            nm, v, s, ty, cl, ax = struct.unpack_from("<8sIhHBB", d, sp + i * 18)
            self.syms[i] = dict(name=name(nm), value=v, sec=s, func=ty == 0x20, cls=cl); i += 1 + ax
        for k in range(ns):
            nm, _, _, size, raw, rel, _, nr, _, ch = struct.unpack_from("<8s6IHHI", d, 20 + opt + k * 40)
            if ch & 0x01000000: raise Refused(f"{src}: too many relocations in one section")
            self.secs.append(dict(name=nm.rstrip(b"\0").decode(), size=size, ch=ch, data=b"\0" * size if ch & BSS or not raw else d[raw:raw + size],
                                  rels=[struct.unpack_from("<IIH", d, rel + r * 10) for r in range(nr)], align=1 << max(0, ((ch >> 20) & 15) - 1), va=None))

def members(path):
    """the files in a library"""
    d = open(path, "rb").read(); o = 8; longn = b""
    while o < len(d):
        n, size = d[o:o + 16].decode().rstrip(), int(d[o + 48:o + 58]); b = d[o + 60:o + 60 + size]; o += 60 + size + (size & 1)
        if n == "//": longn = b
        elif n != "/": yield (longn[int(n[1:]):].split(b"\0")[0].decode() if n[0] == "/" else n.rstrip("/")).split("\\")[-1], b

def compile(src, flags):
    x = C["xdk"]; b = os.path.join(x, "bin"); dst = os.path.join(HERE, "out", "obj"); os.makedirs(dst, exist_ok=True); obj = os.path.join(dst, os.path.basename(src) + ".obj")
    env = dict(os.environ, INCLUDE=os.path.join(x, "include"), PATH=os.path.join(b, "vc71") + ";" + b + ";" + os.environ["PATH"])
    r = subprocess.run([os.path.join(b, "vc71", "CL.Exe"), *FLAGS, *flags, "/I" + os.path.join(HERE, "netplay", "game"), "/Fo" + obj, os.path.join(HERE, src)], env=env, capture_output=True, text=True)
    text = "\n".join(l for l in (r.stdout + r.stderr).splitlines() if ":" in l)
    if text := "\n".join(l for l in text.splitlines() if "C4244" not in l): print(text)
    if r.returncode: raise Refused(f"{src} does not compile")
    return Obj(open(obj, "rb").read(), os.path.basename(src))

class Program:
    def __init__(self, test, noise=False, record=False):
        self.xbe = open(C["xbe"], "rb").read(); self.hooks = {**HOOKS, **(TEST_HOOKS if test else {}), **(RECORD_HOOKS if record else {})}
        if hashlib.sha256(self.xbe).hexdigest() != XBE_SHA: raise Refused("default.xbe is not the supported one (USA)")
        u = lambda o: struct.unpack_from("<I", self.xbe, o)[0]; self.xsecs = [struct.unpack_from("<5I", self.xbe, u(0x120) - BASE + i * 56) for i in range(u(0x11C))]
        self.imports = {}; slot = 0x114140
        while (v := struct.unpack("<I", self.read(slot, 4))[0]): self.imports[v & 0x7FFFFFFF] = slot; slot += 4
        ours = [compile(s, f + (["/DGD_TEST"] if test else [])) for s, f in SOURCES + ([("src/gd_record.c", SOURCES[0][1])] if record else [])]; self.defs = {}; self.kernel = {}; self.stubs = {}; self.more = {}
        for o in ours:
            for s in o.syms.values():
                if s["cls"] == 2 and (s["sec"] > 0 or s["value"]):
                    if s["sec"] <= 0: raise Refused(f"{o.src}: give {s['name']} an initial value or make it static")
                    if s["name"] in self.defs and s["name"].startswith(("_gd_", "_online_")): raise Refused(f"{s['name']} is defined twice")
                    self.defs.setdefault(s["name"], (o, s))
        lib = os.path.join(C["xdk"], "lib")
        for l in LIBS:
            for n, b in members(os.path.join(lib, l)):
                if b[:4] == b"\0\0\xff\xff": continue
                o = Obj(b, n)
                for s in o.syms.values():
                    if s["cls"] == 2 and s["sec"] > 0: self.defs.setdefault(s["name"], (o, s))
        for n, b in members(os.path.join(lib, "xboxkrnl.lib")):
            if b[:4] == b"\0\0\xff\xff": ordinal, kind = struct.unpack_from("<HH", b, 16); self.kernel[b[20:].split(b"\0")[0].decode()] = ordinal, kind & 3
        todo = [self.defs[n] for n in self.wanted()]; va = NEW_VA + 16; kept = []; literal = {}; missing = []
        while todo:
            o, s = todo.pop(0); sec = o.secs[s["sec"] - 1]
            if sec["va"] is not None: continue
            if s["name"].startswith(("??_C@", "__real@")):
                if s["name"] in literal: sec["va"] = literal[s["name"]]; continue
                literal[s["name"]] = up(va, max(4, sec["align"]))
            va = up(va, max(16 if sec["ch"] & CODE else 4, sec["align"])); sec["va"] = va; va += sec["size"]; kept.append((o, sec))
            for _, i, _ in sec["rels"]:
                try: p = self.place(o, o.syms[i])
                except Refused as e: missing.append(str(e)); continue
                if type(p) is tuple: todo.append(p)
        if missing: raise Refused("\n".join(sorted(set(missing))))
        for n in self.stubs: self.stubs[n] = va = up(va, 8); va += 6
        va = up(va, 16); table = va
        for k in self.more: self.more[k] = va; va += 4
        image = bytearray(va - NEW_VA); image[:11] = b"GAUNTLET DX"
        for n, at in self.stubs.items(): image[at - NEW_VA:at - NEW_VA + 6] = b"\xFF\x25" + struct.pack("<I", self.slot(self.kernel[n][0]))
        for k, at in self.more.items(): struct.pack_into("<I", image, at - NEW_VA, k)
        print("kernel functions the game does not have:", *self.more)
        for o, sec in kept:
            body = bytearray(sec["data"])
            for off, i, t in sec["rels"]:
                if t not in (6, 0x14): raise Refused(f"{o.src}: relocation type {t:#x} for {o.syms[i]['name']}")
                p = self.place(o, o.syms[i]); to = self.at(p) if type(p) is tuple else p; old = struct.unpack_from("<I", body, off)[0]
                struct.pack_into("<I", body, off, (old + to - (sec["va"] + off + 4 if t == 0x14 else 0)) & 0xFFFFFFFF)
            image[sec["va"] - NEW_VA:sec["va"] - NEW_VA + sec["size"]] = body
        for quiet in ([False, True] if noise else [False]):                         # the build number is that of the normal one
            here, tail, self.steady, count = steady(self.read(self.xsecs[0][1], self.xsecs[0][4]), self.xsecs[0][1], [self.xbe[s[3]:s[3] + s[4]] for s in self.xsecs[1:] if s[1] in (0x114140, 0x116320)], NEW_VA + len(image), [(a, len(b)) for a, b in self.changes().items()], quiet)
            whole = image + bytes(here - NEW_VA - len(image)) + tail
            if not quiet: number = struct.pack("<I", zlib.crc32(whole) & 0x7FFFFFFF)
        print("steady:", ", ".join(f"{n} {m}" for m, n in count.items()) + f"; {len(tail)} bytes"); image = bytearray(whole)
        a = self.at(self.defs["_gd_build"]) - NEW_VA; image[a:a + 4] = number; a = self.at(self.defs["_gd_kernel"]) - NEW_VA; struct.pack_into("<2I", image, a, table, len(self.more)); self.image = bytes(image)
        self.symbols = {n[1:]: self.at(p) for n, p in self.defs.items() if (n == "_gd" or n.startswith("_gd_")) and p[0].secs[p[1]["sec"] - 1]["va"]}
        parts = {}
        for o, sec in kept: parts[o.src] = parts.get(o.src, 0) + sec["size"]
        print(f"new section {len(image)} bytes; biggest:", ", ".join(f"{n} {s}" for n, s in sorted(parts.items(), key=lambda x: -x[1])[:6]))

    def wanted(self):
        r = [n for n in self.defs if n.startswith("_gd_")]
        if len([1 for n in CALLS if self.stub(n) in self.defs]) != len(CALLS): raise Refused("no function of ours for " + ", ".join(n for n in CALLS if self.stub(n) not in self.defs))
        return r

    def stub(self, n): return next((d for d in self.defs if d.startswith(f"_gd_{n}@")), None)

    @staticmethod
    def at(p): return p[0].secs[p[1]["sec"] - 1]["va"] + p[1]["value"]

    def place(self, o, s):
        """an address of the game, or (object, symbol)"""
        n = s["name"]
        if n == "__fltused": return 0x9875
        if n in GAME: return GAME[n]
        if s["sec"] > 0: return o, s
        if n in self.defs: return self.defs[n]
        slot = n.startswith("__imp_"); k = n[6:] if slot else n; number, kind = self.kernel.get(k, (None, 0))
        if number is None: raise Refused(f"{o.src}: {n} is not known")
        if not slot and not kind: self.slot(number); return self.stubs.setdefault(n, 0)
        return self.slot(number)

    def slot(self, number):
        """where the kernel's function is found: the game's own table, or for those that the game never needed one of ours, which src/gd_start.c fills in"""
        return self.imports[number] if number in self.imports else self.more.setdefault(number, 0)

    def read(self, va, n):
        for _, v, _, ro, rs in self.xsecs:
            if v <= va and va + n <= v + rs: return self.xbe[ro + va - v:ro + va - v + n]

    def patches(self): return {**self.changes(), **self.steady}

    def changes(self):
        out = {}
        for n, (was, places) in CALLS.items():
            to = self.at(self.defs[self.stub(n)])
            for a in places:
                if self.read(a, 5) != b"\xE8" + struct.pack("<I", (was - a - 5) & 0xFFFFFFFF): raise Refused(f"{a:#x} does not call {n}")
                out[a] = b"\xE8" + struct.pack("<I", (to - a - 5) & 0xFFFFFFFF)
        for a, (was, n) in self.hooks.items():
            if self.read(a, 5) != b"\xE8" + struct.pack("<I", (was - a - 5) & 0xFFFFFFFF): raise Refused(f"{a:#x} does not call {was:#x}")
            out[a] = b"\xE8" + struct.pack("<I", (self.at(self.defs[n]) - a - 5) & 0xFFFFFFFF)
        for a, (was, n) in TABLES.items():
            if self.read(a, 4) != struct.pack("<I", was): raise Refused(f"{a:#x} is not {was:#x}")
            out[a] = struct.pack("<I", self.at(self.defs[n]))
        for a, (was, new) in EDITS.items():
            if self.read(a, len(was) // 2).hex() != was: raise Refused(f"{a:#x} is not what it should be")
            out[a] = bytes.fromhex(new)
        for a, (was, n) in JUMPS.items():
            if self.read(a, len(was) // 2).hex() != was: raise Refused(f"{a:#x} is not what it should be")
            out[a] = b"\xE9" + struct.pack("<I", (self.at(self.defs[n]) - a - 5) & 0xFFFFFFFF) + b"\x90" * (len(was) // 2 - 5)
        return out

CONSOLE_TITLE = 0x47444C58                                                    # "GDLX", not the game's own: a save folder of its own

def write_xbe(p, console=False, debug=False):
    d = bytearray(p.xbe); u = lambda o: struct.unpack_from("<I", d, o)[0]; n, table = u(0x11C), u(0x120) - BASE; image = p.image
    heads = [list(struct.unpack_from("<9I20s", d, table + i * 56)) for i in range(n)]
    if max(h[1] + h[2] for h in heads) > NEW_VA: raise Refused("the image reaches into the new section")
    free = 0xA60; size = (n + 1) * 56; end = free + size + 16
    if any(d[free:end]) or end > 0x1000: raise Refused("no room in the header")
    struct.pack_into("<I", d, 0x108, up(end + 4, 4))
    raw = up(len(d), 0x1000); d += b"\0" * (raw - len(d)) + image; d += b"\0" * (up(len(d), 0x1000) - len(d))
    name = free + size; d[name:name + len(SECTION) + 1] = SECTION + b"\0"; refs = name + 12
    heads.append([0x7, NEW_VA, len(image), raw, len(image), BASE + name, 0, BASE + refs, BASE + refs + 2, b""])
    for a, b in p.patches().items():
        h = next(h for h in heads if h[1] <= a < h[1] + h[4]); d[h[3] + a - h[1]:h[3] + a - h[1] + len(b)] = b
    for i, h in enumerate(heads):
        h[9] = hashlib.sha1(struct.pack("<I", h[4]) + d[h[3]:h[3] + h[4]]).digest(); struct.pack_into("<9I20s", d, free + i * 56, *h)
    struct.pack_into("<I", d, 0x11C, n + 1); struct.pack_into("<I", d, 0x120, BASE + free); struct.pack_into("<I", d, 0x10C, up(NEW_VA + len(image), 0x20) - BASE)
    if console or debug:
        cert = u(0x118) - BASE; struct.pack_into("<I", d, cert + 8, CONSOLE_TITLE); d[cert + 0xC:cert + 0x5C] = "Gauntlet DX".encode("utf-16le").ljust(80, b"\0")
        struct.pack_into("<I", d, cert + 0x9C, u(cert + 0x9C) | 0xC0FFFFFF)     # may run from the hard disk; the low three bytes as in Jay's 720p patch, so that Proteus can put it on top
    if debug:                                                                   # the start and the kernel table are hidden with another key on a debug console
        struct.pack_into("<I", d, 0x128, u(0x128) ^ 0xA8FC57AB ^ 0x94859D4B); struct.pack_into("<I", d, 0x158, u(0x158) ^ 0x5B6D40B6 ^ 0xEFB1F152)
    return bytes(d)

def write_iso(xbe, name="dx.iso"):
    """the executable goes behind the end of the copy, and the directory entry is pointed at it"""
    iso = os.path.join(C["discs"], name); end = os.path.getsize(C["iso"])
    if os.path.abspath(iso) == os.path.abspath(C["iso"]): raise Refused("the test disc would be your own image")
    if not os.path.exists(iso): shutil.copyfile(C["iso"], iso + ".tmp"); os.replace(iso + ".tmp", iso)
    with open(iso, "r+b") as f:
        f.seek(0x10000 + 20); root, size = struct.unpack("<II", f.read(8)); f.seek(root * SECTOR); t = f.read(size); o = t.lower().index(b"default.xbe") - 14
        f.seek(end); f.write(xbe); f.truncate(up(end + len(xbe), 0x8000)); f.seek(root * SECTOR + o + 4); f.write(struct.pack("<II", end // SECTOR, len(xbe)))
    return iso

if __name__ == "__main__":
    try:
        for a in [a for a in sys.argv if a.startswith("--lan=")]:
            sys.argv.remove(a); ip = [str(int(x)) for x in a[6:].split(".")]
            if len(ip) != 4 or "--test" not in sys.argv: sys.exit(__doc__)
            FLAGS += ["/DGD_TEST_SERVER=" + ",".join(ip), "/DGD_TEST_PORT=7475"]
        for a in [a for a in sys.argv if a.startswith("--as=")]: sys.argv.remove(a); FLAGS += [f'/DGD_VERSION="{int(a[5:])}"']
        if set(sys.argv[1:]) - {"--test", "--iso", "--noise", "--record"}: sys.exit(__doc__)
        noise = "--noise" in sys.argv; p = Program("--test" in sys.argv, noise, "--record" in sys.argv); xbe = write_xbe(p); out = os.path.join(HERE, "out")
        if not noise: json.dump(p.symbols, open(os.path.join(out, "symbols.json"), "w"), indent=1)
        file = "noise.xbe" if noise else "default.xbe"; open(os.path.join(out, file), "wb").write(xbe); print("out/" + file, len(xbe), "bytes")
        for f, a in (("console", (True, False)), ("debug", (True, True))):
            if not noise: open(os.path.join(out, f + ".xbe"), "wb").write(write_xbe(p, *a))
        if "--iso" in sys.argv: print(write_iso(xbe, "dx-noise.iso" if noise else "dx.iso"))
    except Refused as e: sys.exit("REFUSED:\n" + str(e))
