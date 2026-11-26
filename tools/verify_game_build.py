#!/usr/bin/env python3
"""Verify Primordialis AVX/SSE3 binaries against PrimordialisZH runtime assumptions.

Checks PE identity, PDB symbol resolution (via dbghelp.dll), and key disassembly invariants
for init_fonts, get_text_size, and draw_text so adapting to a new game build becomes a
deterministic checklist.
"""
from __future__ import annotations

import argparse
import ctypes
import ctypes.wintypes as wt
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

EXPECTED_BUILDS = {
    "primordialis_avx.exe": {
        "timestamp": 0xFC279CAB,
        "image_size": 0x00232000,
        "rvas": {
            "init_fonts": 0x414F0,
            "load_translations": 0x69BD0,
            "draw_text": 0x4A010,
            "get_text_size": 0x49D30,
            "get_keycode_name": 0x5B0D0,
        },
    },
    "primordialis_sse3.exe": {
        "timestamp": 0x5B974F2B,
        "image_size": 0x00234000,
        "rvas": {
            "init_fonts": 0x42690,
            "load_translations": 0x69D30,
            "draw_text": 0x4ADC0,
            "get_text_size": 0x4AA60,
            "get_keycode_name": 0x5C1E0,
        },
    },
}

REQUIRED_SYMBOLS = ("init_fonts", "load_translations", "draw_text", "get_text_size", "get_keycode_name")
IMAGE_FILE_MACHINE_AMD64 = 0x8664


class SYMBOL_INFO_BASE(ctypes.Structure):
    _fields_ = [
        ("SizeOfStruct", wt.ULONG),
        ("TypeIndex", wt.ULONG),
        ("Reserved", ctypes.c_uint64 * 2),
        ("Index", wt.ULONG),
        ("Size", wt.ULONG),
        ("ModBase", ctypes.c_uint64),
        ("Flags", wt.ULONG),
        ("Value", ctypes.c_uint64),
        ("Address", ctypes.c_uint64),
        ("Register", wt.ULONG),
        ("Scope", wt.ULONG),
        ("Tag", wt.ULONG),
        ("NameLen", wt.ULONG),
        ("MaxNameLen", wt.ULONG),
        ("Name", ctypes.c_char * 1),
    ]


class SYMBOL_INFO(ctypes.Structure):
    _fields_ = [
        ("SizeOfStruct", wt.ULONG),
        ("TypeIndex", wt.ULONG),
        ("Reserved", ctypes.c_uint64 * 2),
        ("Index", wt.ULONG),
        ("Size", wt.ULONG),
        ("ModBase", ctypes.c_uint64),
        ("Flags", wt.ULONG),
        ("Value", ctypes.c_uint64),
        ("Address", ctypes.c_uint64),
        ("Register", wt.ULONG),
        ("Scope", wt.ULONG),
        ("Tag", wt.ULONG),
        ("NameLen", wt.ULONG),
        ("MaxNameLen", wt.ULONG),
        ("Name", ctypes.c_char * 256),
    ]


def parse_pe(exe_path: Path) -> dict[str, object]:
    raw = exe_path.read_bytes()
    if raw[:2] != b"MZ":
        raise ValueError(f"{exe_path}: not a PE file")
    e_lfanew = struct.unpack_from("<I", raw, 0x3C)[0]
    if raw[e_lfanew : e_lfanew + 4] != b"PE\0\0":
        raise ValueError(f"{exe_path}: invalid PE signature")
    machine, num_sections, timestamp = struct.unpack_from("<HHI", raw, e_lfanew + 4)
    size_of_optional = struct.unpack_from("<H", raw, e_lfanew + 20)[0]
    opt_off = e_lfanew + 24
    magic = struct.unpack_from("<H", raw, opt_off)[0]
    if magic != 0x20B:
        raise ValueError(f"{exe_path}: expected PE32+ (64-bit), got magic {magic:#x}")
    image_base = struct.unpack_from("<Q", raw, opt_off + 24)[0]
    size_of_image = struct.unpack_from("<I", raw, opt_off + 56)[0]

    sections = []
    sec_off = opt_off + size_of_optional
    for idx in range(num_sections):
        off = sec_off + idx * 40
        name = raw[off : off + 8].rstrip(b"\0").decode("ascii", errors="replace")
        virt_size, virt_addr, raw_size, raw_ptr = struct.unpack_from("<IIII", raw, off + 8)
        sections.append((name, virt_addr, virt_size, raw_ptr, raw_size))

    return {
        "machine": machine,
        "timestamp": timestamp,
        "image_base": image_base,
        "image_size": size_of_image,
        "sections": sections,
        "raw": raw,
    }


