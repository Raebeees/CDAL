"""`cdal port-scan`: reads a mod's source and lists what porting it to CDAL involves.

It needs no game files. It finds, in source and config files:

- byte patterns (AOB strings, with or without spaces between the bytes) and which CDAL ids have the same bytes in a
  signature,
- hex numbers that equal a CDAL id's value on a known build (hardcoded RVAs),
- hook and patch calls (MinHook, SafetyHook, Detours, VirtualProtect and the like),
- DllMain and whether the mod checks that it runs in CrimsonDesert.exe,
- other programs the mod carries, embeds or loads (a bundled .asi or DLL is a mod of its own that needs porting too),
  and checks of the game exe's hash or version.

It reads a mod the way its CDAL build compiles it: code in `#if 0` blocks and in blocks a CDAL build switch leaves
out (`#ifndef KC_CDAL`, the `#else` of `#ifdef USE_CDAL`) doesn't count, and a file that is an exact copy of another
(two copies of the source in one folder) is read once. Both are listed in the report.

The report is a plan for a person or an AI agent to follow with docs/agents/PORTING.md. It never edits the mod.
"""

from __future__ import annotations

import json
import os
import re
from dataclasses import asdict, dataclass, field
from pathlib import Path

from .catalog import cpp_name
from .sourcedb import SourceDB, Symbol

SOURCE_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm",
               ".tpp", ".rs", ".zig", ".cs", ".lua", ".py", ".ini", ".json", ".toml", ".txt", ".cfg", ".yaml", ".yml"}
# Code files where a hardcoded game PE TimeDateStamp hex literal marks a build-pinned address table
# (data/config files like pack.json legitimately store pe_timestamp metadata).
CODE_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm",
             ".tpp", ".rs", ".zig", ".cs", ".lua", ".py"}
# Files the C preprocessor (or C#'s) reads: their #if blocks decide what a CDAL build compiles.
PREPROCESSED_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx",
                     ".cppm", ".tpp", ".cs"}
# Bundled libraries: their hook calls and patterns are not the mod's own.
VENDOR_DIRS = {".git", ".vs", ".vscode", "build", "out", "bin", "obj", "x64", "external", "extern", "third_party",
               "thirdparty", "3rdparty", "vendor", "deps", "lib", "libs", "minhook", "safetyhook", "zydis", "imgui",
               "kiero", "detours", "polyhook", "node_modules", "target", "_deps", "cdal", "packaging"}
MAX_FILE = 4 << 20

# One run of a byte pattern: a byte or wildcard ("48", "?", "??"), or several written together ("48895C24??").
_RUN = r"(?:(?:[0-9A-Fa-f]{2}|\?\?)+|\?)"
PATTERN_RE = re.compile(r"""["'`]\s*(""" + _RUN + r"""(?:[ \t]+""" + _RUN + r""")*)\s*["'`]""")
# A string literal that goes on from the line before ("48 8B 05 " / "?? ?? 48 85 C0"): C and C++ join them.
PIECE_RE = re.compile(r"""^\s*["'`]\s*(""" + _RUN + r"""(?:[ \t]+""" + _RUN + r""")*)\s*["'`]""")
MIN_BYTES = 4  # a quoted string of fewer bytes is not read as a pattern
MIN_PATTERN = 6  # shorter patterns are reported only when they are exactly a CDAL signature
HEX_RE = re.compile(r"\b0[xX]([0-9A-Fa-f]{5,8})\b")
PE_TS_HEX_RE = re.compile(r"\b0[xX]([0-9A-Fa-f]{8})(?:[uUlL]{0,3})\b")
MIN_PE_TIMESTAMP = 0x10000000

# (regex, what it is, what to do). Order matters only for the report.
HOOK_CALLS = [
    (r"\bMH_CreateHookApi(?:Ex)?\s*\(", "MinHook hook on a DLL export",
     "Not a game address, so no CDAL id. Keep it, or move it to cdal::hooks::FunctionHook::install_at with the "
     "export's address so it shows in CDAL/hooks.log."),
    (r"\bMH_CreateHook(?:Ex)?\s*\(", "MinHook function hook",
     "Recipe 1: cdal::hooks::FunctionHook::install(id, ...) if the target is in CrimsonDesert.exe; recipe 8 if it "
     "is a Windows or DirectX function."),
    (r"\bsafetyhook::create_inline\s*\(|\bSafetyHookInline::create\s*\(", "SafetyHook inline hook",
     "Recipe 1: cdal::hooks::FunctionHook::install(id, ...)."),
    (r"\bsafetyhook::create_mid\s*\(|\bSafetyHookMid::create\s*\(", "SafetyHook mid hook",
     "Recipe 2: cdal::hooks::MidHook::create(id, ...). Registers keep their names (ctx.rax ...)."),
    (r"\bDetourAttach\s*\(", "Microsoft Detours hook", "Recipe 1: cdal::hooks::FunctionHook::install(id, ...)."),
    (r"\bWriteProcessMemory\s*\(", "raw byte write", "Recipe 3: cdal::hooks::Patch::create(id, offset, bytes, ...)."),
    (r"\bVirtualProtect\s*\(", "VirtualProtect (usually a byte patch)",
     "Recipe 3: cdal::hooks::Patch::create(id, offset, bytes, ...). If it protects the mod's own memory, ignore it."),
    (r"\bkiero\b|\bPresent\s*\(|IDXGISwapChain", "DirectX Present / swap chain hook",
     "Not a game-code address. Keep it as it is; CDAL has no shared Present hook yet (BSX roadmap)."),
    (r"\bMH_Initialize\s*\(", "MinHook set-up", "Remove once every game hook goes through CDAL."),
]

# Other programs the mod carries or loads, and game-version pins (docs/agents/PORTING.md, "A mod that carries or
# loads another program"). A text scan: it warns, it can't prove.
BINARY_EXTS = {".asi", ".dll"}
# Build output and editor state: a .asi there is the mod's own build, not something it carries. Bundled-library
# folders (bin, lib, external...) are read here, since that is where a prebuilt part usually sits.
BUILD_DIRS = {".git", ".vs", ".vscode", ".idea", "build", "out", "obj", "x64", "x86", "debug", "release", "target",
              "node_modules", "_deps"}
# Files a mod may carry that are not mods: CDAL itself, ASI loaders, runtimes, MinHook's DLL.
KNOWN_BINARIES = {"cdal.dll", "bsx.dll", "dinput8.dll", "version.dll", "winmm.dll", "dxgi.dll", "d3d11.dll",
                  "d3d12.dll", "dsound.dll", "xinput1_3.dll", "xinput1_4.dll", "minhook.dll", "minhook.x64.dll",
                  "minhook.x86.dll", "vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll", "ucrtbase.dll",
                  "d3dcompiler_47.dll"}
# Windows and graphics-driver DLLs a mod may load by name: not another mod.
SYSTEM_DLLS = {"kernel32", "kernelbase", "user32", "ntdll", "advapi32", "shell32", "shlwapi", "ole32", "oleaut32",
               "ws2_32", "winmm", "version", "dbghelp", "psapi", "gdi32", "gdiplus", "comctl32", "comdlg32", "combase",
               "bcrypt", "crypt32", "wininet", "winhttp", "setupapi", "hid", "dwmapi", "uxtheme", "imm32", "opengl32",
               "vulkan-1", "d3d9", "d3d10", "d3d10_1", "d3d11", "d3d11on12", "d3d12", "dxgi", "dxcore",
               "d3dcompiler_43", "d3dcompiler_46", "d3dcompiler_47", "d2d1", "dwrite", "dcomp", "windowscodecs",
               "dinput8", "xinput1_3", "xinput1_4", "xinput9_1_0", "xaudio2_9", "xaudio2_8", "xaudio2_7", "nvapi64",
               "amd_ags_x64", "sl.interposer", "steam_api64", "msvcrt", "ucrtbase", "vcruntime140", "vcruntime140_1", "msvcp140",
               "msvcp140_1", "concrt140", "dsound", "avrt", "mmdevapi", "mf", "mfcore", "mfplat", "mfreadwrite", "evr",
               "dxva2", "propsys", "secur32", "iphlpapi", "powrprof", "shcore", "rpcrt4", "wintrust", "msimg32",
               "cdal", "bsx"}
EXEC_EXTS = (".asi", ".dll", ".exe", ".sys", ".ocx", ".scr", ".com", ".cpl", ".drv")
ARCHIVE_OR_PE_MAGICS = (
    b"MZ",
    b"PK\x03\x04",
    b"PK\x05\x06",
    b"7z\xbc\xaf\x27\x1c",
    b"Rar!\x1a\x07",
    b"MSCF",
    b"\x1f\x8b",
    b"\x28\xb5\x2f\xfd",
    b"\xfd7zXZ\x00",
)
CPP_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm", ".tpp"}
ASSET_EXTS = (".mp4", ".webm", ".mkv", ".avi", ".mov", ".wmv", ".bik", ".bk2", ".m4v",
              ".wav", ".mp3", ".ogg", ".flac", ".wem", ".bnk", ".aac", ".m4a", ".opus",
              ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp", ".ico", ".cur", ".dds", ".tga", ".svg", ".ktx", ".ktx2", ".hdr", ".exr",
              ".ttf", ".otf", ".woff", ".woff2", ".ttc", ".fnt",
              ".hlsl", ".glsl", ".fx", ".cso", ".spv", ".vert", ".frag", ".obj", ".fbx", ".gltf", ".glb",
              ".txt", ".json", ".ini", ".cfg", ".toml", ".yaml", ".yml", ".xml", ".csv", ".tsv", ".md", ".html", ".css", ".lang", ".po", ".mo", ".log",
              ".uibin", ".uibinary")
