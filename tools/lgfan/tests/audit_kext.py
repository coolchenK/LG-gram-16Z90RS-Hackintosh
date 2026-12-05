#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# audit_kext.py — Strict Mach-O, FPU/SSE, kmod_info, Info.plist, and symbol audit for LGGramFan.kext.

import plistlib
import re
import struct
import subprocess
import sys
from pathlib import Path

SSE_FPU_RE = re.compile(
    r"(xmm|ymm|zmm|mm[0-7]|\b("
    r"movss|movsd|movaps|movups|movdqa|movdqu|movlps|movhps|movlpd|movhpd|"
    r"addss|addsd|subss|subsd|mulss|mulsd|divss|divsd|sqrtss|sqrtsd|"
    r"ucomiss|ucomisd|comiss|comisd|xorps|xorpd|pxor|andps|andpd|orps|orpd|"
    r"cvtsi2ss|cvtsi2sd|cvtss2si|cvtsd2si|cvttss2si|cvttsd2si|cvtss2sd|cvtsd2ss|"
    r"fld|fst|fstp|fild|fist|fistp|fadd|fsub|fmul|fdiv|fxsave|fxrstor|ldmxcsr|stmxcsr"
    r")\b)",
    re.IGNORECASE,
)


def run(cmd):
    return subprocess.check_output(cmd, text=True)


def audit_plist(plist_path: Path):
    print("=== 1. Info.plist lint & contract check ===")
    out = run(["plutil", "-lint", str(plist_path)]).strip()
    print(out)
    data = plistlib.loads(plist_path.read_bytes())
    assert data["CFBundleIdentifier"] == "com.lggram.LGGramFan", "CFBundleIdentifier mismatch"
    assert data["CFBundleExecutable"] == "LGGramFan", "CFBundleExecutable mismatch"
    assert data["CFBundleVersion"] == "0.3.2", f"Expected CFBundleVersion 0.3.2, got {data['CFBundleVersion']}"
    assert data["CFBundleShortVersionString"] == "0.3.2", (
        f"Expected CFBundleShortVersionString 0.3.2, got {data['CFBundleShortVersionString']}"
    )
    assert data["OSBundleRequired"] == "Root", "OSBundleRequired must be Root"
    pers = data["IOKitPersonalities"]["LGGramFan"]
    assert pers["IOProviderClass"] == "IOACPIPlatformDevice"
    assert pers["IONameMatch"] == "LGEX0820"
    assert pers["IOClass"] == "LGGramFan"
    assert pers["IOUserClientClass"] == "LGGramFanUserClient"
    assert pers["IOMatchCategory"] == "LGGramFan"
    libs = data["OSBundleLibraries"]
    expected_libs = {
        "as.vit9696.Lilu": "1.2.0",
        "as.vit9696.VirtualSMC": "1.0.0",
        "com.apple.iokit.IOACPIFamily": "1.0.0d1",
        "com.apple.iokit.IOPCIFamily": "2.9",
        "com.apple.kpi.bsd": "12.0.0",
        "com.apple.kpi.iokit": "12.0.0",
        "com.apple.kpi.libkern": "12.0.0",
        "com.apple.kpi.mach": "12.0.0",
        "com.apple.kpi.unsupported": "12.0.0",
    }
    assert libs == expected_libs, f"OSBundleLibraries mismatch: {libs}"
    print("PASS: Info.plist personality & OSBundleLibraries verified")
    return data["CFBundleIdentifier"], data["CFBundleVersion"]


def audit_zero_sse(bin_path: Path):
    print("=== 2. Zero FPU/SSE instruction check (objdump -d) ===")
    disasm = run(["xcrun", "objdump", "-d", str(bin_path)])
    hits = []
    for line in disasm.splitlines():
        if "\t" not in line:
            continue
        # Inspect instruction mnemonic + operands (skip symbol headers)
        parts = line.split("\t")
        if len(parts) < 3:
            continue
        insn = "\t".join(parts[2:])
        if SSE_FPU_RE.search(insn):
            hits.append(line.strip())
    if hits:
        print(f"FAIL: Found {len(hits)} FPU/SSE instructions:")
        for h in hits[:30]:
            print("  ", h)
        sys.exit(1)
    insn_count = sum(1 for l in disasm.splitlines() if len(l.split("\t")) >= 3)
    print(f"PASS: 0 FPU/SSE instructions across {insn_count} disassembled instructions")