def va_to_bytes(pe: dict[str, object], va: int, length: int) -> bytes | None:
    rva = va - int(pe["image_base"])
    raw: bytes = pe["raw"]  # type: ignore[assignment]
    for _name, virt_addr, virt_size, raw_ptr, raw_size in pe["sections"]:  # type: ignore[iterable]
        span = max(virt_size, raw_size)
        if virt_addr <= rva < virt_addr + span:
            file_off = raw_ptr + (rva - virt_addr)
            if file_off + length <= len(raw):
                return raw[file_off : file_off + length]
    return None


def resolve_symbols_via_dbghelp(
    exe_path: Path, pdb_dir: Path, image_base: int, image_size: int
) -> dict[str, tuple[int, int]]:
    dbghelp = ctypes.WinDLL("dbghelp")
    dbghelp.SymSetOptions.argtypes = [wt.DWORD]
    dbghelp.SymSetOptions.restype = wt.DWORD
    dbghelp.SymInitialize.argtypes = [wt.HANDLE, wt.LPCSTR, wt.BOOL]
    dbghelp.SymInitialize.restype = wt.BOOL
    dbghelp.SymLoadModuleEx.argtypes = [
        wt.HANDLE, wt.HANDLE, wt.LPCSTR, wt.LPCSTR, ctypes.c_uint64, wt.DWORD, ctypes.c_void_p, wt.DWORD
    ]
    dbghelp.SymLoadModuleEx.restype = ctypes.c_uint64
    dbghelp.SymFromName.argtypes = [wt.HANDLE, wt.LPCSTR, ctypes.POINTER(SYMBOL_INFO)]
    dbghelp.SymFromName.restype = wt.BOOL
    dbghelp.SymCleanup.argtypes = [wt.HANDLE]
    dbghelp.SymCleanup.restype = wt.BOOL

    handle = wt.HANDLE(0x5A48)
    dbghelp.SymSetOptions(0x00000002 | 0x00000200)  # SYMOPT_UNDNAME | SYMOPT_FAIL_CRITICAL_ERRORS
    if not dbghelp.SymInitialize(handle, str(pdb_dir).encode("mbcs"), False):
        raise RuntimeError(f"SymInitialize failed for {exe_path.name}")
    try:
        base = dbghelp.SymLoadModuleEx(
            handle, None, str(exe_path).encode("mbcs"), None, image_base, image_size, None, 0
        )
        if not base:
            raise RuntimeError(f"SymLoadModuleEx failed for {exe_path.name}")
        resolved: dict[str, tuple[int, int]] = {}
        for name in REQUIRED_SYMBOLS:
            info = SYMBOL_INFO()
            info.SizeOfStruct = ctypes.sizeof(SYMBOL_INFO_BASE)
            info.MaxNameLen = 255
            if dbghelp.SymFromName(handle, name.encode("ascii"), ctypes.byref(info)) and info.Address:
                resolved[name] = (int(info.Address), int(info.Size))
        return resolved
    finally:
        dbghelp.SymCleanup(handle)


def disassemble_range(objdump: str, exe_path: Path, start: int, size: int) -> str:
    stop = start + max(size, 64)
    proc = subprocess.run(
        [
            objdump, "-d", "-Mintel", "--no-show-raw-insn",
            f"--start-address={start:#x}", f"--stop-address={stop:#x}",
            str(exe_path),
        ],
        capture_output=True, text=True, errors="replace", check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"objdump failed on {exe_path.name}: {proc.stderr.strip()}")
    return proc.stdout


def extract_rip_floats(pe: dict[str, object], disasm: str) -> set[float]:
    values: set[float] = set()
    for match in re.finditer(r"#\s*(0x[0-9a-fA-F]+)", disasm):
        va = int(match.group(1), 16)
        raw = va_to_bytes(pe, va, 16)
        if raw is not None:
            values.update(struct.unpack("<4f", raw))
        else:
            raw4 = va_to_bytes(pe, va, 4)
            if raw4 is not None:
                values.add(struct.unpack("<f", raw4)[0])
    return values