EMBED_EXTS = {".rc", ".asm", ".s"}
LOAD_RE = re.compile(r"""\bLoadLibrary(?:Ex)?[AW]?\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:(?:L|u8|u)?["']([^"']*)["'])?""")
LOAD_IDENT_RE = re.compile(r"\bLoadLibrary(?:Ex)?[AW]?\s*\(\s*([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:,|\))")
APPEND_STR_TAIL_RE = re.compile(r"""^(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']\s*\)?$""")
MH_CREATE_RE = re.compile(r"\bMH_CreateHook(?:Ex)?\s*\(")
VP_CALL_RE = re.compile(r"\bVirtualProtect\s*\(")
DIRECT_GPA_LITERAL_RE = re.compile(
    r"""^\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*GetProcAddress\s*\(\s*(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']"""
)
DIRECT_GPA_VAR_RE = re.compile(
    r"""^\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*GetProcAddress\s*\(\s*([A-Za-z_]\w*)\s*,"""
)
MH_TARGET_VAR_RE = re.compile(
    r"""^\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*([A-Za-z_]\w*)\s*(?:,|\))"""
)
DX_IFACE_DECL_RE = re.compile(r"\b(?:IDXGI\w*|ID3D(?:9|10|11|12)\w*|IDirect3D\w*)\s*\*+\s*(?:const\s+)?([A-Za-z_]\w*)\b")
NS_HEADER_RE = re.compile(r"(?:^|\s)namespace\s+([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)$")
LAMBDA_HEADER_RE = re.compile(r"\b([A-Za-z_]\w*)\s*=\s*\[[^\]]*\]\s*\(([^)]*)\)\s*(?:mutable\s*)?(?:->[^\{]*)?$")
FUNC_NAME_RE = re.compile(r"([A-Za-z_]\w*(?:::[A-Za-z_]\w*)?)\s*$")
IDENT_RE = re.compile(r"^[A-Za-z_]\w*$")
CPP_CAST_PREFIX_RE = re.compile(r"^(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(")
C_CAST_PREFIX_RE = re.compile(r"^\(\s*[A-Za-z_][\w\s:*&<>]*\)\s*")
FUNC_KEYWORDS = {
    "if", "else", "for", "while", "switch", "catch", "do", "try", "__try", "__except", "__finally",
    "sizeof", "decltype", "alignas", "static_assert", "namespace", "class", "struct", "enum", "union",
    "return", "extern", "template", "typename", "operator",
}
CALL_PREV_KEYWORDS = {"return", "else", "co_return", "await", "co_await"}
INIT_TOKEN_RE = re.compile(r"\b(?:TEXT|_T|L|u8|u)\b|[(),\s]+")
SINGLE_STR_INIT_RE = re.compile(
    r"""^(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']*)["']\s*\)?\s*(?:;|,|$)""",
    re.MULTILINE,
)
EMBED_RES = re.compile(r"""\bRCDATA\b|["'][^"']*\.(?:asi|dll)["']""", re.IGNORECASE)
EMBED_SRC = re.compile(r"""^\s*#\s*embed\b|\bincbin\b|\{\s*0[xX]4[dD]\s*,\s*0[xX]5[aA]\s*,""", re.IGNORECASE)
FIND_RESOURCE_RE = re.compile(r"\bFindResource(?:Ex)?[AW]?\s*\(")
NON_BIN_RES_RE = re.compile(
    r"\bRT_(?:ICON|GROUP_ICON|BITMAP|CURSOR|GROUP_CURSOR|FONT|FONTDIR|STRING|DIALOG|MENU|ACCELERATOR|MANIFEST|VERSION|HTML)\b",
    re.IGNORECASE,
)
QUOTED_STR_RE = re.compile(r"""["']([^"']+)["']""")
WRITE_FILE_RE = re.compile(r"\bWriteFile\s*\(|\bCreateFile[AW2]?\s*\(|\bstd::ofstream\b|\bfwrite\s*\(")
PIN_LINE_RE = re.compile(r"\b(?:TimeDateStamp|SizeOfImage)\b.*(?:==|!=)|(?:==|!=).*\b(?:TimeDateStamp|SizeOfImage)\b|"
                         r"\bGetFileVersionInfo(?:Size)?(?:Ex)?[AW]?\s*\(")
HASH_RE = re.compile(r"\b(?:BCrypt(?:Create)?Hash\w*|Crypt(?:Create)?Hash\w*|sha(?:1|256|512)\w*|crc32\w*|md5\w*)\s*\(",
                     re.IGNORECASE)
EXE_NAME_RE = re.compile(r"""CrimsonDesert\.exe|\bGetModuleFileName(?:Ex)?[AW]?\s*\(""", re.IGNORECASE)
ASI_NAME_RE = re.compile(r"""["']([^"'\\/]*[\\/])*([^"'\\/]+\.asi)["']""", re.IGNORECASE)
MEMORY_WRITE_RE = re.compile(r"\bWriteProcessMemory\s*\(|\bVirtualProtect(?:Ex)?\s*\(|\bmemcpy\s*\(")


def _base(name: str) -> str:
    return re.split(r"[\\/]", name)[-1]


def _system_dll(name: str) -> bool:
    b = _base(name)
    b = b.lower()
    return (b[:-4] if b.endswith(".dll") else b) in SYSTEM_DLLS


DLLMAIN_RE = re.compile(r"\bDllMain\s*\(")
# A string literal with the exe name, or a call to the guides' helper; a mention in a comment doesn't count.
GAME_CHECK_RE = re.compile(r"""L?["']CrimsonDesert\.exe["']|\bin_game_process\s*\(""", re.IGNORECASE)
COMMENT_RE = re.compile(r"^\s*(//|/\*|\*|#|;|--)")
# A line that is only a comment (C/C++ `//`, a block comment line, an INI `;`, Lua `--`). Patterns, addresses, hook
# calls and DllMain on it are not code: a commented-out example AOB or `// MH_Initialize()` must not count. Unlike
# COMMENT_RE, `#` lines are code here, since `#define SIG "48 8B ..."` is a pattern.
NOTE_RE = re.compile(r"^\s*(//|/\*|\*(?:\s|/|$)|;|--)")


def comment_line(line: str) -> bool:
    if not NOTE_RE.match(line):
        return False
    # `/* note */ code` is code after the comment.
    return not (line.lstrip().startswith("/*") and "*/" in line and line.split("*/", 1)[1].strip())
BSX_EVENTS = {33: "BSX_EVENT_FRAME", 41: "BSX_EVENT_SAVE_LOAD", 34: "BSX_EVENT_EQUIP", 35: "BSX_EVENT_UNEQUIP"}


def parse_pattern(text: str) -> list[int | None]:
    return [None if t.startswith("?") else int(t, 16) for t in text.split()]


def spaced(text: str) -> tuple[str, bool]:
    """A pattern as the report writes it, one byte per token ("48895C24??" -> "48 89 5C 24 ??"), and whether any
    bytes were written together."""
    out: list[str] = []
    joined = False
    for run in text.split():
        if len(run) <= 2:
            out.append(run)
        else:
            joined = True
            out += [run[i:i + 2] for i in range(0, len(run), 2)]
    return " ".join(out), joined


# ---------------------------------------------------------------- #if blocks a CDAL build leaves out

DIRECTIVE_RE = re.compile(r"^\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)$")
DEFINE_RE = re.compile(r"^\s*#\s*define\s+(\w+)")
# A macro that switches a mod's CDAL build on: KC_CDAL, USE_CDAL, WITH_CDAL, CDAL, CDAL_BUILD. CDAL's own macros
# (CDAL_SHARED, CDAL_HAS_HOOKS) and other names with CDAL inside (FASTLOAD_CDAL_SCAN_TEST, KC_CDAL_HPP) are not.
SWITCH_RE = re.compile(r"(?:\w+_)?CDAL|CDAL_(?:BUILD|PORT|ENABLED?|ON)", re.IGNORECASE)
# ...and not one that means the opposite (NO_CDAL, DISABLE_CDAL).
NOT_SWITCH_RE = re.compile(r"(?:^|_)(?:NO|NOT|WITHOUT|DISABLE|DISABLED|OFF|STANDALONE|LEGACY)_", re.IGNORECASE)
TERM_RE = re.compile(r"defined\s*\(\s*(\w+)\s*\)|defined\s+(\w+)|(\w+)")


def cdal_switch(name: str) -> bool:
    return bool(SWITCH_RE.fullmatch(name)) and not NOT_SWITCH_RE.search(name)


def _term(t: str) -> bool | None:
    t = t.strip()
    neg = False
    while True:
        if t.startswith("!"):
            neg, t = not neg, t[1:].strip()
        elif t.startswith("(") and t.endswith(")"):
            t = t[1:-1].strip()
        else:
            break
    m = TERM_RE.fullmatch(t)
    if not m:
        return None
    name = m.group(1) or m.group(2) or m.group(3)
    if name in ("0", "1"):
        v = name == "1"
    elif cdal_switch(name):
        v = True
    else:
        return None
    return not v if neg else v


