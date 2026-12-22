#!/usr/bin/env python3
"""Stage A2: compile the K1 generated code with clang into one static library (no runtime, no link to an exe).
Adapted from D:\\Kessen II\\tools\\build_game_clang.py (same flags, same toolchain: the clang 'compiler' folder shipped
with the Crimson Skies release, clang resource headers from D:\\Kessen II\\work\\s1\\clang-res, the guest ABI header
from K2's ps2xRuntime/include, read only). Changes: one set only (no overlays/audit/DLL mode), batches of 64 files
per translation unit as in K2, objects collected with lld-link /lib, jobs and priority for a half-busy machine.
usage: python -I tools/k1_build_clang.py [--jobs 4] [--limit N]    (--limit N: only the first N batches, a timing probe)
"""
import argparse, glob, os, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CS = r"D:\Crimson Skies - High Road to Revenge\dist\CrimsonSkiesRecomp-1.11.0-win64\compiler"
K2 = r"D:\Kessen II"
RES = os.path.join(K2, "work", "s1", "clang-res")
RES0 = RES
INC = os.path.join(K2, "external", "PS2Recomp", "ps2xRuntime", "include")
DEFS = ["-DNDEBUG", "-DWIN32", "-D_WINDOWS", "-DPS2_RUNTIME_LOGS=1", "-DPS2X_ENABLE_IOP_RPC_TRACE=1",
        "-DPLATFORM_DESKTOP", "-DGRAPHICS_API_OPENGL_33"]
FLAGS = ["--no-default-config", "--target=x86_64-pc-windows-msvc", "-resource-dir", RES, "-ffreestanding", "-nostdlibinc",
         "-fno-math-errno", "-fexceptions", "-fcxx-exceptions", "-std=c++20", "-O2", "-march=x86-64-v2",
         "-ffp-contract=off", "-fno-strict-aliasing", "-w"] + DEFS + ["-fms-runtime-lib=dll"]
BATCH = 64


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--out", default=None, help="output folder (default work/clang, or work/clang-dll with --dll)")
    ap.add_argument("--clang-dir", help="folder with clang.exe and lld-link.exe (default: the Crimson Skies release's compiler folder; "
                    "the release's pinned LLVM is work/llvm/clang-dir, tools/fetch-llvm.py)")
    ap.add_argument("--resource-dir", help="clang's resource folder (the one holding include/); default: K2's work/s1/clang-res")
    ap.add_argument("--runtime-include", help="the guest/runtime include tree (default: Kessen II's, byte-identical to this project's)")
    ap.add_argument("--dll", action="store_true", help="K2 DLL mode: -DPS2_GUEST_DLL, link one DLL with no imports (default: static lib)")
    a = ap.parse_args()
    global FLAGS, CS, RES, INC
    if a.clang_dir:
        CS = a.clang_dir
    if a.resource_dir:
        RES = a.resource_dir
    if a.runtime_include:
        INC = a.runtime_include
    FLAGS = [RES if f == RES0 else f for f in FLAGS]
    if a.dll:
        FLAGS = [f for f in FLAGS if f != "-fms-runtime-lib=dll"] + ["-DPS2_GUEST_DLL"]
        a.out = a.out or os.path.join(ROOT, "work", "clang-dll")
    a.out = a.out or os.path.join(ROOT, "work", "clang")
    gen = os.path.join(ROOT, "generated")
    clang = os.path.join(CS, "clang.exe")
    files = sorted(glob.glob(os.path.join(glob.escape(gen), "*.cpp")))
    od = os.path.join(a.out, "obj")
    os.makedirs(od, exist_ok=True)
    jobs = []
    for b in range(0, len(files), BATCH):
        i = b // BATCH
        src = os.path.join(od, "batch%04d.cpp" % i)
        obj = os.path.join(od, "batch%04d.obj" % i)
        with open(src, "w", encoding="utf-8") as f:
            f.write("".join('#include "%s"\n' % x.replace("\\", "/") for x in files[b:b + BATCH]))
        jobs.append((i, obj, [clang] + FLAGS + ["-c", src, "-o", obj, "-I" + gen, "-I" + INC]))
    if a.limit:
        jobs = jobs[:a.limit]
    print("[k1-clang] %d files, %d batches, %d jobs" % (len(files), len(jobs), a.jobs), flush=True)
    t0 = time.time()
    failed, done = [], [0]
    first_err = []

    def run(j):
        i, obj, cmd = j
        tb = time.time()
        p = subprocess.run(cmd, capture_output=True, text=True, creationflags=0x00004000)   # BELOW_NORMAL
        done[0] += 1
        if p.returncode:
            failed.append(i)
            if len(first_err) < 3:
                first_err.append((i, p.stderr[:3000]))
            print("FAIL batch %d" % i, flush=True)
        elif done[0] % 25 == 0 or a.limit:
            print("[k1-clang] %d/%d %.0fs (this batch %.0fs)" % (done[0], len(jobs), time.time() - t0, time.time() - tb), flush=True)

    with ThreadPoolExecutor(a.jobs) as ex:
        list(ex.map(run, jobs))
    for i, e in first_err:
        print("--- batch %d ---\n%s" % (i, e))
    print("[k1-clang] compiled in %.0fs, %d failed" % (time.time() - t0, len(failed)))
    if failed or a.limit:
        sys.exit(1 if failed else 0)
    objs = [j[1] for j in jobs]
    if a.dll:
        link_dll(a, clang, objs)
        return
    lib = os.path.join(a.out, "k1_generated.lib")
    rsp = os.path.join(a.out, "objs.rsp")
    open(rsp, "w").write("\n".join('"%s"' % o for o in objs))
    p = subprocess.run([os.path.join(CS, "lld-link.exe"), "/lib", "/OUT:" + lib, "@" + rsp], capture_output=True, text=True)
    print(p.stdout[-500:], p.stderr[-500:])
    print("[k1-clang] %s %d bytes" % (lib, os.path.getsize(lib)) if os.path.exists(lib) else "[k1-clang] lib not made")
    sys.exit(p.returncode)