def verify_binary(game_dir: Path, exe_name: str, pdb_dir: Path, objdump: str) -> bool:
    exe_path = game_dir / exe_name
    if not exe_path.is_file():
        print(f"ERROR: missing {exe_path}")
        return False

    pe = parse_pe(exe_path)
    expected = EXPECTED_BUILDS[exe_name]
    ok = True
    ts_match = pe["timestamp"] == expected["timestamp"]
    size_match = pe["image_size"] == expected["image_size"]
    print(f"== {exe_name} ==")
    print(
        f"  PE: machine={pe['machine']:#x} timestamp={pe['timestamp']:#010x} "
        f"image_size={pe['image_size']:#010x} "
        f"[{'MATCHES beta.7 gate' if (ts_match and size_match) else 'NEW/DIFFERENT BUILD'}]"
    )
    if pe["machine"] != IMAGE_FILE_MACHINE_AMD64:
        print("  FAIL: expected AMD64 binary")
        return False

    symbols = resolve_symbols_via_dbghelp(
        exe_path, pdb_dir, int(pe["image_base"]), int(pe["image_size"])
    )
    for name in REQUIRED_SYMBOLS:
        if name not in symbols:
            print(f"  FAIL: missing symbol {name}")
            ok = False
            continue
        addr, sym_size = symbols[name]
        rva = addr - int(pe["image_base"])
        exp_rva = expected["rvas"][name]  # type: ignore[index]
        rva_note = "matches" if rva == exp_rva else f"differs from beta.7 ({exp_rva:#x})"
        print(f"  SYM {name:18s}: rva={rva:#08x} size={sym_size:4d} ({rva_note})")

    if not all(name in symbols for name in ("init_fonts", "get_text_size", "draw_text")):
        return False

    # 1. init_fonts: 0x7000 per-font char_data table and 4096x2048 atlas.
    init_addr, init_size = symbols["init_fonts"]
    init_asm = disassemble_range(objdump, exe_path, init_addr, init_size)
    has_7000 = "0x7000" in init_asm
    has_4096 = "0x1000" in init_asm
    has_2048 = "0x800" in init_asm
    print(f"  CHECK init_fonts: char_data_0x7000={has_7000} atlas_4096={has_4096} atlas_2048={has_2048}")
    ok = ok and has_7000 and has_4096 and has_2048

    # 2. get_text_size: signed byte indexing (movsx) and xadvance (+0x10) reads.
    gts_addr, gts_size = symbols["get_text_size"]
    gts_asm = disassemble_range(objdump, exe_path, gts_addr, gts_size)
    gts_movsx = len(re.findall(r"\bmovsx\b", gts_asm))
    gts_xadv = len(re.findall(r"\+0x10\]", gts_asm))
    gts_ok = gts_movsx >= 2 and gts_xadv >= 2
    print(f"  CHECK get_text_size: movsx_count={gts_movsx} xadvance_reads={gts_xadv} ok={gts_ok}")
    ok = ok and gts_ok

    # 3. draw_text: signed byte indexing, 2-byte decode (0x1f / 0x3f / shl 6), and fixed UV 1/4096, 1/2048.
    dt_addr, dt_size = symbols["draw_text"]
    dt_asm = disassemble_range(objdump, exe_path, dt_addr, dt_size)
    dt_movsx = bool(re.search(r"\bmovsx\b", dt_asm))
    dt_decode = ("0x1f" in dt_asm) and ("0x3f" in dt_asm) and bool(re.search(r"\bshl\b.*,0x6\b", dt_asm))
    dt_floats = extract_rip_floats(pe, dt_asm)
    has_uv_x = any(abs(v - (1.0 / 4096.0)) < 1e-8 for v in dt_floats)
    has_uv_y = any(abs(v - (1.0 / 2048.0)) < 1e-8 for v in dt_floats)
    dt_ok = dt_movsx and dt_decode and has_uv_x and has_uv_y
    print(
        f"  CHECK draw_text: movsx={dt_movsx} two_byte_decode={dt_decode} "
        f"uv_1_4096={has_uv_x} uv_1_2048={has_uv_y} ok={dt_ok}"
    )
    ok = ok and dt_ok

    if not (ts_match and size_match):
        print("  NOTE: binary differs from pinned beta.7 gate; update RVAs/timestamps after in-game check.")
    return ok


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify Primordialis EXE/PDB assumptions for PrimordialisZH.")
    parser.add_argument(
        "--game-dir",
        type=Path,
        required=True,
        help="Primordialis installation directory containing primordialis_avx.exe, primordialis_sse3.exe, and pdbs.zip",
    )
    parser.add_argument(
        "--objdump",
        default=shutil.which("objdump") or "objdump",
        help="Path to objdump executable",
    )
    args = parser.parse_args()

    resolved_objdump = shutil.which(args.objdump) or (args.objdump if Path(args.objdump).is_file() else None)
    if not resolved_objdump:
        print(f"ERROR: objdump not found: {args.objdump}", file=sys.stderr)
        return 2
    args.objdump = resolved_objdump

    with tempfile.TemporaryDirectory(prefix="pzh_pdb_") as tmp_dir:
        pdb_dir = Path(tmp_dir)
        pdbs_zip = args.game_dir / "pdbs.zip"
        if pdbs_zip.is_file():
            with zipfile.ZipFile(pdbs_zip) as archive:
                for member in archive.namelist():
                    if member.lower().endswith(".pdb"):
                        target = pdb_dir / Path(member).name
                        target.write_bytes(archive.read(member))
        else:
            pdb_dir = args.game_dir

        all_ok = True
        for exe_name in ("primordialis_avx.exe", "primordialis_sse3.exe"):
            if not verify_binary(args.game_dir, exe_name, pdb_dir, args.objdump):
                all_ok = False

    print("RESULT:", "ALL ASSUMPTIONS VERIFIED" if all_ok else "CHECK FAILED")
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