def condition(kind: str, rest: str) -> bool | None:
    """What a CDAL build makes of one #if line: True (compiled), False (left out) or None (can't tell).

    Only `0`, `1` and CDAL build switches are known (a switch counts as defined); other macros are unknown, and
    their blocks are read as before. `&&` of known and unknown terms is False when any term is False.
    """
    rest = re.sub(r"//.*$|/\*.*?\*/", "", rest).strip()
    if kind in ("ifdef", "ifndef"):
        name = rest.split()[0] if rest.split() else ""
        if not cdal_switch(name):
            return None
        return kind == "ifdef"
    if "||" in rest or not rest:
        return None
    vals = [_term(t) for t in rest.split("&&")]
    if any(v is False for v in vals):
        return False
    return True if all(v is True for v in vals) else None


@dataclass
class LeftOut:
    """Lines a CDAL build doesn't compile: an `#if 0` block, or one a CDAL build switch leaves out."""
    file: str
    line: int  # the #if, #else or #elif line that starts the left-out part
    end: int  # the line that ends it (#else, #elif, #endif or the file's last line)
    why: str  # the #if line of the block, as written


def left_out(lines: list[str]) -> tuple[list[bool], list[tuple[int, int, str]]]:
    """Which lines (by index) a CDAL build leaves out, and the left-out parts as (first line, end line, why).

    Directive lines themselves are kept. An `#ifndef X` followed by `#define X` is an include guard, not a switch.
    """
    out = [False] * len(lines)
    parts: list[tuple[int, int, str]] = []
    # Each open #if: [state of the current branch, an earlier branch was compiled, an earlier one was unknown, why]
    stack: list[list] = []
    start: tuple[int, str] | None = None  # where the current left-out part began

    def off() -> bool:
        return any(f[0] is False for f in stack)

    for i, line in enumerate(lines):
        m = DIRECTIVE_RE.match(line)
        if not m:
            out[i] = off()
            continue
        kind, rest = m.group(1), m.group(2)
        was = off()
        if kind in ("if", "ifdef", "ifndef"):
            c = condition(kind, rest)
            if kind == "ifndef" and c is not None:
                nxt = next((l for l in lines[i + 1:] if l.strip()), "")
                d = DEFINE_RE.match(nxt)
                if d and d.group(1) == rest.split()[0]:
                    c = None
            stack.append([c, c is True, c is None, line.strip()])
        elif not stack:
            continue
        elif kind == "endif":
            stack.pop()
        else:
            f = stack[-1]
            if f[1]:
                c = False
            elif kind == "else":
                c = None if f[2] else True
            else:
                c = condition("if", rest)
                if c is True and f[2]:
                    c = None
            f[0] = c
            f[1] = f[1] or c is True
            f[2] = f[2] or c is None
        now = off()
        if now and not was:
            start = (i + 1, next(fr[3] for fr in stack if fr[0] is False))
        elif was and not now and start:
            parts.append((start[0], i + 1, start[1]))
            start = None
    if start:
        parts.append((start[0], len(lines), start[1]))
    return out, parts


def _fits(longer: list[int | None], shorter: list[int | None], at: int) -> bool:
    for i, b in enumerate(shorter):
        a = longer[at + i]
        if a is not None and b is not None and a != b:
            return False
    return True


def _is_generic_prologue(pat: list[int | None]) -> bool:
    n = len(pat)
    if n == 0:
        return False
    i = 0
    while i < n:
        b0 = pat[i]
        if b0 is not None and 0x50 <= b0 <= 0x57:
            i += 1
        elif b0 in (0x40, 0x41) and i + 1 < n and pat[i + 1] is not None and 0x50 <= pat[i + 1] <= 0x57:
            i += 2
        elif (
            b0 in (0x48, 0x4C)
            and i + 4 < n
            and pat[i + 1] == 0x89
            and pat[i + 2] is not None
            and (pat[i + 2] & 0xC7) == 0x44
            and pat[i + 3] == 0x24
        ):
            i += 5
        elif (
            b0 in (0x48, 0x4C)
            and i + 3 < n
            and pat[i + 1] == 0x89
            and pat[i + 2] is not None
            and (pat[i + 2] & 0xC7) == 0x40
        ):
            i += 4
        elif b0 == 0x48 and i + 3 < n and pat[i + 1] == 0x83 and pat[i + 2] == 0xEC:
            i += 4
        elif b0 == 0x48 and i + 2 < n and pat[i + 1] == 0x8B and pat[i + 2] in (0xC4, 0xEC):
            i += 3
        else:
            return False
    return True


def overlap(mod: list[int | None], sig: list[int | None]) -> tuple[str, int] | None:
    """How a mod's pattern relates to a CDAL signature: ("same" | "mod inside sig" | "sig inside mod", offset).

    Offset is where the shorter one starts inside the longer one. At least 6 fixed bytes must agree, so short
    generic patterns don't match everything.
    """
    def fixed(a, b, at):
        return sum(1 for i, x in enumerate(b) if x is not None and a[at + i] is not None)

    if len(mod) == len(sig) and _fits(mod, sig, 0):
        return ("same", 0)
    longer, shorter, how = (sig, mod, "mod inside sig") if len(sig) > len(mod) else (mod, sig, "sig inside mod")
    if _is_generic_prologue(shorter):
        return None
    for at in range(len(longer) - len(shorter) + 1):
        if _fits(longer, shorter, at) and fixed(longer, shorter, at) >= 6:
            return (how, at)
    return None


@dataclass
class Match:
    id: int
    name: str
    cpp: str
    kind: str
    how: str
    offset: int
    ops: list[str]
    value: str | None
    status: str | None
    retired: bool


@dataclass
class PatternHit:
    file: str
    line: int
    pattern: str
    matches: list[Match] = field(default_factory=list)


@dataclass
class ValueHit:
    file: str
    line: int
    text: str
    id: int
    name: str
    cpp: str
    build: str
    status: str


@dataclass
class HookHit:
    file: str
    line: int
    what: str
    action: str
    text: str


@dataclass
class BinaryHit:
    """Another program the mod carries or loads, or a check of the game exe's version.

    kind: "file" (an .asi or DLL in the mod's folder), "embed" (one built into the mod: a resource, #embed,
    incbin or a byte array that starts with MZ), "load" (LoadLibrary of something that isn't a Windows DLL),
    "extract" (FindResource with a file write: a program unpacked at run time), "pin" (a check of the exe's hash,
    version, timestamp or size) or "other_mod" (another mod's .asi named next to a memory write).
    """
    file: str
    line: int
    kind: str
    name: str
    text: str


@dataclass
class Copy:
    """A file with exactly the text of another (the first by path): read once, so its findings count once."""
    file: str
    same_as: str


@dataclass
class Report:
    root: str
    files: int = 0
    patterns: list[PatternHit] = field(default_factory=list)
    values: list[ValueHit] = field(default_factory=list)
    hooks: list[HookHit] = field(default_factory=list)
    dllmain: list[str] = field(default_factory=list)
    game_check: bool = False
    binaries: list[BinaryHit] = field(default_factory=list)
    left_out: list[LeftOut] = field(default_factory=list)
    copies: list[Copy] = field(default_factory=list)


# Files CDAL Studio and `port-scan -o` write into a mod's folder (the plan, per-feature code, agent prompt,
# this report). They name patterns and IDs but aren't the mod's code, so a second scan must not count them.
GENERATED_PREFIXES = ("cdal-port-", "cdal-agent-")


def _files(root: Path, vendor: bool):
    if root.is_file():
        yield root
        return
    for dirpath, dirnames, filenames in os.walk(root):
        if not vendor:
            dirnames[:] = [d for d in dirnames if d.lower() not in VENDOR_DIRS and not d.startswith(".")]
        for n in filenames:
            if n.lower().startswith(GENERATED_PREFIXES):
                continue
            p = Path(dirpath) / n
            if p.suffix.lower() in SOURCE_EXTS:
                try:
                    if p.stat().st_size <= MAX_FILE:
                        yield p
                except OSError:
                    pass


def _rel(root: Path, path: Path) -> str:
    return str(path.relative_to(root)) if root.is_dir() else path.name


def _read_once(root: Path, vendor: bool, rep: Report):
    """(path, rel, text) of every source file, by path; a file whose text is exactly another's goes to rep.copies.

    A folder that holds the mod's source twice (a download next to a working copy) would count every finding twice.
    Line endings don't matter; empty files are never copies.
    """
    read = []
    for path in _files(root, vendor):
        try:
            read.append((path, _rel(root, path), path.read_text(encoding="utf-8", errors="replace")))
        except OSError:
            rep.files += 1
    read.sort(key=lambda r: r[1].replace("\\", "/").split("/"))  # by folder, then name: src/ before src-copy/
    first: dict[str, str] = {}
    for path, rel, text in read:
        if text.strip():
            if text in first:
                rep.copies.append(Copy(rel, first[text]))
                continue
            first[text] = rel
        yield path, rel, text


def _carried(root: Path):
    """Every .asi and DLL under root that isn't build output, CDAL or a known runtime or loader."""
    if root.is_file():
        return
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if d.lower() not in BUILD_DIRS and not d.startswith(".")
                             and d.lower() != "cdal" and not d.lower().startswith("cdal-sdk"))
        for n in sorted(filenames):
            if Path(n).suffix.lower() in BINARY_EXTS and n.lower() not in KNOWN_BINARIES:
                yield Path(dirpath) / n


def _embed_files(root: Path):
    """Resource scripts and assembly in the mod's own folders, where a program is built into the mod."""
    if root.is_file():
        return
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d.lower() not in VENDOR_DIRS and not d.startswith(".")]
        for n in filenames:
            p = Path(dirpath) / n
            if p.suffix.lower() in EMBED_EXTS and not n.lower().startswith(GENERATED_PREFIXES):
                yield p