def link_dll(a, clang, objs):
    """K2's DLL link (build_game_clang.py DLL_LINK_FLAGS): no entry point, no CRT, memcpy & co. from K2's guest support
    source (read only). Then a minimal PE check: x64, no import table, exports listed."""
    import struct
    support = os.path.join(a.out, "ps2_guest_dll_support.obj")
    src = os.path.join(os.path.dirname(INC), "guest", "ps2_guest_dll_support.cpp")
    p = subprocess.run([clang] + FLAGS + ["-funwind-tables", "-fasynchronous-unwind-tables", "-c", src, "-o", support],
                       capture_output=True, text=True)
    if p.returncode:
        sys.exit("support object failed: " + p.stderr[:2000])
    dll = os.path.join(a.out, "k1_game.dll")
    rsp = os.path.join(a.out, "objs.rsp")
    open(rsp, "w").write("\n".join('"%s"' % o for o in objs))
    t0 = time.time()
    p = subprocess.run([os.path.join(CS, "lld-link.exe"), "-dll", "-noentry", "-nodefaultlib", "-machine:x64", "-Brepro",
                        "-out:" + dll, "-implib:" + os.path.join(a.out, "k1_game.lib"), support, "@" + rsp],
                       capture_output=True, text=True)
    print("[k1-clang] link %.0fs rc=%d\n%s%s" % (time.time() - t0, p.returncode, p.stdout[-1500:], p.stderr[-1500:]))
    if p.returncode:
        sys.exit(1)
    d = open(dll, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    opt = pe + 24
    optsize = struct.unpack_from("<H", d, pe + 20)[0]
    dirs = [struct.unpack_from("<II", d, opt + 112 + 8 * i) for i in range(16)]
    secs = [struct.unpack_from("<IIII", d, opt + optsize + 40 * i + 8) for i in range(nsec)]
    def off(rva):
        for vs, va, rs, rp in secs:
            if va <= rva < va + max(vs, rs):
                return rp + rva - va
    e = off(dirs[0][0])
    nnames, names_rva = struct.unpack_from("<I", d, e + 24)[0], struct.unpack_from("<I", d, e + 32)[0]
    names = []
    for i in range(nnames):
        n = off(struct.unpack_from("<I", d, off(names_rva + 4 * i))[0])
        names.append(d[n:d.index(b"\0", n)].decode())
    print("[k1-clang] %s %d bytes; entry point rva 0x%x; import table %s; exception dir %s; exports %s" % (
        dll, len(d), struct.unpack_from("<I", d, opt + 16)[0], "PRESENT" if dirs[1][0] else "none",
        "present" if dirs[3][0] else "none", names))


if __name__ == "__main__":
    main()