def audit_kmod_info(bin_path: Path, expected_id: str, expected_ver: str):
    print("=== 3. kmod_info struct verification ===")
    nm_out = run(["nm", "-g", str(bin_path)])
    kmod_addr = None
    for line in nm_out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == "_kmod_info":
            kmod_addr = int(parts[0], 16)
            break
    assert kmod_addr is not None, "FAIL: _kmod_info symbol not exported"

    # Locate __DATA,__data section file offset & vmaddr via otool -l
    otool_out = run(["otool", "-l", str(bin_path)])
    sec_addr = sec_off = sec_size = None
    lines = otool_out.splitlines()
    for i, line in enumerate(lines):
        if "sectname __data" in line and i + 1 < len(lines) and "segname __DATA" in lines[i + 1]:
            for j in range(i + 2, min(i + 10, len(lines))):
                toks = lines[j].split()
                if len(toks) >= 2 and toks[0] == "addr":
                    sec_addr = int(toks[1], 16)
                elif len(toks) >= 2 and toks[0] == "size":
                    sec_size = int(toks[1], 16)
                elif len(toks) >= 2 and toks[0] == "offset":
                    sec_off = int(toks[1], 10)
            break
    assert sec_addr is not None and sec_off is not None and sec_size is not None
    assert sec_addr <= kmod_addr < sec_addr + sec_size

    raw = bin_path.read_bytes()
    file_off = sec_off + (kmod_addr - sec_addr)
    # struct kmod_info_t (x86_64):
    # 0x00 next (8), 0x08 info_version (4), 0x0c id (4), 0x10 name[64], 0x50 version[64], ...
    info_ver, kmod_id = struct.unpack_from("<ii", raw, file_off + 8)
    name = raw[file_off + 0x10 : file_off + 0x50].split(b"\x00", 1)[0].decode("ascii")
    ver = raw[file_off + 0x50 : file_off + 0x90].split(b"\x00", 1)[0].decode("ascii")
    print(f"  _kmod_info @ 0x{kmod_addr:x}: info_version={info_ver} id={kmod_id} name='{name}' version='{ver}'")
    assert info_ver == 1, f"Unexpected kmod info_version: {info_ver}"
    assert name == expected_id, f"kmod_info.name '{name}' != '{expected_id}'"
    assert ver == expected_ver, f"kmod_info.version '{ver}' != '{expected_ver}'"
    print("PASS: _kmod_info name & version match Info.plist")