def _check_asset_line(line: str) -> tuple[bool, bool]:
    has_asset = False
    for m in QUOTED_STR_RE.finditer(line):
        low = m.group(1).lower()
        if low.endswith((".asi", ".dll", ".exe")):
            return False, False
        if low.endswith(ASSET_EXTS):
            has_asset = True
    return True, has_asset


def _window_asset_only(code: list[tuple[int, str]], lo: int, hi: int) -> bool:
    has_asset = False
    for ln, l in code:
        if lo <= ln <= hi:
            ok, asset = _check_asset_line(l)
            if not ok:
                return False
            has_asset = has_asset or asset
    for ln, l in reversed(code):
        if ln >= lo:
            continue
        if lo - ln > 5 or "}" in l:
            break
        ok, asset = _check_asset_line(l)
        if not ok:
            return False
        has_asset = has_asset or asset
    return has_asset


def _rc_line_is_non_pe_asset(line: str, rc_dir: Path | None, scan_root: Path | None) -> bool:
    if rc_dir is None or scan_root is None:
        return False
    try:
        root_canon = scan_root.resolve(strict=True)
    except OSError:
        return False
    has_asset = False
    for m in QUOTED_STR_RE.finditer(line):
        ref = m.group(1)
        low = ref.lower()
        if low.endswith(EXEC_EXTS):
            return False
        if low.endswith(ASSET_EXTS):
            has_asset = True
            continue
        cand = rc_dir / ref.replace("\\", "/")
        try:
            cand_canon = cand.resolve(strict=True)
            if not cand_canon.is_relative_to(root_canon) or not cand_canon.is_file():
                return False
            with cand_canon.open("rb") as f:
                hdr = f.read(8)
        except OSError:
            return False
        if len(hdr) < 2 or any(hdr.startswith(magic) for magic in ARCHIVE_OR_PE_MAGICS):
            return False
        has_asset = True
    return has_asset


def _split_top_level_args(text: str) -> list[str]:
    args: list[str] = []
    cur: list[str] = []
    depth_p = depth_b = depth_c = 0
    quote: str | None = None
    esc = False
    for ch in text:
        if quote:
            cur.append(ch)
            if esc:
                esc = False
            elif ch == "\\":
                esc = True
            elif ch == quote:
                quote = None
            continue
        if ch in ('"', "'"):
            quote = ch
            cur.append(ch)
        elif ch == "(":
            depth_p += 1
            cur.append(ch)
        elif ch == ")":
            depth_p = max(0, depth_p - 1)
            cur.append(ch)
        elif ch == "[":
            depth_b += 1
            cur.append(ch)
        elif ch == "]":
            depth_b = max(0, depth_b - 1)
            cur.append(ch)
        elif ch == "{":
            depth_c += 1
            cur.append(ch)
        elif ch == "}":
            depth_c = max(0, depth_c - 1)
            cur.append(ch)
        elif ch == "," and depth_p == 0 and depth_b == 0 and depth_c == 0:
            args.append("".join(cur).strip())
            cur = []
        else:
            cur.append(ch)
    tail = "".join(cur).strip()
    if tail or args:
        args.append(tail)
    return args


def _extract_paren_args(line: str, open_idx: int) -> list[str] | None:
    depth = 0
    quote: str | None = None
    esc = False
    for i in range(open_idx, len(line)):
        ch = line[i]
        if quote:
            if esc:
                esc = False
            elif ch == "\\":
                esc = True
            elif ch == quote:
                quote = None
            continue
        if ch in ('"', "'"):
            quote = ch
        elif ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return _split_top_level_args(line[open_idx + 1:i])
    return None


def _load_sysdir_buf_is_system_dll(ident: str, code: list[tuple[int, str]], code_idx: int, load_col: int) -> bool:
    esc = re.escape(ident)
    sysdir_re = re.compile(rf"\bGetSystem(?:Wow64)?Directory[AW]?\s*\(\s*{esc}\b")
    overwrite_re = re.compile(
        rf"\b(?:wcscpy_s|wcscpy|strcpy_s|strcpy|lstrcpy[AW]?|memcpy|memmove|swprintf_s|swprintf|_snwprintf|snprintf|"
        rf"sprintf_s|sprintf|StringCchCopy[AW]?|StringCbCopy[AW]?|StringCchPrintf[AW]?)\s*\(\s*{esc}\b"
    )
    append_re = re.compile(
        rf"\b(?:wcscat_s|wcscat|strcat_s|strcat|lstrcat[AW]?|PathAppend[AW]?|PathCchAppend(?:Ex)?|"
        rf"StringCchCat[AW]?|StringCbCat[AW]?)\s*\(\s*{esc}\s*,"
    )
    window = [code[code_idx][1][:load_col]]
    for j in range(code_idx - 1, max(-1, code_idx - 13), -1):
        line = code[j][1]
        if line.startswith("}"):
            break
        window.append(line)
    window.reverse()
    if not any(sysdir_re.search(l) for l in window):
        return False
    if any(overwrite_re.search(l) for l in window):
        return False
    appends = 0
    for l in window:
        for am in append_re.finditer(l):
            open_idx = l.find("(", am.start())
            if open_idx < 0:
                return False
            args = _extract_paren_args(l, open_idx)
            if not args or len(args) < 2:
                return False
            sm = APPEND_STR_TAIL_RE.match(args[-1].strip())
            if not sm or not _system_dll(sm.group(1)):
                return False
            appends += 1
    return appends >= 1


def _load_var_is_system_dlls(ident: str, code_text: str) -> bool:
    assign_re = re.compile(rf"\b{re.escape(ident)}\s*(?:\[[^\]]*\])?\s*=")
    matches = [m for m in assign_re.finditer(code_text) if m.end() >= len(code_text) or code_text[m.end()] != "="]
    if not matches:
        return False
    for m in matches:
        rest = code_text[m.end():].lstrip()
        if rest.startswith("{"):
            end = rest.find("}", 1)
            if end < 0:
                return False
            inner = rest[1:end]
            strs = [q.group(1) for q in QUOTED_STR_RE.finditer(inner)]
            if not strs or not all(_system_dll(s) for s in strs):
                return False
            stripped = QUOTED_STR_RE.sub("", inner)
            if INIT_TOKEN_RE.sub("", stripped):
                return False
        else:
            sm = SINGLE_STR_INIT_RE.match(rest)
            if not sm or not _system_dll(sm.group(1)):
                return False
    return True


def _is_system_dll_proc_hook(lines: list[str], idx: int, code_text: str | None = None) -> bool:
    m = MH_CREATE_RE.search(lines[idx])
    if not m:
        return False
    args = lines[idx][m.end():]
    dm = DIRECT_GPA_LITERAL_RE.match(args)
    if dm:
        return _system_dll(dm.group(1))
    mod_var: str | None = None
    gpa_idx = idx
    vm = DIRECT_GPA_VAR_RE.match(args)
    if vm:
        mod_var = vm.group(1)
    else:
        tm = MH_TARGET_VAR_RE.match(args)
        if not tm:
            return False
        target_var = tm.group(1)
        gpa_assign_re = re.compile(
            rf"""\b{re.escape(target_var)}\s*=\s*[^=;]*\bGetProcAddress\s*\(\s*(?:(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']|([A-Za-z_]\w*)\s*,)"""
        )
        for j in range(idx, max(-1, idx - 13), -1):
            if comment_line(lines[j]):
                continue
            am = gpa_assign_re.search(lines[j])
            if am:
                if am.group(1):
                    return _system_dll(am.group(1))
                mod_var = am.group(2)
                gpa_idx = j
                break
    if not mod_var:
        return False
    mod_assign_re = re.compile(
        rf"""\b{re.escape(mod_var)}\s*=\s*[^=;]*\b(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']"""
    )
    mod_assign_var_re = re.compile(
        rf"""\b{re.escape(mod_var)}\s*=\s*[^=;]*\b(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:,|\))"""
    )
    for k in range(gpa_idx, max(-1, gpa_idx - 16), -1):
        if comment_line(lines[k]):
            continue
        mm = mod_assign_re.search(lines[k])
        if mm:
            return _system_dll(mm.group(1))
        mv = mod_assign_var_re.search(lines[k])
        if mv:
            if code_text is None:
                code_text = "\n".join(l for l in lines if not comment_line(l))
            if _load_var_is_system_dlls(mv.group(1), code_text):
                return True
    return False


@dataclass
class _FuncInfo:
    file_idx: int
    name: str
    qualified: str
    owner_func: int | None
    params: list[tuple[str, str]]
    start_line: int
    end_line: int


def _blank_comments_and_strings(lines: list[str]) -> list[str]:
    out: list[str] = []
    in_block = False
    for line in lines:
        chars = list(line)
        i = 0
        n = len(chars)
        quote: str | None = None
        esc = False
        while i < n:
            if in_block:
                if chars[i] == "*" and i + 1 < n and chars[i + 1] == "/":
                    chars[i] = " "
                    chars[i + 1] = " "
                    in_block = False
                    i += 2
                else:
                    chars[i] = " "
                    i += 1
                continue
            if quote is not None:
                ch = chars[i]
                chars[i] = " "
                if esc:
                    esc = False
                elif ch == "\\":
                    esc = True
                elif ch == quote:
                    quote = None
                i += 1
                continue
            if chars[i] == "/" and i + 1 < n and chars[i + 1] == "/":
                for k in range(i, n):
                    chars[k] = " "
                break
            if chars[i] == "/" and i + 1 < n and chars[i + 1] == "*":
                chars[i] = " "
                chars[i + 1] = " "
                in_block = True
                i += 2
                continue
            if chars[i] in ('"', "'"):
                quote = chars[i]
                chars[i] = " "
                i += 1
                continue
            i += 1
        out.append("".join(chars))
    return out


def _parse_params(param_str: str) -> list[tuple[str, str]]:
    s = param_str.strip()
    if not s or s == "void":
        return []
    out: list[tuple[str, str]] = []
    for part in _split_top_level_args(s):
        p = part.split("=", 1)[0].strip()
        if not p or p == "...":
            continue
        p_no_arr = re.sub(r"\[[^\]]*\]\s*$", "", p).strip()
        m = re.search(r"([A-Za-z_]\w*)\s*$", p_no_arr)
        if not m:
            out.append((p, ""))
        else:
            out.append((p_no_arr[:m.start()].strip(), m.group(1)))
    return out


def _header_before_brace(masked: list[str], line_idx: int, col: int) -> str:
    parts: list[str] = []
    cur = masked[line_idx][:col]
    for j in range(line_idx, max(-1, line_idx - 5), -1):
        seg = cur if j == line_idx else masked[j]
        if seg.lstrip().startswith("#"):
            break
        cut = max(seg.rfind(";"), seg.rfind("{"), seg.rfind("}"))
        if cut >= 0:
            parts.append(seg[cut + 1:])
            break
        parts.append(seg)
    parts.reverse()
    return " ".join(p.strip() for p in parts if p.strip())


def _parse_func_header(header: str) -> tuple[str, list[tuple[str, str]]] | None:
    h = re.sub(r"\s*->\s*[^\{]+$", "", header).strip()
    h = re.sub(r"(?:\s+(?:const|noexcept(?:\([^)]*\))?|override|final|volatile|&|&&))+\s*$", "", h).strip()
    if not h.endswith(")"):
        return None
    depth = 0
    open_idx = -1
    for i in range(len(h) - 1, -1, -1):
        if h[i] == ")":
            depth += 1
        elif h[i] == "(":
            depth -= 1
            if depth == 0:
                open_idx = i
                break
    if open_idx <= 0:
        return None
    before = h[:open_idx].strip()
    if "=" in before:
        return None
    nm = FUNC_NAME_RE.search(before)
    if not nm:
        return None
    raw_name = nm.group(1)
    short = raw_name.rsplit("::", 1)[-1]
    if short in FUNC_KEYWORDS:
        return None
    prefix = before[:nm.start()].strip()
    if not prefix or prefix.endswith((":", "(", ",")):
        return None
    return raw_name, _parse_params(h[open_idx + 1:-1])


def _extract_functions(file_idx: int, masked: list[str]) -> list[_FuncInfo]:
    funcs: list[_FuncInfo] = []
    depth = 0
    ns_stack: list[tuple[int, str]] = []
    func_stack: list[tuple[int, int]] = []
    for li, line in enumerate(masked):
        for col, ch in enumerate(line):
            if ch == "{":
                header = _header_before_brace(masked, li, col)
                ns_m = NS_HEADER_RE.search(header)
                if ns_m:
                    ns_stack.append((depth, ns_m.group(1)))
                elif func_stack:
                    lm = LAMBDA_HEADER_RE.search(header)
                    if lm:
                        idx = len(funcs)
                        funcs.append(_FuncInfo(
                            file_idx=file_idx,
                            name=lm.group(1),
                            qualified="",
                            owner_func=func_stack[-1][1],
                            params=_parse_params(lm.group(2)),
                            start_line=li,
                            end_line=li,
                        ))
                        func_stack.append((depth, idx))
                else:
                    fh = _parse_func_header(header)
                    if fh:
                        raw_name, params = fh
                        short = raw_name.rsplit("::", 1)[-1]
                        if "::" in raw_name or not ns_stack:
                            qual = raw_name
                        else:
                            qual = "::".join(n for _, n in ns_stack) + "::" + raw_name
                        idx = len(funcs)
                        funcs.append(_FuncInfo(
                            file_idx=file_idx,
                            name=short,
                            qualified=qual,
                            owner_func=None,
                            params=params,
                            start_line=li,
                            end_line=li,
                        ))
                        func_stack.append((depth, idx))
                depth += 1
            elif ch == "}":
                depth = max(0, depth - 1)
                if ns_stack and ns_stack[-1][0] == depth:
                    ns_stack.pop()
                if func_stack and func_stack[-1][0] == depth:
                    _, f_idx = func_stack.pop()
                    funcs[f_idx].end_line = li
    return funcs


def _extract_multiline_call_args(lines: list[str], masked: list[str], line_idx: int, open_col: int) -> list[str] | None:
    depth = 0
    raw_chunks: list[str] = []
    for j in range(line_idx, min(len(lines), line_idx + 7)):
        mline = masked[j]
        rline = lines[j]
        start = open_col if j == line_idx else 0
        for col in range(start, len(mline)):
            ch = mline[col]
            if ch == "(":
                depth += 1
                if depth == 1:
                    continue
            elif ch == ")":
                depth -= 1
                if depth == 0:
                    return _split_top_level_args("".join(raw_chunks))
            if depth >= 1:
                raw_chunks.append(rline[col])
        if depth >= 1:
            raw_chunks.append(" ")
    return None


def _unwrap_expr(expr: str) -> str:
    s = expr.strip()
    for _ in range(8):
        prev = s
        if s.startswith("(") and s.endswith(")"):
            depth = 0
            balanced = True
            for i, ch in enumerate(s):
                if ch == "(":
                    depth += 1
                elif ch == ")":
                    depth -= 1
                    if depth == 0 and i < len(s) - 1:
                        balanced = False
                        break
            if balanced:
                s = s[1:-1].strip()
        cm = CPP_CAST_PREFIX_RE.match(s)
        if cm and s.endswith(")"):
            depth = 0
            close_pos = -1
            for i in range(cm.end() - 1, len(s)):
                if s[i] == "(":
                    depth += 1
                elif s[i] == ")":
                    depth -= 1
                    if depth == 0:
                        close_pos = i
                        break
            if close_pos == len(s) - 1:
                s = s[cm.end():-1].strip()
        c_m = C_CAST_PREFIX_RE.match(s)
        if c_m:
            s = s[c_m.end():].strip()
        # Unwrap ternary with nullptr/NULL/0 on one side at top level.
        q_pos = c_pos = -1
        dp = db = 0
        for i, ch in enumerate(s):
            if ch == "(":
                dp += 1
            elif ch == ")":
                dp = max(0, dp - 1)
            elif ch == "[":
                db += 1
            elif ch == "]":
                db = max(0, db - 1)
            elif dp == 0 and db == 0:
                if ch == "?" and q_pos < 0:
                    q_pos = i
                elif ch == ":" and q_pos >= 0 and not (i + 1 < len(s) and s[i + 1] == ":") and not (i > 0 and s[i - 1] == ":"):
                    c_pos = i
                    break
        if q_pos >= 0 and c_pos > q_pos:
            lhs = s[q_pos + 1:c_pos].strip()
            rhs = s[c_pos + 1:].strip()
            if rhs in ("nullptr", "NULL", "0"):
                s = lhs
            elif lhs in ("nullptr", "NULL", "0"):
                s = rhs
        if s == prev:
            break
    return s


def _dx_vtable_info(func: _FuncInfo, lines: list[str]) -> tuple[set[str], set[str], set[str]]:
    dx_ifaces: set[str] = set()
    for ptype, pname in func.params:
        if pname and re.search(r"\b(?:IDXGI\w*|ID3D(?:9|10|11|12)\w*|IDirect3D\w*)\b", ptype) and "*" in ptype:
            dx_ifaces.add(pname)
    body = lines[func.start_line:func.end_line + 1]
    for l in body:
        if comment_line(l):
            continue
        for dm in DX_IFACE_DECL_RE.finditer(l):
            dx_ifaces.add(dm.group(1))
    dx_vtables: set[str] = set()
    dx_slots: set[str] = set()
    if not dx_ifaces:
        return dx_ifaces, dx_vtables, dx_slots
    iface_pat = "|".join(re.escape(x) for x in sorted(dx_ifaces))
    deref_iface_re = re.compile(
        rf"^\*\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*\(?({iface_pat})\)?\)*$"
    )
    direct_slot_re = re.compile(
        rf"^\(\s*\*\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*\(?({iface_pat})\)?\)*\s*\)\s*\[[^\]]+\]$"
    )
    assign_re = re.compile(r"\b([A-Za-z_]\w*)\s*=(?!=)([^;]+)")
    for l in body:
        if comment_line(l):
            continue
        for am in assign_re.finditer(l):
            var = am.group(1)
            rhs = _unwrap_expr(am.group(2))
            if deref_iface_re.match(rhs):
                dx_vtables.add(var)
                dx_slots.discard(var)
            elif direct_slot_re.match(rhs):
                dx_slots.add(var)
                dx_vtables.discard(var)
            else:
                vt_match = re.match(r"^([A-Za-z_]\w*)\s*\[[^\]]+\]$", rhs)
                if vt_match and vt_match.group(1) in dx_vtables:
                    dx_slots.add(var)
                else:
                    dx_vtables.discard(var)
                    dx_slots.discard(var)
    return dx_ifaces, dx_vtables, dx_slots