def audit_symbols(bin_path: Path, kdk_ext: Path, lilu_kext: Path, vsmc_kext: Path, ref_kext: Path):
    print("=== 4. Complete undefined symbol audit (nm -u) ===")
    sources = [
        ("com.apple.kpi.bsd", kdk_ext / "System.kext/PlugIns/BSDKernel.kext/BSDKernel", True),
        ("com.apple.kpi.iokit", kdk_ext / "System.kext/PlugIns/IOKit.kext/IOKit", True),
        ("com.apple.kpi.libkern", kdk_ext / "System.kext/PlugIns/Libkern.kext/Libkern", True),
        ("com.apple.kpi.mach", kdk_ext / "System.kext/PlugIns/Mach.kext/Mach", True),
        ("com.apple.kpi.unsupported", kdk_ext / "System.kext/PlugIns/Unsupported.kext/Unsupported", True),
        ("com.apple.iokit.IOACPIFamily", kdk_ext / "IOACPIFamily.kext/Contents/MacOS/IOACPIFamily", False),
        ("com.apple.iokit.IOPCIFamily", kdk_ext / "IOPCIFamily.kext/Contents/MacOS/IOPCIFamily", False),
        ("as.vit9696.Lilu", lilu_kext / "Contents/MacOS/Lilu", False),
        ("as.vit9696.VirtualSMC", vsmc_kext / "Contents/MacOS/VirtualSMC", False),
    ]

    sym_map = {}
    for label, path, is_kpi in sources:
        out = run(["nm", "-g", str(path)])
        for line in out.splitlines():
            line = line.strip()
            if not line:
                continue
            if "(indirect for" in line:
                sym = line.split()[1]
                sym_map.setdefault(sym, []).append(label)
                continue
            parts = line.split()
            if len(parts) == 2 and is_kpi and parts[0] in ("U", "I"):
                sym_map.setdefault(parts[1], []).append(label)
            elif len(parts) >= 3 and parts[1] in ("T", "S", "D", "B", "A", "I"):
                sym_map.setdefault(parts[2], []).append(label)

    undef = [l.strip() for l in run(["nm", "-u", str(bin_path)]).splitlines() if l.strip()]
    missing = []
    by_src = {}
    for sym in undef:
        srcs = sym_map.get(sym)
        if not srcs:
            missing.append(sym)
        else:
            by_src.setdefault(srcs[0], []).append(sym)

    print(f"Total undefined symbols: {len(undef)}")
    for label, _, _ in sources:
        syms = by_src.get(label, [])
        if not syms:
            continue
        non_res = [s for s in syms if "_RESERVED" not in s]
        print(f"  {label}: {len(syms)} total ({len(non_res)} non-_RESERVED)")
        if label not in ("com.apple.kpi.iokit", "com.apple.kpi.libkern"):
            for s in non_res:
                print(f"    {s}")

    # Highlight C++ runtime / VirtualSMC / forbidden-float check
    ref_undef = set(
        l.strip()
        for l in run(["nm", "-u", str(ref_kext / "Contents/MacOS/SMCBatteryManager")]).splitlines()
        if l.strip()
    )
    key_syms = [
        s for s in undef
        if any(tok in s for tok in ("VirtualSMC", "__Zn", "__Zd", "qsort", "evector", "rdmsr", "encodeFp", "encodeSp", "IOACPI", "IOPCI"))
    ]
    print("Key C++ / VirtualSMC / ACPI / PCI / MSR symbols (compared vs SMCBatteryManager):")
    for s in sorted(key_syms):
        in_ref = "also in SMCBatteryManager" if s in ref_undef else "LGGramFan-specific"
        print(f"  {s}  [{sym_map.get(s, ['MISSING'])[0]}] ({in_ref})")

    forbidden = [s for s in undef if any(bad in s for bad in ("encodeFp", "encodeSp", "decodeFp", "decodeSp", "chkstk_darwin"))]
    if forbidden:
        print("FAIL: Forbidden FP/userspace symbols imported:")
        for f in forbidden:
            print("  ", f)
        sys.exit(1)

    if missing:
        print(f"FAIL: {len(missing)} unresolved symbols:")
        for m in missing:
            print("  ", m)
        sys.exit(1)

    print("PASS: 100% of undefined symbols verified against Sequoia 15.8.2 KPIs + IOACPIFamily + Lilu + VirtualSMC")


def main():
    if len(sys.argv) != 6:
        print(f"Usage: {sys.argv[0]} <kext_bundle> <kdk_ext_dir> <lilu_kext> <vsmc_kext> <smcbatt_kext>")
        sys.exit(2)
    kext = Path(sys.argv[1])
    kdk_ext = Path(sys.argv[2])
    lilu_kext = Path(sys.argv[3])
    vsmc_kext = Path(sys.argv[4])
    ref_kext = Path(sys.argv[5])

    bin_path = kext / "Contents/MacOS/LGGramFan"
    plist_path = kext / "Contents/Info.plist"
    exp_id, exp_ver = audit_plist(plist_path)
    audit_zero_sse(bin_path)
    audit_kmod_info(bin_path, exp_id, exp_ver)
    audit_symbols(bin_path, kdk_ext, lilu_kext, vsmc_kext, ref_kext)


if __name__ == "__main__":
    main()