def _expr_is_dx_vtable_slot(expr: str, dx_ifaces: set[str], dx_vtables: set[str], dx_slots: set[str]) -> bool:
    u = _unwrap_expr(expr)
    if u in dx_slots:
        return True
    vt_m = re.match(r"^([A-Za-z_]\w*)\s*\[[^\]]+\]$", u)
    if vt_m and vt_m.group(1) in dx_vtables:
        return True
    if dx_ifaces:
        iface_pat = "|".join(re.escape(x) for x in sorted(dx_ifaces))
        if re.match(
            rf"^\(\s*\*\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*\(?({iface_pat})\)?\)*\s*\)\s*\[[^\]]+\]$",
            u,
        ):
            return True
    return False


def _is_call_preceding_ok(masked_line: str, match_start: int) -> bool:
    before = masked_line[:match_start].rstrip()
    if not before:
        return True
    if before.endswith((".", "->")):
        return False
    if before.endswith("*"):
        return False
    if before.endswith("&") and not before.endswith("&&"):
        return False
    m = re.search(r"([A-Za-z_]\w*)$", before)
    if m and m.group(1) not in CALL_PREV_KEYWORDS:
        return False
    return True


def _reclassify_wrapper_hooks(
    cpp_files: list[tuple[str, list[str]]],
    hooks: list[HookHit],
) -> None:
    if not any(h.what in ("MinHook function hook", "VirtualProtect (usually a byte patch)") for h in hooks):
        return
    file_index = {rel: i for i, (rel, _) in enumerate(cpp_files)}
    masked_files = [_blank_comments_and_strings(lines) for _, lines in cpp_files]
    code_texts = ["\n".join(l for l in lines if not comment_line(l)) for _, lines in cpp_files]
    all_funcs: list[_FuncInfo] = []
    funcs_by_file: list[list[int]] = []
    for fi, mlines in enumerate(masked_files):
        f_list = _extract_functions(fi, mlines)
        base_idx = len(all_funcs)
        idxs: list[int] = []
        for fn in f_list:
            if fn.owner_func is not None:
                fn.owner_func += base_idx
            idxs.append(len(all_funcs))
            all_funcs.append(fn)
        funcs_by_file.append(idxs)

    dx_cache: dict[int, tuple[set[str], set[str], set[str]]] = {}

    def get_dx(f_idx: int) -> tuple[set[str], set[str], set[str]]:
        if f_idx not in dx_cache:
            fn = all_funcs[f_idx]
            dx_cache[f_idx] = _dx_vtable_info(fn, cpp_files[fn.file_idx][1])
        return dx_cache[f_idx]

    def enclosing_func(fi: int, line_idx: int) -> int | None:
        best: int | None = None
        best_span = 1 << 30
        for f_idx in funcs_by_file[fi]:
            fn = all_funcs[f_idx]
            if fn.start_line <= line_idx <= fn.end_line:
                span = fn.end_line - fn.start_line
                if span <= best_span:
                    best = f_idx
                    best_span = span
        return best

    def find_call_sites(target_f_idx: int) -> list[tuple[int, int, int, list[str]]]:
        fn = all_funcs[target_f_idx]
        esc_name = re.escape(fn.name)
        call_re = re.compile(rf"(?:([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)::)?\b{esc_name}\s*\(")
        sites: list[tuple[int, int, int, list[str]]] = []
        if fn.owner_func is not None:
            owner = all_funcs[fn.owner_func]
            search_ranges = [(fn.file_idx, owner.start_line, owner.end_line)]
        else:
            search_ranges = [(fi, 0, len(mlines) - 1) for fi, mlines in enumerate(masked_files)]
        for fi, lo, hi in search_ranges:
            mlines = masked_files[fi]
            rlines = cpp_files[fi][1]
            for li in range(lo, hi + 1):
                if fi == fn.file_idx and fn.start_line <= li <= fn.end_line and fn.owner_func is not None:
                    continue
                mline = mlines[li]
                if fn.name not in mline:
                    continue
                if re.match(r"^\s*(?:using|typedef)\b", mline):
                    continue
                for cm in call_re.finditer(mline):
                    if fi == fn.file_idx and li == fn.start_line:
                        continue
                    qual_prefix = cm.group(1)
                    if qual_prefix:
                        if fn.owner_func is not None:
                            continue
                        want = f"{qual_prefix}::{fn.name}"
                        if not (fn.qualified == want or fn.qualified.endswith("::" + want)):
                            continue
                    if not _is_call_preceding_ok(mline, cm.start()):
                        continue
                    open_col = mline.find("(", cm.start())
                    if open_col < 0:
                        continue
                    args = _extract_multiline_call_args(rlines, mlines, li, open_col)
                    if args is None:
                        continue
                    caller = enclosing_func(fi, li)
                    if caller is None:
                        return []
                    sites.append((fi, li, caller, args))
        return sites

    def param_index(f_idx: int, ident: str) -> int | None:
        for i, (_, pname) in enumerate(all_funcs[f_idx].params):
            if pname == ident:
                return i
        return None

    def is_sys_module(expr: str, f_idx: int, line_idx: int, depth: int) -> bool:
        fn = all_funcs[f_idx]
        lines = cpp_files[fn.file_idx][1]
        u = _unwrap_expr(expr)
        lit_m = re.match(
            r"""^(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']""",
            u,
        )
        if lit_m:
            return _system_dll(lit_m.group(1))
        var_m = re.match(
            r"^(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:,|\))",
            u,
        )
        if var_m:
            return _load_var_is_system_dlls(var_m.group(1), code_texts[fn.file_idx])
        if not IDENT_RE.match(u):
            return False
        assign_any = re.compile(rf"\b{re.escape(u)}\s*=(?!=)")
        mod_lit = re.compile(
            rf"""\b{re.escape(u)}\s*=\s*[^=;]*\b(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']"""
        )
        mod_var = re.compile(
            rf"""\b{re.escape(u)}\s*=\s*[^=;]*\b(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:,|\))"""
        )
        lo = max(fn.start_line, line_idx - 24)
        for k in range(line_idx, lo - 1, -1):
            if comment_line(lines[k]):
                continue
            mm = mod_lit.search(lines[k])
            if mm:
                return _system_dll(mm.group(1))
            mv = mod_var.search(lines[k])
            if mv:
                return _load_var_is_system_dlls(mv.group(1), code_texts[fn.file_idx])
            if assign_any.search(lines[k]):
                return False
        p_idx = param_index(f_idx, u)
        if p_idx is not None and depth < 4:
            sites = find_call_sites(f_idx)
            if not sites:
                return False
            for _, c_li, c_func, c_args in sites:
                if p_idx >= len(c_args):
                    return False
                if c_func == f_idx and _unwrap_expr(c_args[p_idx]) == u:
                    continue
                if not is_sys_module(c_args[p_idx], c_func, c_li, depth + 1):
                    return False
            return True
        return False

    def classify_target(expr: str, f_idx: int, line_idx: int, depth: int) -> str | None:
        fn = all_funcs[f_idx]
        lines = cpp_files[fn.file_idx][1]
        u = _unwrap_expr(expr)
        dm = DIRECT_GPA_LITERAL_RE.match(u)
        if dm:
            return "dll" if _system_dll(dm.group(1)) else None
        vm = DIRECT_GPA_VAR_RE.match(u)
        if vm:
            return "dll" if is_sys_module(vm.group(1), f_idx, line_idx, depth) else None
        dx_ifaces, dx_vtables, dx_slots = get_dx(f_idx)
        if _expr_is_dx_vtable_slot(u, dx_ifaces, dx_vtables, dx_slots):
            return "dx"
        if not IDENT_RE.match(u):
            return None
        assign_any = re.compile(rf"\b{re.escape(u)}\s*=(?!=)")
        gpa_assign = re.compile(
            rf"""\b{re.escape(u)}\s*=\s*[^=;]*\bGetProcAddress\s*\(\s*(?:(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']|([A-Za-z_]\w*)\s*,)"""
        )
        lo = max(fn.start_line, line_idx - 12)
        for j in range(line_idx, lo - 1, -1):
            if comment_line(lines[j]):
                continue
            am = gpa_assign.search(lines[j])
            if am:
                if am.group(1):
                    return "dll" if _system_dll(am.group(1)) else None
                return "dll" if is_sys_module(am.group(2), f_idx, j, depth) else None
            if assign_any.search(lines[j]):
                return None
        p_idx = param_index(f_idx, u)
        if p_idx is not None and depth < 4:
            sites = find_call_sites(f_idx)
            if not sites:
                return None
            saw_dx = False
            saw_any = False
            for _, c_li, c_func, c_args in sites:
                if p_idx >= len(c_args):
                    return None
                if c_func == f_idx and _unwrap_expr(c_args[p_idx]) == u:
                    continue
                kind = classify_target(c_args[p_idx], c_func, c_li, depth + 1)
                if kind is None:
                    return None
                saw_any = True
                if kind == "dx":
                    saw_dx = True
            if saw_any:
                return "dx" if saw_dx else "dll"
        return None

    def is_dx_vtable_protect(expr: str, f_idx: int, line_idx: int, depth: int) -> bool:
        u = _unwrap_expr(expr)
        if u.startswith("&"):
            u = u[1:].strip()
        dx_ifaces, dx_vtables, _ = get_dx(f_idx)
        if dx_ifaces:
            iface_pat = "|".join(re.escape(x) for x in sorted(dx_ifaces))
            if re.match(
                rf"^\(\s*\*\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*\(?({iface_pat})\)?\)*\s*\)\s*(?:\[[^\]]+\]|\+.*)?$",
                u,
            ):
                return True
        bm = re.match(r"^([A-Za-z_]\w*)(?:\s*\[[^\]]+\]|\s*\+\s*[^,;)]+)?$", u)
        if not bm:
            return False
        base_var = bm.group(1)
        if base_var in dx_vtables:
            return True
        p_idx = param_index(f_idx, base_var)
        if p_idx is not None and depth < 4:
            sites = find_call_sites(f_idx)
            if not sites:
                return False
            saw_any = False
            for _, c_li, c_func, c_args in sites:
                if p_idx >= len(c_args):
                    return False
                if c_func == f_idx and _unwrap_expr(c_args[p_idx]) == base_var:
                    continue
                if not is_dx_vtable_protect(c_args[p_idx], c_func, c_li, depth + 1):
                    return False
                saw_any = True
            return saw_any
        return False

    for h in hooks:
        fi = file_index.get(h.file)
        if fi is None:
            continue
        li = h.line - 1
        f_idx = enclosing_func(fi, li)
        if f_idx is None:
            continue
        rlines = cpp_files[fi][1]
        mlines = masked_files[fi]
        if h.what == "MinHook function hook":
            m = MH_CREATE_RE.search(mlines[li])
            if not m:
                continue
            open_col = mlines[li].find("(", m.start())
            args = _extract_multiline_call_args(rlines, mlines, li, open_col) if open_col >= 0 else None
            if not args:
                continue
            kind = classify_target(args[0], f_idx, li, 0)
            if kind == "dx":
                _, h.what, h.action = HOOK_CALLS[7]
            elif kind == "dll":
                _, h.what, h.action = HOOK_CALLS[0]
        elif h.what == "VirtualProtect (usually a byte patch)":
            m = VP_CALL_RE.search(mlines[li])
            if not m:
                continue
            open_col = mlines[li].find("(", m.start())
            args = _extract_multiline_call_args(rlines, mlines, li, open_col) if open_col >= 0 else None
            if not args:
                continue
            if is_dx_vtable_protect(args[0], f_idx, li, 0):
                _, h.what, h.action = HOOK_CALLS[7]


def build_pe_timestamps(db: SourceDB) -> dict[int, str]:
    """Known real game-build PE timestamps (>= 0x10000000) to build names, for detecting private pin tables."""
    return {b.pe_timestamp: b.build for b in sorted(db.builds, key=lambda x: x.pe_timestamp)
            if b.pe_timestamp >= MIN_PE_TIMESTAMP}


def binary_hits(rel: str, lines: list[str], resource: bool = False,
                pe_timestamps: dict[int, str] | None = None,
                rc_dir: Path | None = None, scan_root: Path | None = None) -> list[BinaryHit]:
    """The other-program and version-pin lines of one file. `resource`: a .rc or assembly file."""
    out: list[BinaryHit] = []
    code = [(n, l) for n, l in enumerate(lines, 1) if not comment_line(l)]
    if resource:
        for n, line in code:
            src_hit = bool(EMBED_SRC.search(line))
            if EMBED_RES.search(line) or src_hit:
                m = ASI_NAME_RE.search(line) or re.search(r"""["']([^"']*\.dll)["']""", line, re.IGNORECASE)
                name = _base(m.group(m.lastindex)) if m else ""
                if not src_hit and not name and (
                    _window_asset_only([(n, line)], n, n)
                    or _rc_line_is_non_pe_asset(line, rc_dir, scan_root)
                ):
                    continue
                out.append(BinaryHit(rel, n, "embed", name, line.strip()[:160]))
        return out
    code_text = "\n".join(l for _, l in code)
    writes = [n for n, l in code if MEMORY_WRITE_RE.search(l)]
    loads = set()
    for code_idx, (n, line) in enumerate(code):
        for m in LOAD_RE.finditer(line):
            name = m.group(1)
            if name is not None and _system_dll(name):
                continue
            if name is None:
                im = LOAD_IDENT_RE.match(line, m.start())
                if im and (
                    _load_var_is_system_dlls(im.group(1), code_text)
                    or _load_sysdir_buf_is_system_dll(im.group(1), code, code_idx, m.start())
                ):
                    continue
            out.append(BinaryHit(rel, n, "load", _base(name or ""), line.strip()[:160]))
            loads.add(n)
        if EMBED_SRC.search(line):
            out.append(BinaryHit(rel, n, "embed", "", line.strip()[:160]))
        if PIN_LINE_RE.search(line):
            out.append(BinaryHit(rel, n, "pin", "", line.strip()[:160]))
        elif pe_timestamps:
            for tm in PE_TS_HEX_RE.finditer(line):
                bname = pe_timestamps.get(int(tm.group(1), 16))
                if bname:
                    out.append(BinaryHit(rel, n, "pin", bname, line.strip()[:160]))
                    break
        if n not in loads and any(abs(n - w) <= 3 for w in writes):
            for m in ASI_NAME_RE.finditer(line):
                out.append(BinaryHit(rel, n, "other_mod", m.group(2), line.strip()[:160]))
    file_writes = [n for n, l in code if WRITE_FILE_RE.search(l)]
    found = next(
        ((n, l) for n, l in code
         if FIND_RESOURCE_RE.search(l) and not NON_BIN_RES_RE.search(l)
         and any(abs(n - w) <= 40 and not _window_asset_only(code, min(n, w), max(n, w))
                 for w in file_writes)),
        None,
    )
    if found:
        out.append(BinaryHit(rel, found[0], "extract", "", found[1].strip()[:160]))
    hashed = next(((n, l) for n, l in code if HASH_RE.search(l)), None)
    if hashed and any(EXE_NAME_RE.search(l) for _, l in code):
        out.append(BinaryHit(rel, hashed[0], "pin", "", hashed[1].strip()[:160]))
    return out


def _latest(db: SourceDB):
    return max(db.builds, key=lambda b: b.pe_timestamp, default=None)


class EmptyDatabase(ValueError):
    pass


def scan(db: SourceDB, root: str | Path, vendor: bool = False) -> Report:
    if not db.symbols:
        raise EmptyDatabase(f"no CDAL symbols in {db.root}: pass --db with the db folder of the CDAL repository or SDK")
    root = Path(root)
    rep = Report(str(root))
    latest = _latest(db)
    sigs: list[tuple[Symbol, list[int | None], list[str]]] = []
    for s in db.symbols:
        for g in s.signatures:
            if not g.pattern.startswith(("rtti ", "str ", "wstr ")):
                sigs.append((s, parse_pattern(g.pattern), g.ops))
    by_value: dict[int, list[tuple[Symbol, str, str]]] = {}
    pe_timestamps = build_pe_timestamps(db)
    ids = db.by_id()
    for b in db.builds:
        for sid, v in b.values.items():
            s = ids.get(sid)
            if s and s.kind != "offset" and v.value >= 0x1000:
                by_value.setdefault(v.value, []).append((s, b.build, v.status))

    cpp_files: list[tuple[str, list[str]]] = []
    for path, rel, text in _read_once(root, vendor, rep):
        rep.files += 1
        lines = text.splitlines()
        if path.suffix.lower() in PREPROCESSED_EXTS:
            dropped, parts = left_out(lines)
            rep.left_out += [LeftOut(rel, a, b, why) for a, b, why in parts]
            lines = ["" if d else l for l, d in zip(lines, dropped)]
        if path.suffix.lower() in CPP_EXTS:
            cpp_files.append((rel, lines))
        joined = [False] * len(lines)  # lines whose first literal was joined onto a pattern above
        for n, line in enumerate(lines, 1):
            if comment_line(line):
                continue
            for m in PATTERN_RE.finditer(line):
                if joined[n - 1] and not line[:m.start()].strip():
                    continue
                pat, together = spaced(m.group(1))
                # A pattern written as several adjacent string literals, one per line, is one pattern.
                if not line[m.end():].strip():
                    j = n
                    while j < len(lines) and (p := PIECE_RE.match(lines[j])):
                        piece, t = spaced(p.group(1))
                        pat, together = (pat + " " + piece).strip(), together or t
                        joined[j] = True
                        if lines[j][p.end():].strip():
                            break
                        j += 1
                mod = parse_pattern(pat)
                if len(mod) < MIN_BYTES:
                    continue
                hit = PatternHit(rel, n, pat)
                seen = set()
                for s, sig, ops in sigs:
                    o = overlap(mod, sig)
                    if o and (s.id, o) not in seen:
                        seen.add((s.id, o))
                        v = latest.values.get(s.id) if latest else None
                        hit.matches.append(Match(s.id, s.name, cpp_name(s), s.kind, o[0], o[1], list(ops),
                                                 f"0x{v.value:X}" if v else None, v.status if v else None,
                                                 s.retired))
                best: dict[int, Match] = {}
                for x in hit.matches:  # one line per id: same bytes first, else the first overlap
                    if x.id not in best or (x.how == "same" and best[x.id].how != "same"):
                        best[x.id] = x
                hit.matches = sorted(best.values(), key=lambda x: (x.retired, x.how != "same", x.id))
                # 4 or 5 bytes are too short to judge by overlap, and short hex strings are common in other code.
                if len(mod) < MIN_PATTERN and (None in mod or not any(x.how == "same" for x in hit.matches)):
                    continue
                # Hex written without spaces is also how hashes, GUIDs and keys look: without a ?? wildcard it is
                # a pattern only when CDAL has those bytes.
                if together and None not in mod and not hit.matches:
                    continue
                rep.patterns.append(hit)
            for m in HEX_RE.finditer(line):
                for s, build, status in by_value.get(int(m.group(1), 16), []):
                    rep.values.append(ValueHit(rel, n, line.strip()[:160], s.id, s.name, cpp_name(s), build, status))
            for rx, what, action in HOOK_CALLS:
                if re.search(rx, line):
                    if what == "MinHook function hook" and _is_system_dll_proc_hook(lines, n - 1):
                        _, what, action = HOOK_CALLS[0]
                    rep.hooks.append(HookHit(rel, n, what, action, line.strip()[:160]))
                    break
            if DLLMAIN_RE.search(line):
                rep.dllmain.append(f"{rel}:{n}")
            if GAME_CHECK_RE.search(line) and not COMMENT_RE.match(line):
                rep.game_check = True
        rep.binaries += binary_hits(rel, lines, pe_timestamps=pe_timestamps if path.suffix.lower() in CODE_EXTS else None)
    _reclassify_wrapper_hooks(cpp_files, rep.hooks)
    for path in _embed_files(root):
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        rel = str(path.relative_to(root))
        lines = text.splitlines()
        if path.suffix.lower() == ".rc":
            dropped, parts = left_out(lines)
            rep.left_out += [LeftOut(rel, a, b, why) for a, b, why in parts]
            lines = ["" if d else l for l, d in zip(lines, dropped)]
        rep.binaries += binary_hits(
            rel,
            lines,
            resource=True,
            rc_dir=path.parent if path.suffix.lower() == ".rc" else None,
            scan_root=root if path.suffix.lower() == ".rc" else None,
        )
    for path in _carried(root):
        rep.binaries.append(BinaryHit(str(path.relative_to(root)), 0, "file", path.name, ""))
    return rep


BINARIES_NOTE = ("A mod that carries or loads another program is two mods: each part is ported from its own source, "
                 "or that part stays off (docs/agents/PORTING.md, recipe 12). This is a text scan: it warns, it "
                 "can't prove.")


def _where(b: BinaryHit) -> str:
    return f"`{b.file}`" if not b.line else f"`{b.file}:{b.line}`"


def binary_line(b: BinaryHit) -> str:
    """One report line for a BinaryHit, the same words as Studio's scan.rs."""
    name = f"`{b.name}`" if b.name else "a file"
    return {
        "file": f"{_where(b)}: the mod carries another program, {name}.",
        "embed": f"{_where(b)}: another program is built into the mod{f' ({name})' if b.name else ''}.",
        "load": f"{_where(b)}: the mod loads {name if b.name else 'a file named at run time'}.",
        "extract": f"{_where(b)}: the mod unpacks a resource into a file, probably another program.",
        "pin": (f"{_where(b)}: build-pinned game PE timestamp for {name} (private address table outside CDAL and site packs)."
                if b.name else f"{_where(b)}: the mod checks the game exe's hash, version, timestamp or size."),
        "other_mod": f"{_where(b)}: the mod names another mod's file, {name}, next to a memory write.",
    }[b.kind]


def binary_asks(hits: list[BinaryHit]) -> list[str]:
    """The plain-words to-dos for BinaryHits, one per program (or check), for "Needs a decision or a request"."""
    groups: dict[tuple[str, str], list[BinaryHit]] = {}
    for b in hits:
        group = b.kind if b.kind in ("pin", "other_mod") else "part"
        groups.setdefault((group, "" if group == "pin" else b.name.lower()), []).append(b)
    out = []
    for (group, _), bs in groups.items():
        where = ", ".join(_where(b) for b in bs)
        name = f"`{bs[0].name}`" if bs[0].name else "another program"
        if group == "pin":
            out.append(f"remove the game-version check ({where}): CDAL says which game build runs "
                       "(`cdal::build()`, PORTING.md step 7)")
        elif group == "other_mod":
            out.append(f"don't write into another mod ({name}, {where}): port that part from its source, or leave "
                       "it off")
        else:
            out.append(f"the mod uses {name} ({where}), which is a mod of its own: port its source too, or leave "
                       "it out of the build and that part stays off")
    return out


LEFT_OUT_NOTE = ("A CDAL build doesn't compile these blocks (`#if 0`, or a CDAL build switch such as `#ifndef KC_CDAL`), "
                 "so their patterns, addresses and hooks don't count:")
COPIES_NOTE = "These files are exact copies of other files, so they were read once:"
MAX_COPIES = 10  # a whole second copy of the source would fill the report


def left_out_section(rep: Report) -> list[str]:
    """The report's "Code the scan left out" part, the same words as Studio's scan.rs. Empty when nothing was."""
    if not rep.left_out and not rep.copies:
        return []
    out = ["## Code the scan left out", ""]
    if rep.left_out:
        out += [LEFT_OUT_NOTE, ""] + [f"- `{b.file}:{b.line}-{b.end}` (`{b.why}`)" for b in rep.left_out] + [""]
    if rep.copies:
        out += [COPIES_NOTE, ""] + [f"- `{c.file}` (same as `{c.same_as}`)" for c in rep.copies[:MAX_COPIES]]
        if len(rep.copies) > MAX_COPIES:
            out.append(f"- and {len(rep.copies) - MAX_COPIES} more.")
        out.append("")
    return out


def to_markdown(rep: Report, db: SourceDB) -> str:
    latest = _latest(db)
    lb = latest.build if latest else "?"
    out = ["# CDAL port scan", "",
           f"Scanned {rep.files} files under `{rep.root}`. Follow `docs/agents/PORTING.md` in the CDAL SDK for "
           "each line below. Latest CDAL build: "
           f"`{lb}`" + (f" (game {latest.meta['game_version']})" if latest and latest.meta.get("game_version") else "")
           + ".", ""]
    asks: list[str] = []
    out += left_out_section(rep)

    out += ["## Byte patterns", ""]
    if not rep.patterns:
        out += ["None found.", ""]
    for h in rep.patterns:
        out.append(f"- `{h.file}:{h.line}` `{h.pattern}`")
        live = [m for m in h.matches if not m.retired]
        if not h.matches:
            out.append("  - **No CDAL id has these bytes.** Search docs/reference/ids.md by what the address does. If no id "
                       "fits: request one if other mods could use it (docs/guides/REQUEST_IDS.md), or put it in the mod's "
                       "site pack (docs/guides/PACKS.md). PORTING.md recipe 9. Don't keep the pattern in the code.")
            asks.append(f"pattern at `{h.file}:{h.line}`: find an id, request one, or add it to the site pack")
        for m in h.matches:
            where = {"same": "same bytes", "mod inside sig": f"the mod's bytes start at byte {m.offset} of the "
                     f"CDAL signature", "sig inside mod": f"the CDAL signature starts at byte {m.offset} of the "
                     "mod's pattern"}[m.how]
            state = "retired, don't use" if m.retired else (
                f"{m.status} `{m.value}` on {lb}" if m.value else f"**no value on {lb}**")
            ops = f"; CDAL's recipe: `{' ; '.join(m.ops)}`" if m.ops else "; CDAL's recipe: none (the match itself)"
            out.append(f"  - id {m.id} `{m.cpp}` ({m.kind}): {where}{ops}; {state}")
        if live:
            out.append("  - Check that the mod's own offset or RIP-relative read lands where the id points: compare "
                       "the mod's offset with the recipe above, and read the id's description in docs/reference/ids.md.")
            if any(m.id in BSX_EVENTS for m in live):
                ev = ", ".join(BSX_EVENTS[m.id] for m in live if m.id in BSX_EVENTS)
                out.append(f"  - A BSX plugin can subscribe to {ev} instead of hooking this itself.")
            if any(not m.value for m in live):
                asks.append(f"id for `{h.file}:{h.line}` has no value on {lb}: that feature must switch off")
    out.append("")

    out += ["## Hardcoded addresses", ""]
    if not rep.values:
        out += ["None that equal a CDAL value.", ""]
    for v in rep.values:
        out.append(f"- `{v.file}:{v.line}` is id {v.id} `{v.cpp}` on build {v.build} ({v.status}), if the mod "
                   f"targets that build: `{v.text}`")
    if rep.values:
        out += ["", "Hex numbers that match by chance are possible: check the id's description fits the use.", ""]

    out += ["## Hooks and patches", ""]
    if not rep.hooks:
        out += ["None found.", ""]
    for h in rep.hooks:
        out.append(f"- `{h.file}:{h.line}` {h.what}: {h.action}")
    out.append("")

    out += ["## Other programs and game-version checks", ""]
    if not rep.binaries:
        out += ["None found.", ""]
    else:
        out += [BINARIES_NOTE, ""]
    for b in rep.binaries:
        out.append(f"- {binary_line(b)}")
    if rep.binaries:
        out.append("")
    asks += binary_asks(rep.binaries)

    out += ["## Start-up", ""]
    if rep.dllmain:
        out.append("- DllMain at " + ", ".join(f"`{d}`" for d in rep.dllmain) + ". Rule: start a worker thread, "
                   "never call cdal::init() or hook inside DllMain.")
    if not rep.game_check:
        out.append("- **No CrimsonDesert.exe check found.** ASI loaders also load the mod into crashpad_handler.exe; "
                   "add `in_game_process()` (docs/agents/PORTING.md, step 3).")
        asks.append("add the CrimsonDesert.exe process check")
    else:
        out.append("- The mod checks the process name already.")
    out.append("")
    if asks:
        out += ["## Needs a decision or a request", ""] + [f"- {t}" for t in asks] + [""]
    return "\n".join(out)


def to_json(rep: Report) -> str:
    return json.dumps(asdict(rep), indent=1) + "\n"
