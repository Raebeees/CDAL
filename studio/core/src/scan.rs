//! The port scan: what porting a mod's source to CDAL involves. No game files needed.
//!
//! The same findings as `python -m cdal_tools port-scan` (python/cdal_tools/port_scan.py), so the report
//! matches whichever tool the author runs:
//! - byte patterns (quoted AOB strings, with or without spaces between the bytes) and the CDAL IDs whose signatures
//!   have the same bytes,
//! - hex numbers that equal a CDAL value on a known build (hardcoded RVAs),
//! - hook and patch calls (MinHook, SafetyHook, Detours, VirtualProtect and the like),
//! - DllMain and whether the mod checks that it runs in CrimsonDesert.exe,
//! - other programs the mod carries, embeds or loads, and checks of the game exe's hash or version.
//!
//! It reads a mod the way its CDAL build compiles it: `#if 0` blocks and blocks a CDAL build switch leaves out
//! (`#ifndef KC_CDAL`, the `#else` of `#ifdef USE_CDAL`) don't count, and a file that is an exact copy of another
//! is read once. Both are listed in the report.

use std::collections::{BTreeSet, HashMap, HashSet};
use std::io::Read;
use std::path::Path;
use std::sync::OnceLock;

use rayon::prelude::*;
use regex::Regex;
use serde::Serialize;

use crate::catalog::{Catalog, Id};
use crate::text;
use crate::{Error, Result};

pub const SOURCE_EXTS: &[&str] = &[
    ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm", ".tpp", ".rs", ".zig",
    ".cs", ".lua", ".py", ".ini", ".json", ".toml", ".txt", ".cfg", ".yaml", ".yml",
];
/// Code files where a hardcoded game PE TimeDateStamp hex literal marks a build-pinned address table
/// (data/config files like pack.json legitimately store pe_timestamp metadata).
pub const CODE_EXTS: &[&str] = &[
    ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm", ".tpp", ".rs", ".zig",
    ".cs", ".lua", ".py",
];
pub const MIN_PE_TIMESTAMP: u32 = 0x1000_0000;
/// Files the C preprocessor (or C#'s) reads: their #if blocks decide what a CDAL build compiles.
pub const PREPROCESSED_EXTS: &[&str] = &[
    ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm", ".tpp", ".cs",
];
const CPP_EXTS: &[&str] = &[
    ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".inc", ".ixx", ".cppm", ".tpp",
];
/// A quoted string of fewer bytes is not read as a pattern.
pub const MIN_BYTES: usize = 4;
/// Bundled libraries: their hook calls and patterns are not the mod's own.
pub const VENDOR_DIRS: &[&str] = &[
    ".git",
    ".vs",
    ".vscode",
    "build",
    "out",
    "bin",
    "obj",
    "x64",
    "external",
    "extern",
    "third_party",
    "thirdparty",
    "3rdparty",
    "vendor",
    "deps",
    "lib",
    "libs",
    "minhook",
    "safetyhook",
    "zydis",
    "imgui",
    "kiero",
    "detours",
    "polyhook",
    "node_modules",
    "target",
    "_deps",
    "cdal",
    "packaging",
];
pub const MAX_FILE: u64 = 4 << 20;

/// (regex, what it is, what to do), in port_scan.py's order; the first that matches a line wins.
const HOOK_CALLS: &[(&str, &str, &str)] = &[
    (r"\bMH_CreateHookApi(?:Ex)?\s*\(", "MinHook hook on a DLL export",
     "Not a game address, so no CDAL id. Keep it, or move it to cdal::hooks::FunctionHook::install_at with the export's address so it shows in CDAL/hooks.log."),
    (r"\bMH_CreateHook(?:Ex)?\s*\(", "MinHook function hook",
     "Recipe 1: cdal::hooks::FunctionHook::install(id, ...) if the target is in CrimsonDesert.exe; recipe 8 if it is a Windows or DirectX function."),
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
];

/// Other programs the mod carries or loads, and game-version pins: the same lists as port_scan.py.
pub const BINARY_EXTS: &[&str] = &[".asi", ".dll"];
/// Build output and editor state: a .asi there is the mod's own build. Bundled-library folders are read here.
pub const BUILD_DIRS: &[&str] = &[
    ".git", ".vs", ".vscode", ".idea", "build", "out", "obj", "x64", "x86", "debug", "release", "target", "node_modules",
    "_deps",
];
/// Files a mod may carry that are not mods: CDAL itself, ASI loaders, runtimes, MinHook's DLL.
pub const KNOWN_BINARIES: &[&str] = &[
    "cdal.dll", "bsx.dll", "dinput8.dll", "version.dll", "winmm.dll", "dxgi.dll", "d3d11.dll", "d3d12.dll", "dsound.dll",
    "xinput1_3.dll", "xinput1_4.dll", "minhook.dll", "minhook.x64.dll", "minhook.x86.dll", "vcruntime140.dll",
    "vcruntime140_1.dll", "msvcp140.dll", "ucrtbase.dll", "d3dcompiler_47.dll",
];
/// Windows and graphics-driver DLLs a mod may load by name: not another mod.
const SYSTEM_DLLS: &[&str] = &[
    "kernel32", "kernelbase", "user32", "ntdll", "advapi32", "shell32", "shlwapi", "ole32", "oleaut32", "ws2_32", "winmm",
    "version", "dbghelp", "psapi", "gdi32", "gdiplus", "comctl32", "comdlg32", "combase", "bcrypt", "crypt32", "wininet", "winhttp",
    "setupapi", "hid", "dwmapi", "uxtheme", "imm32", "opengl32", "vulkan-1", "d3d9", "d3d10", "d3d10_1", "d3d11", "d3d11on12",
    "d3d12", "dxgi", "dxcore", "d3dcompiler_43", "d3dcompiler_46", "d3dcompiler_47", "d2d1", "dwrite", "dcomp",
    "windowscodecs", "dinput8", "xinput1_3", "xinput1_4", "xinput9_1_0", "xaudio2_9", "xaudio2_8", "xaudio2_7", "nvapi64",
    "amd_ags_x64", "sl.interposer", "steam_api64", "msvcrt", "ucrtbase", "vcruntime140", "vcruntime140_1", "msvcp140", "msvcp140_1",
    "concrt140", "dsound", "avrt", "mmdevapi", "mf", "mfcore", "mfplat", "mfreadwrite", "evr", "dxva2", "propsys",
    "secur32", "iphlpapi", "powrprof", "shcore", "rpcrt4", "wintrust", "msimg32", "cdal", "bsx",
];
const EXEC_EXTS: &[&str] = &[".asi", ".dll", ".exe", ".sys", ".ocx", ".scr", ".com", ".cpl", ".drv"];
const ARCHIVE_OR_PE_MAGICS: &[&[u8]] = &[
    b"MZ",
    b"PK\x03\x04",
    b"PK\x05\x06",
    b"7z\xbc\xaf\x27\x1c",
    b"Rar!\x1a\x07",
    b"MSCF",
    b"\x1f\x8b",
    b"\x28\xb5\x2f\xfd",
    b"\xfd7zXZ\x00",
];
const FUNC_KEYWORDS: &[&str] = &[
    "if", "else", "for", "while", "switch", "catch", "do", "try", "__try", "__except", "__finally",
    "sizeof", "decltype", "alignas", "static_assert", "namespace", "class", "struct", "enum", "union",
    "return", "extern", "template", "typename", "operator",
];
const CALL_PREV_KEYWORDS: &[&str] = &["return", "else", "co_return", "await", "co_await"];
const ASSET_EXTS: &[&str] = &[
    ".mp4", ".webm", ".mkv", ".avi", ".mov", ".wmv", ".bik", ".bk2", ".m4v",
    ".wav", ".mp3", ".ogg", ".flac", ".wem", ".bnk", ".aac", ".m4a", ".opus",
    ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp", ".ico", ".cur", ".dds", ".tga", ".svg", ".ktx", ".ktx2", ".hdr", ".exr",
    ".ttf", ".otf", ".woff", ".woff2", ".ttc", ".fnt",
    ".hlsl", ".glsl", ".fx", ".cso", ".spv", ".vert", ".frag", ".obj", ".fbx", ".gltf", ".glb",
    ".txt", ".json", ".ini", ".cfg", ".toml", ".yaml", ".yml", ".xml", ".csv", ".tsv", ".md", ".html", ".css", ".lang", ".po", ".mo", ".log",
    ".uibin", ".uibinary",
];
pub const EMBED_EXTS: &[&str] = &[".rc", ".asm", ".s"];

/// IDs a BSX plugin gets as events instead of hooking them.
pub fn bsx_event(id: u32) -> Option<&'static str> {
    match id {
        33 => Some("BSX_EVENT_FRAME"),
        41 => Some("BSX_EVENT_SAVE_LOAD"),
        34 => Some("BSX_EVENT_EQUIP"),
        35 => Some("BSX_EVENT_UNEQUIP"),
        _ => None,
    }
}

struct Res {
    pattern: Regex,
    piece: Regex,
    hex: Regex,
    pe_ts_hex: Regex,
    hooks: Vec<(Regex, &'static str, &'static str)>,
    dllmain: Regex,
    game_check: Regex,
    comment: Regex,
    note: Regex,
    load: Regex,
    load_ident: Regex,
    append_str_tail: Regex,
    mh_create: Regex,
    vp_call: Regex,
    direct_gpa_literal: Regex,
    direct_gpa_var: Regex,
    mh_target_var: Regex,
    dx_iface_decl: Regex,
    dx_iface_type: Regex,
    ns_header: Regex,
    lambda_header: Regex,
    func_name: Regex,
    ident_exact: Regex,
    cpp_cast_prefix: Regex,
    c_cast_prefix: Regex,
    param_arr_tail: Regex,
    param_ident_tail: Regex,
    ret_arrow_tail: Regex,
    func_qual_tail: Regex,
    using_typedef: Regex,
    prev_ident_tail: Regex,
    vt_index_exact: Regex,
    assign_simple: Regex,
    direct_mod_lit: Regex,
    direct_mod_var: Regex,
    vp_base_var: Regex,
    init_token: Regex,
    single_str_init: Regex,
    embed_res: Regex,
    embed_src: Regex,
    dll_name: Regex,
    find_resource: Regex,
    non_bin_res: Regex,
    quoted_str: Regex,
    write_file: Regex,
    pin_line: Regex,
    hash: Regex,
    exe_name: Regex,
    asi_name: Regex,
    memory_write: Regex,
    directive: Regex,
    define: Regex,
    switch: Regex,
    not_switch: Regex,
    term: Regex,
    cond_comment: Regex,
}

/// A line that is only a comment (C/C++ `//`, a block comment line, an INI `;`, Lua `--`): patterns, addresses,
/// hook calls and DllMain on it are not code. Unlike `comment`, `#` lines are code here (`#define SIG "48 8B ..."`).
/// Same rule as `comment_line` in python/cdal_tools/port_scan.py.
fn comment_line(r: &Res, line: &str) -> bool {
    if !r.note.is_match(line) {
        return false;
    }
    // `/* note */ code` is code after the comment.
    !(line.trim_start().starts_with("/*") && line.split_once("*/").is_some_and(|(_, rest)| !rest.trim().is_empty()))
}

fn res() -> &'static Res {
    static R: OnceLock<Res> = OnceLock::new();
    R.get_or_init(|| Res {
        // One run is a byte or wildcard ("48", "?", "??"), or several written together ("48895C24??").
        pattern: Regex::new(&format!(r#"["'`]\s*({RUN}(?:[ \t]+{RUN})*)\s*["'`]"#)).unwrap(),
        // A string literal that goes on from the line before ("48 8B 05 " / "?? ?? 48 85 C0"): C and C++ join them.
        piece: Regex::new(&format!(r#"^\s*["'`]\s*({RUN}(?:[ \t]+{RUN})*)\s*["'`]"#)).unwrap(),
        hex: Regex::new(r"\b0[xX]([0-9A-Fa-f]{5,8})\b").unwrap(),
        pe_ts_hex: Regex::new(r"\b0[xX]([0-9A-Fa-f]{8})(?:[uUlL]{0,3})\b").unwrap(),
        hooks: HOOK_CALLS.iter().map(|(r, w, a)| (Regex::new(r).unwrap(), *w, *a)).collect(),
        dllmain: Regex::new(r"\bDllMain\s*\(").unwrap(),
        game_check: Regex::new(r#"(?i)L?["']CrimsonDesert\.exe["']|\bin_game_process\s*\("#).unwrap(),
        comment: Regex::new(r"^\s*(//|/\*|\*|#|;|--)").unwrap(),
        note: Regex::new(r"^\s*(//|/\*|\*(?:\s|/|$)|;|--)").unwrap(),
        load: Regex::new(r#"\bLoadLibrary(?:Ex)?[AW]?\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:(?:L|u8|u)?["']([^"']*)["'])?"#).unwrap(),
        load_ident: Regex::new(r"^\bLoadLibrary(?:Ex)?[AW]?\s*\(\s*([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:,|\))").unwrap(),
        append_str_tail: Regex::new(r#"^(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']\s*\)?$"#).unwrap(),
        mh_create: Regex::new(r"\bMH_CreateHook(?:Ex)?\s*\(").unwrap(),
        vp_call: Regex::new(r"\bVirtualProtect\s*\(").unwrap(),
        direct_gpa_literal: Regex::new(
            r#"^\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*GetProcAddress\s*\(\s*(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']"#,
        )
        .unwrap(),
        direct_gpa_var: Regex::new(
            r"^\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*GetProcAddress\s*\(\s*([A-Za-z_]\w*)\s*,",
        )
        .unwrap(),
        mh_target_var: Regex::new(
            r"^\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*([A-Za-z_]\w*)\s*(?:,|\))",
        )
        .unwrap(),
        dx_iface_decl: Regex::new(r"\b(?:IDXGI\w*|ID3D(?:9|10|11|12)\w*|IDirect3D\w*)\s*\*+\s*(?:const\s+)?([A-Za-z_]\w*)\b").unwrap(),
        dx_iface_type: Regex::new(r"\b(?:IDXGI\w*|ID3D(?:9|10|11|12)\w*|IDirect3D\w*)\b").unwrap(),
        ns_header: Regex::new(r"(?:^|\s)namespace\s+([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)$").unwrap(),
        lambda_header: Regex::new(r"\b([A-Za-z_]\w*)\s*=\s*\[[^\]]*\]\s*\(([^)]*)\)\s*(?:mutable\s*)?(?:->[^\{]*)?$").unwrap(),
        func_name: Regex::new(r"([A-Za-z_]\w*(?:::[A-Za-z_]\w*)?)\s*$").unwrap(),
        ident_exact: Regex::new(r"^[A-Za-z_]\w*$").unwrap(),
        cpp_cast_prefix: Regex::new(r"^(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(").unwrap(),
        c_cast_prefix: Regex::new(r"^\(\s*[A-Za-z_][\w\s:*&<>]*\)\s*").unwrap(),
        param_arr_tail: Regex::new(r"\[[^\]]*\]\s*$").unwrap(),
        param_ident_tail: Regex::new(r"([A-Za-z_]\w*)\s*$").unwrap(),
        ret_arrow_tail: Regex::new(r"\s*->\s*[^\{]+$").unwrap(),
        func_qual_tail: Regex::new(r"(?:\s+(?:const|noexcept(?:\([^)]*\))?|override|final|volatile|&|&&))+\s*$").unwrap(),
        using_typedef: Regex::new(r"^\s*(?:using|typedef)\b").unwrap(),
        prev_ident_tail: Regex::new(r"([A-Za-z_]\w*)$").unwrap(),
        vt_index_exact: Regex::new(r"^([A-Za-z_]\w*)\s*\[[^\]]+\]$").unwrap(),
        assign_simple: Regex::new(r"\b([A-Za-z_]\w*)\s*=([^;]+)").unwrap(),
        direct_mod_lit: Regex::new(
            r#"^(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']"#,
        )
        .unwrap(),
        direct_mod_var: Regex::new(
            r"^(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:,|\))",
        )
        .unwrap(),
        vp_base_var: Regex::new(r"^([A-Za-z_]\w*)(?:\s*\[[^\]]+\]|\s*\+\s*[^,;)]+)?$").unwrap(),
        init_token: Regex::new(r"\b(?:TEXT|_T|L|u8|u)\b|[(),\s]+").unwrap(),
        single_str_init: Regex::new(
            r#"(?m)^(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']*)["']\s*\)?\s*(?:;|,|$)"#,
        )
        .unwrap(),
        embed_res: Regex::new(r#"(?i)\bRCDATA\b|["'][^"']*\.(?:asi|dll)["']"#).unwrap(),
        embed_src: Regex::new(r"(?i)^\s*#\s*embed\b|\bincbin\b|\{\s*0[xX]4[dD]\s*,\s*0[xX]5[aA]\s*,").unwrap(),
        dll_name: Regex::new(r#"(?i)["']([^"']*\.dll)["']"#).unwrap(),
        find_resource: Regex::new(r"\bFindResource(?:Ex)?[AW]?\s*\(").unwrap(),
        non_bin_res: Regex::new(
            r"(?i)\bRT_(?:ICON|GROUP_ICON|BITMAP|CURSOR|GROUP_CURSOR|FONT|FONTDIR|STRING|DIALOG|MENU|ACCELERATOR|MANIFEST|VERSION|HTML)\b",
        )
        .unwrap(),
        quoted_str: Regex::new(r#"["']([^"']+)["']"#).unwrap(),
        write_file: Regex::new(r"\bWriteFile\s*\(|\bCreateFile[AW2]?\s*\(|\bstd::ofstream\b|\bfwrite\s*\(").unwrap(),
        pin_line: Regex::new(
            r"\b(?:TimeDateStamp|SizeOfImage)\b.*(?:==|!=)|(?:==|!=).*\b(?:TimeDateStamp|SizeOfImage)\b|\bGetFileVersionInfo(?:Size)?(?:Ex)?[AW]?\s*\(",
        )
        .unwrap(),
        hash: Regex::new(r"(?i)\b(?:BCrypt(?:Create)?Hash\w*|Crypt(?:Create)?Hash\w*|sha(?:1|256|512)\w*|crc32\w*|md5\w*)\s*\(").unwrap(),
        exe_name: Regex::new(r"(?i)CrimsonDesert\.exe|\bGetModuleFileName(?:Ex)?[AW]?\s*\(").unwrap(),
        asi_name: Regex::new(r#"(?i)["']([^"'\\/]*[\\/])*([^"'\\/]+\.asi)["']"#).unwrap(),
        memory_write: Regex::new(r"\bWriteProcessMemory\s*\(|\bVirtualProtect(?:Ex)?\s*\(|\bmemcpy\s*\(").unwrap(),
        directive: Regex::new(r"^\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)$").unwrap(),
        define: Regex::new(r"^\s*#\s*define\s+(\w+)").unwrap(),
        // A macro that switches a mod's CDAL build on: KC_CDAL, USE_CDAL, WITH_CDAL, CDAL, CDAL_BUILD. CDAL's own
        // macros (CDAL_SHARED, CDAL_HAS_HOOKS) and other names with CDAL inside (FASTLOAD_CDAL_SCAN_TEST) are not.
        switch: Regex::new(r"(?i)^(?:(?:\w+_)?CDAL|CDAL_(?:BUILD|PORT|ENABLED?|ON))$").unwrap(),
        // ...and not one that means the opposite (NO_CDAL, DISABLE_CDAL).
        not_switch: Regex::new(r"(?i)(?:^|_)(?:NO|NOT|WITHOUT|DISABLE|DISABLED|OFF|STANDALONE|LEGACY)_").unwrap(),
        term: Regex::new(r"^(?:defined\s*\(\s*(\w+)\s*\)|defined\s+(\w+)|(\w+))$").unwrap(),
        cond_comment: Regex::new(r"//.*$|/\*.*?\*/").unwrap(),
    })
}

const RUN: &str = r"(?:(?:[0-9A-Fa-f]{2}|\?\?)+|\?)";

/// A pattern as the report writes it, one byte per token ("48895C24??" -> "48 89 5C 24 ??"), and whether any bytes
/// were written together. Same as `spaced` in port_scan.py.
pub fn spaced(text: &str) -> (String, bool) {
    let mut out: Vec<&str> = Vec::new();
    let mut joined = false;
    for run in text.split_whitespace() {
        if run.len() <= 2 {
            out.push(run);
        } else {
            joined = true;
            out.extend((0..run.len()).step_by(2).map(|i| &run[i..(i + 2).min(run.len())]));
        }
    }
    (out.join(" "), joined)
}

/// Whether a macro switches a mod's CDAL build on (KC_CDAL, USE_CDAL): it then counts as defined.
pub fn cdal_switch(name: &str) -> bool {
    let r = res();
    r.switch.is_match(name) && !r.not_switch.is_match(name)
}

fn term(t: &str) -> Option<bool> {
    let mut t = t.trim();
    let mut neg = false;
    loop {
        if let Some(rest) = t.strip_prefix('!') {
            neg = !neg;
            t = rest.trim();
        } else if t.starts_with('(') && t.ends_with(')') && t.len() >= 2 {
            t = t[1..t.len() - 1].trim();
        } else {
            break;
        }
    }
    let c = res().term.captures(t)?;
    let name = c.get(1).or(c.get(2)).or(c.get(3))?.as_str();
    let v = match name {
        "0" => false,
        "1" => true,
        n if cdal_switch(n) => true,
        _ => return None,
    };
    Some(v != neg)
}

/// What a CDAL build makes of one #if line: Some(true) (compiled), Some(false) (left out) or None (can't tell).
/// Only `0`, `1` and CDAL build switches are known; `&&` is false when any term is. Same as port_scan.py.
pub fn condition(kind: &str, rest: &str) -> Option<bool> {
    let rest = res().cond_comment.replace_all(rest, "");
    let rest = rest.trim();
    if kind == "ifdef" || kind == "ifndef" {
        let name = rest.split_whitespace().next().unwrap_or("");
        return cdal_switch(name).then_some(kind == "ifdef");
    }
    if rest.contains("||") || rest.is_empty() {
        return None;
    }
    let vals: Vec<Option<bool>> = rest.split("&&").map(term).collect();
    if vals.contains(&Some(false)) {
        Some(false)
    } else if vals.iter().all(|v| *v == Some(true)) {
        Some(true)
    } else {
        None
    }
}

/// Which lines (by index) a CDAL build leaves out, and the left-out parts as (first line, end line, why).
/// Directive lines are kept. `#ifndef X` followed by `#define X` is an include guard. Same as port_scan.py.
pub fn left_out(lines: &[&str]) -> (Vec<bool>, Vec<(usize, usize, String)>) {
    struct Frame {
        cur: Option<bool>,
        taken: bool,
        unknown: bool,
        why: String,
    }
    let r = res();
    let mut out = vec![false; lines.len()];
    let mut parts = Vec::new();
    let mut stack: Vec<Frame> = Vec::new();
    let mut start: Option<(usize, String)> = None;
    let off = |st: &[Frame]| st.iter().any(|f| f.cur == Some(false));
    for (i, line) in lines.iter().enumerate() {
        let Some(m) = r.directive.captures(line) else {
            out[i] = off(&stack);
            continue;
        };
        let (kind, rest) = (m.get(1).unwrap().as_str(), m.get(2).map_or("", |x| x.as_str()));
        let was = off(&stack);
        match kind {
            "if" | "ifdef" | "ifndef" => {
                let mut c = condition(kind, rest);
                if kind == "ifndef" && c.is_some() {
                    let next = lines[i + 1..].iter().find(|l| !l.trim().is_empty()).copied().unwrap_or("");
                    if r.define.captures(next).is_some_and(|d| Some(&d[1]) == rest.split_whitespace().next()) {
                        c = None;
                    }
                }
                stack.push(Frame { cur: c, taken: c == Some(true), unknown: c.is_none(), why: line.trim().to_string() });
            }
            _ if stack.is_empty() => continue,
            "endif" => {
                stack.pop();
            }
            _ => {
                let f = stack.last_mut().unwrap();
                let c = if f.taken {
                    Some(false)
                } else if kind == "else" {
                    if f.unknown { None } else { Some(true) }
                } else {
                    match condition("if", rest) {
                        Some(true) if f.unknown => None,
                        c => c,
                    }
                };
                f.cur = c;
                f.taken |= c == Some(true);
                f.unknown |= c.is_none();
            }
        }
        let now = off(&stack);
        if now && !was {
            let why = stack.iter().find(|f| f.cur == Some(false)).map(|f| f.why.clone()).unwrap_or_default();
            start = Some((i + 1, why));
        } else if was && !now {
            if let Some((a, why)) = start.take() {
                parts.push((a, i + 1, why));
            }
        }
    }
    if let Some((a, why)) = start {
        parts.push((a, lines.len(), why));
    }
    (out, parts)
}

pub type Pat = Vec<Option<u8>>;

pub fn parse_pattern(text: &str) -> Pat {
    text.split_whitespace()
        .map(|t| {
            if t.starts_with('?') {
                None
            } else {
                u8::from_str_radix(t, 16).ok()
            }
        })
        .collect()
}

/// Patterns shorter than this are reported only when they are exactly a CDAL signature.
pub const MIN_PATTERN: usize = 6;

fn fits(longer: &[Option<u8>], shorter: &[Option<u8>], at: usize) -> bool {
    shorter.iter().enumerate().all(|(i, b)| match (longer[at + i], b) {
        (Some(a), Some(b)) => a == *b,
        _ => true,
    })
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize)]
pub enum How {
    #[serde(rename = "same")]
    Same,
    #[serde(rename = "mod inside sig")]
    ModInsideSig,
    #[serde(rename = "sig inside mod")]
    SigInsideMod,
}

fn is_generic_prologue(pat: &[Option<u8>]) -> bool {
    let n = pat.len();
    if n == 0 {
        return false;
    }
    let mut i = 0;
    while i < n {
        let b0 = pat[i];
        if matches!(b0, Some(0x50..=0x57)) {
            i += 1;
        } else if matches!(b0, Some(0x40 | 0x41)) && i + 1 < n && matches!(pat[i + 1], Some(0x50..=0x57)) {
            i += 2;
        } else if matches!(b0, Some(0x48 | 0x4C))
            && i + 4 < n
            && pat[i + 1] == Some(0x89)
            && pat[i + 2].is_some_and(|m| (m & 0xC7) == 0x44)
            && pat[i + 3] == Some(0x24)
        {
            i += 5;
        } else if matches!(b0, Some(0x48 | 0x4C))
            && i + 3 < n
            && pat[i + 1] == Some(0x89)
            && pat[i + 2].is_some_and(|m| (m & 0xC7) == 0x40)
        {
            i += 4;
        } else if b0 == Some(0x48) && i + 3 < n && pat[i + 1] == Some(0x83) && pat[i + 2] == Some(0xEC) {
            i += 4;
        } else if b0 == Some(0x48) && i + 2 < n && pat[i + 1] == Some(0x8B) && matches!(pat[i + 2], Some(0xC4 | 0xEC)) {
            i += 3;
        } else {
            return false;
        }
    }
    true
}

/// How a mod's pattern relates to a CDAL signature, and where the shorter starts inside the longer.
/// At least 6 fixed bytes must agree, so short generic patterns don't match everything.
pub fn overlap(m: &[Option<u8>], sig: &[Option<u8>]) -> Option<(How, usize)> {
    if m.len() == sig.len() && fits(m, sig, 0) {
        return Some((How::Same, 0));
    }
    let (longer, shorter, how) = if sig.len() > m.len() {
        (sig, m, How::ModInsideSig)
    } else {
        (m, sig, How::SigInsideMod)
    };
    if shorter.len() > longer.len() || is_generic_prologue(shorter) {
        return None;
    }
    for at in 0..=(longer.len() - shorter.len()) {
        if fits(longer, shorter, at) {
            let fixed = shorter
                .iter()
                .enumerate()
                .filter(|(i, b)| b.is_some() && longer[at + i].is_some())
                .count();
            if fixed >= 6 {
                return Some((how, at));
            }
        }
    }
    None
}

#[derive(Debug, Clone, Serialize)]
pub struct Match {
    pub id: u32,
    pub name: String,
    pub cpp: String,
    pub kind: String,
    pub how: How,
    pub offset: usize,
    pub ops: Vec<String>,
    pub value: Option<String>,
    pub status: Option<String>,
    pub retired: bool,
}

#[derive(Debug, Clone, Serialize)]
pub struct PatternHit {
    pub file: String,
    pub line: usize,
    pub pattern: String,
    pub matches: Vec<Match>,
}

#[derive(Debug, Clone, Serialize)]
pub struct ValueHit {
    pub file: String,
    pub line: usize,
    pub text: String,
    pub id: u32,
    pub name: String,
    pub cpp: String,
    pub build: String,
    pub status: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct HookHit {
    pub file: String,
    pub line: usize,
    pub what: String,
    pub action: String,
    pub text: String,
}

/// Another program the mod carries or loads, or a check of the game exe's version (port_scan.py's BinaryHit).
/// `kind`: "file" (an .asi or DLL in the mod's folder; `line` 0), "embed", "load", "extract", "pin" or "other_mod".
#[derive(Debug, Clone, Serialize, serde::Deserialize, PartialEq)]
pub struct BinaryHit {
    pub file: String,
    pub line: usize,
    pub kind: String,
    pub name: String,
    pub text: String,
}

/// Lines a CDAL build doesn't compile: an `#if 0` block, or one a CDAL build switch leaves out (port_scan.py's LeftOut).
/// `line` is the #if, #else or #elif line that starts the left-out part, `end` the line that ends it, `why` the
/// block's #if line as written.
#[derive(Debug, Clone, Serialize, serde::Deserialize, PartialEq)]
pub struct LeftOut {
    pub file: String,
    pub line: usize,
    pub end: usize,
    pub why: String,
}

/// A file with exactly the text of another (the first by path): read once, so its findings count once.
#[derive(Debug, Clone, Serialize, serde::Deserialize, PartialEq)]
pub struct Copy {
    pub file: String,
    pub same_as: String,
}

#[derive(Debug, Clone, Default, Serialize)]
pub struct Report {
    pub root: String,
    pub files: usize,
    pub patterns: Vec<PatternHit>,
    pub values: Vec<ValueHit>,
    pub hooks: Vec<HookHit>,
    pub dllmain: Vec<String>,
    pub game_check: bool,
    /// Other programs the mod carries or loads, and game-version pins.
    pub binaries: Vec<BinaryHit>,
    /// The newest build in the catalog, which statuses refer to.
    pub latest_build: Option<String>,
    /// Blocks a CDAL build doesn't compile, which the scan didn't count.
    pub left_out: Vec<LeftOut>,
    /// Files that are exact copies of another, read once.
    pub copies: Vec<Copy>,
}

/// Files Studio and `port-scan -o` write into a mod's folder (plan, per-feature code, agent prompt, report).
/// They name patterns and IDs but aren't the mod's code, so scans and Check skip them. Same as port_scan.py.
pub fn is_generated(p: &Path) -> bool {
    let n = p.file_name().map(|n| n.to_string_lossy().to_lowercase()).unwrap_or_default();
    n.starts_with("cdal-port-") || n.starts_with("cdal-agent-")
}

pub fn source_files(root: &Path, vendor: bool) -> Result<Vec<std::path::PathBuf>> {
    if root.is_file() {
        return Ok(vec![root.to_path_buf()]);
    }
    let skip = |d: &str| !vendor && (VENDOR_DIRS.contains(&d.to_lowercase().as_str()) || d.starts_with('.'));
    Ok(text::walk_checked(root, &skip)?
        .into_iter()
        .filter(|p| SOURCE_EXTS.contains(&text::ext_lower(p).as_str()))
        .filter(|p| !is_generated(p))
        .filter(|p| std::fs::metadata(p).map(|m| m.len() <= MAX_FILE).unwrap_or(false))
        .collect())
}

/// The folder that really holds a mod's source. A GitHub or Nexus download often unzips into a folder
/// that only holds one more folder (`Mod@1a2b3c4/Mod/src/...`); this steps into such wrappers, so paths
/// read `src/...`. Files the archiver adds (`__MACOSX`, `.DS_Store`, hidden files) don't count.
pub fn source_root(p: &Path) -> std::path::PathBuf {
    let mut cur = p.to_path_buf();
    for _ in 0..4 {
        let Ok(rd) = std::fs::read_dir(&cur) else { break };
        let entries: Vec<_> = rd
            .flatten()
            .filter(|e| {
                let n = e.file_name().to_string_lossy().to_string();
                !n.starts_with('.') && n != "__MACOSX" && !n.eq_ignore_ascii_case("desktop.ini")
            })
            .collect();
        match entries.as_slice() {
            [one] if one.file_type().map(|t| t.is_dir()).unwrap_or(false) => cur = one.path(),
            _ => break,
        }
    }
    cur
}

struct Prepared<'a> {
    sigs: Vec<(&'a Id, Pat, &'a [String])>,
    by_value: HashMap<u64, Vec<(&'a Id, &'a str, &'a str)>>,
    pe_timestamps: HashMap<u32, String>,
}

/// Known real game-build PE timestamps (>= 0x10000000) to build names, for detecting private pin tables.
pub fn build_pe_timestamps(cat: &Catalog) -> HashMap<u32, String> {
    cat.builds
        .iter()
        .filter(|b| b.pe_timestamp >= MIN_PE_TIMESTAMP)
        .map(|b| (b.pe_timestamp, b.build.clone()))
        .collect()
}

fn prepare(cat: &Catalog) -> Prepared<'_> {
    let mut sigs = Vec::new();
    for s in &cat.ids {
        for g in &s.signatures {
            if !["rtti ", "str ", "wstr "].iter().any(|p| g.pattern.starts_with(p)) {
                sigs.push((s, parse_pattern(&g.pattern), g.ops.as_slice()));
            }
        }
    }
    let mut by_value: HashMap<u64, Vec<(&Id, &str, &str)>> = HashMap::new();
    for b in &cat.builds {
        for s in &cat.ids {
            if let Some(v) = s.value_on(&b.build) {
                if s.kind != "offset" && v.value >= 0x1000 {
                    by_value.entry(v.value).or_default().push((s, &b.build, &v.status));
                }
            }
        }
    }
    let pe_timestamps = build_pe_timestamps(cat);
    Prepared { sigs, by_value, pe_timestamps }
}

/// Patterns, values and hooks of one file's text.
#[derive(Default)]
struct FileResult {
    patterns: Vec<PatternHit>,
    values: Vec<ValueHit>,
    hooks: Vec<HookHit>,
    dllmain: Vec<String>,
    game_check: bool,
    binaries: Vec<BinaryHit>,
    left_out: Vec<LeftOut>,
    cpp_kept: Option<String>,
}

fn match_pattern(cat: &Catalog, prep: &Prepared, pat: &Pat) -> Vec<Match> {
    let latest = cat.latest();
    let mut found: Vec<Match> = Vec::new();
    let mut seen: HashSet<(u32, How, usize)> = HashSet::new();
    for (s, sig, ops) in &prep.sigs {
        if let Some((how, off)) = overlap(pat, sig) {
            if seen.insert((s.id, how, off)) {
                let v = latest.and_then(|b| s.value_on(&b.build));
                found.push(Match {
                    id: s.id,
                    name: s.name.clone(),
                    cpp: s.cpp.clone(),
                    kind: s.kind.clone(),
                    how,
                    offset: off,
                    ops: ops.to_vec(),
                    value: v.map(|v| format!("0x{:X}", v.value)),
                    status: v.map(|v| v.status.clone()),
                    retired: s.retired,
                });
            }
        }
    }
    // One line per id: same bytes first, else the first overlap.
    let mut order: Vec<u32> = Vec::new();
    let mut best: HashMap<u32, Match> = HashMap::new();
    for m in found {
        match best.get(&m.id) {
            None => {
                order.push(m.id);
                best.insert(m.id, m);
            }
            Some(b) if m.how == How::Same && b.how != How::Same => {
                best.insert(m.id, m);
            }
            _ => {}
        }
    }
    let mut out: Vec<Match> = order.into_iter().filter_map(|i| best.remove(&i)).collect();
    out.sort_by_key(|m| (m.retired, m.how != How::Same, m.id));
    out
}

/// Returns `content` with lines a CDAL build leaves out (`#if 0`, `#ifndef KC_CDAL`, `#else` of `#ifdef USE_CDAL`)
/// blanked to empty lines, preserving 1-based line numbers.
pub fn strip_left_out(content: &str) -> String {
    let mut lines = text::splitlines(content);
    let (dropped, _) = left_out(&lines);
    for (l, d) in lines.iter_mut().zip(dropped) {
        if d {
            *l = "";
        }
    }
    lines.join("\n")
}

fn is_system_dll_proc_hook(r: &Res, lines: &[&str], idx: usize) -> bool {
    let Some(m) = r.mh_create.find(lines[idx]) else {
        return false;
    };
    let args = &lines[idx][m.end()..];
    if let Some(dm) = r.direct_gpa_literal.captures(args) {
        return system_dll(&dm[1]);
    }
    let mut mod_var: Option<String> = None;
    let mut gpa_idx = idx;
    if let Some(vm) = r.direct_gpa_var.captures(args) {
        mod_var = Some(vm[1].to_string());
    } else if let Some(tm) = r.mh_target_var.captures(args) {
        let target_var = &tm[1];
        let pat = format!(
            r#"\b{}\s*=\s*[^=;]*\bGetProcAddress\s*\(\s*(?:(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']|([A-Za-z_]\w*)\s*,)"#,
            regex::escape(target_var)
        );
        let gpa_assign_re = Regex::new(&pat).unwrap();
        for j in (idx.saturating_sub(12)..=idx).rev() {
            if comment_line(r, lines[j]) {
                continue;
            }
            if let Some(am) = gpa_assign_re.captures(lines[j]) {
                if let Some(dll) = am.get(1) {
                    return system_dll(dll.as_str());
                }
                if let Some(mv) = am.get(2) {
                    mod_var = Some(mv.as_str().to_string());
                    gpa_idx = j;
                    break;
                }
            }
        }
    } else {
        return false;
    }
    let Some(mod_var) = mod_var else {
        return false;
    };
    let pat = format!(
        r#"\b{}\s*=\s*[^=;]*\b(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']"#,
        regex::escape(&mod_var)
    );
    let mod_assign_re = Regex::new(&pat).unwrap();
    let pat_var = format!(
        r"\b{}\s*=\s*[^=;]*\b(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:,|\))",
        regex::escape(&mod_var)
    );
    let mod_assign_var_re = Regex::new(&pat_var).unwrap();
    let mut code_text: Option<String> = None;
    for k in (gpa_idx.saturating_sub(15)..=gpa_idx).rev() {
        if comment_line(r, lines[k]) {
            continue;
        }
        if let Some(mm) = mod_assign_re.captures(lines[k]) {
            return system_dll(&mm[1]);
        }
        if let Some(mv) = mod_assign_var_re.captures(lines[k]) {
            let ct = code_text.get_or_insert_with(|| {
                lines.iter().copied().filter(|l| !comment_line(r, l)).collect::<Vec<_>>().join("\n")
            });
            if load_var_is_system_dlls(r, &mv[1], ct) {
                return true;
            }
        }
    }
    false
}

fn rc_line_is_non_pe_asset(r: &Res, line: &str, rc_dir: Option<&Path>, scan_root: Option<&Path>) -> bool {
    let (Some(rc_dir), Some(scan_root)) = (rc_dir, scan_root) else {
        return false;
    };
    let Ok(root_canon) = std::fs::canonicalize(scan_root) else {
        return false;
    };
    let mut has_asset = false;
    for c in r.quoted_str.captures_iter(line) {
        let rref = &c[1];
        let low = rref.to_lowercase();
        if EXEC_EXTS.iter().any(|ext| low.ends_with(ext)) {
            return false;
        }
        if ASSET_EXTS.iter().any(|ext| low.ends_with(ext)) {
            has_asset = true;
            continue;
        }
        let cand = rc_dir.join(rref.replace('\\', "/"));
        let Ok(cand_canon) = std::fs::canonicalize(&cand) else {
            return false;
        };
        if !cand_canon.starts_with(&root_canon) || !cand_canon.is_file() {
            return false;
        }
        let Ok(mut f) = std::fs::File::open(&cand_canon) else {
            return false;
        };
        let mut buf = [0u8; 8];
        let Ok(n) = f.read(&mut buf) else {
            return false;
        };
        if n < 2 || ARCHIVE_OR_PE_MAGICS.iter().any(|m| buf[..n].starts_with(m)) {
            return false;
        }
        has_asset = true;
    }
    has_asset
}

fn split_top_level_args(text: &str) -> Vec<String> {
    let mut args = Vec::new();
    let mut cur = String::new();
    let (mut depth_p, mut depth_b, mut depth_c) = (0usize, 0usize, 0usize);
    let mut quote: Option<char> = None;
    let mut esc = false;
    for ch in text.chars() {
        if let Some(q) = quote {
            cur.push(ch);
            if esc {
                esc = false;
            } else if ch == '\\' {
                esc = true;
            } else if ch == q {
                quote = None;
            }
            continue;
        }
        match ch {
            '"' | '\'' => {
                quote = Some(ch);
                cur.push(ch);
            }
            '(' => {
                depth_p += 1;
                cur.push(ch);
            }
            ')' => {
                depth_p = depth_p.saturating_sub(1);
                cur.push(ch);
            }
            '[' => {
                depth_b += 1;
                cur.push(ch);
            }
            ']' => {
                depth_b = depth_b.saturating_sub(1);
                cur.push(ch);
            }
            '{' => {
                depth_c += 1;
                cur.push(ch);
            }
            '}' => {
                depth_c = depth_c.saturating_sub(1);
                cur.push(ch);
            }
            ',' if depth_p == 0 && depth_b == 0 && depth_c == 0 => {
                args.push(cur.trim().to_string());
                cur.clear();
            }
            _ => cur.push(ch),
        }
    }
    let tail = cur.trim();
    if !tail.is_empty() || !args.is_empty() {
        args.push(tail.to_string());
    }
    args
}

fn extract_paren_args(line: &str, open_idx: usize) -> Option<Vec<String>> {
    let mut depth = 0usize;
    let mut quote: Option<char> = None;
    let mut esc = false;
    for (rel_i, ch) in line[open_idx..].char_indices() {
        let i = open_idx + rel_i;
        if let Some(q) = quote {
            if esc {
                esc = false;
            } else if ch == '\\' {
                esc = true;
            } else if ch == q {
                quote = None;
            }
            continue;
        }
        match ch {
            '"' | '\'' => quote = Some(ch),
            '(' => depth += 1,
            ')' => {
                depth = depth.saturating_sub(1);
                if depth == 0 {
                    return Some(split_top_level_args(&line[open_idx + 1..i]));
                }
            }
            _ => {}
        }
    }
    None
}

fn load_sysdir_buf_is_system_dll(r: &Res, ident: &str, code: &[(usize, &str)], code_idx: usize, load_col: usize) -> bool {
    let esc = regex::escape(ident);
    let sysdir_re = Regex::new(&format!(r"\bGetSystem(?:Wow64)?Directory[AW]?\s*\(\s*{esc}\b")).unwrap();
    let overwrite_re = Regex::new(&format!(
        r"\b(?:wcscpy_s|wcscpy|strcpy_s|strcpy|lstrcpy[AW]?|memcpy|memmove|swprintf_s|swprintf|_snwprintf|snprintf|sprintf_s|sprintf|StringCchCopy[AW]?|StringCbCopy[AW]?|StringCchPrintf[AW]?)\s*\(\s*{esc}\b"
    ))
    .unwrap();
    let append_re = Regex::new(&format!(
        r"\b(?:wcscat_s|wcscat|strcat_s|strcat|lstrcat[AW]?|PathAppend[AW]?|PathCchAppend(?:Ex)?|StringCchCat[AW]?|StringCbCat[AW]?)\s*\(\s*{esc}\s*,"
    ))
    .unwrap();
    let mut window = vec![&code[code_idx].1[..load_col]];
    let lo = code_idx.saturating_sub(12);
    for j in (lo..code_idx).rev() {
        let line = code[j].1;
        if line.starts_with('}') {
            break;
        }
        window.push(line);
    }
    window.reverse();
    if !window.iter().any(|l| sysdir_re.is_match(l)) {
        return false;
    }
    if window.iter().any(|l| overwrite_re.is_match(l)) {
        return false;
    }
    let mut appends = 0usize;
    for l in &window {
        for am in append_re.find_iter(l) {
            let Some(rel_open) = l[am.start()..].find('(') else {
                return false;
            };
            let open_idx = am.start() + rel_open;
            let Some(args) = extract_paren_args(l, open_idx) else {
                return false;
            };
            if args.len() < 2 {
                return false;
            }
            let Some(sm) = r.append_str_tail.captures(args.last().unwrap().trim()) else {
                return false;
            };
            if !system_dll(&sm[1]) {
                return false;
            }
            appends += 1;
        }
    }
    appends >= 1
}

#[derive(Debug, Clone)]
struct FuncInfo {
    file_idx: usize,
    name: String,
    qualified: String,
    owner_func: Option<usize>,
    params: Vec<(String, String)>,
    start_line: usize,
    end_line: usize,
}

fn blank_comments_and_strings(lines: &[&str]) -> Vec<String> {
    let mut out = Vec::with_capacity(lines.len());
    let mut in_block = false;
    for line in lines {
        let mut bytes = line.as_bytes().to_vec();
        let n = bytes.len();
        let mut i = 0usize;
        let mut quote: Option<u8> = None;
        let mut esc = false;
        while i < n {
            if in_block {
                if bytes[i] == b'*' && i + 1 < n && bytes[i + 1] == b'/' {
                    bytes[i] = b' ';
                    bytes[i + 1] = b' ';
                    in_block = false;
                    i += 2;
                } else {
                    bytes[i] = b' ';
                    i += 1;
                }
                continue;
            }
            if let Some(q) = quote {
                let b = bytes[i];
                bytes[i] = b' ';
                if esc {
                    esc = false;
                } else if b == b'\\' {
                    esc = true;
                } else if b == q {
                    quote = None;
                }
                i += 1;
                continue;
            }
            if bytes[i] == b'/' && i + 1 < n && bytes[i + 1] == b'/' {
                for b in &mut bytes[i..n] {
                    *b = b' ';
                }
                break;
            }
            if bytes[i] == b'/' && i + 1 < n && bytes[i + 1] == b'*' {
                bytes[i] = b' ';
                bytes[i + 1] = b' ';
                in_block = true;
                i += 2;
                continue;
            }
            if bytes[i] == b'"' || bytes[i] == b'\'' {
                quote = Some(bytes[i]);
                bytes[i] = b' ';
                i += 1;
                continue;
            }
            i += 1;
        }
        out.push(String::from_utf8(bytes).unwrap());
    }
    out
}

fn parse_params(r: &Res, param_str: &str) -> Vec<(String, String)> {
    let s = param_str.trim();
    if s.is_empty() || s == "void" {
        return vec![];
    }
    let mut out = Vec::new();
    for part in split_top_level_args(s) {
        let p = part.split('=').next().unwrap_or("").trim();
        if p.is_empty() || p == "..." {
            continue;
        }
        let p_no_arr = r.param_arr_tail.replace(p, "");
        let p_no_arr = p_no_arr.trim();
        if let Some(m) = r.param_ident_tail.captures(p_no_arr) {
            let whole = m.get(0).unwrap();
            out.push((p_no_arr[..whole.start()].trim().to_string(), m[1].to_string()));
        } else {
            out.push((p.to_string(), String::new()));
        }
    }
    out
}

fn header_before_brace(masked: &[String], line_idx: usize, col: usize) -> String {
    let mut parts: Vec<&str> = Vec::new();
    let lo = line_idx.saturating_sub(4);
    for j in (lo..=line_idx).rev() {
        let seg = if j == line_idx { &masked[j][..col] } else { masked[j].as_str() };
        if seg.trim_start().starts_with('#') {
            break;
        }
        let cut = [seg.rfind(';'), seg.rfind('{'), seg.rfind('}')].into_iter().flatten().max();
        if let Some(c) = cut {
            parts.push(&seg[c + 1..]);
            break;
        }
        parts.push(seg);
    }
    parts.reverse();
    parts.into_iter().map(str::trim).filter(|p| !p.is_empty()).collect::<Vec<_>>().join(" ")
}

fn parse_func_header(r: &Res, header: &str) -> Option<(String, Vec<(String, String)>)> {
    let h = r.ret_arrow_tail.replace(header, "");
    let h = r.func_qual_tail.replace(h.trim(), "");
    let h = h.trim();
    if !h.ends_with(')') {
        return None;
    }
    let mut depth = 0usize;
    let mut open_idx = None;
    for (i, ch) in h.char_indices().rev() {
        if ch == ')' {
            depth += 1;
        } else if ch == '(' {
            depth = depth.saturating_sub(1);
            if depth == 0 {
                open_idx = Some(i);
                break;
            }
        }
    }
    let open_idx = open_idx.filter(|&i| i > 0)?;
    let before = h[..open_idx].trim();
    if before.contains('=') {
        return None;
    }
    let nm = r.func_name.captures(before)?;
    let whole = nm.get(0).unwrap();
    let raw_name = nm[1].to_string();
    let short = raw_name.rsplit("::").next().unwrap_or(&raw_name);
    if FUNC_KEYWORDS.contains(&short) {
        return None;
    }
    let prefix = before[..whole.start()].trim();
    if prefix.is_empty() || prefix.ends_with(':') || prefix.ends_with('(') || prefix.ends_with(',') {
        return None;
    }
    Some((raw_name, parse_params(r, &h[open_idx + 1..h.len() - 1])))
}

fn extract_functions(r: &Res, file_idx: usize, masked: &[String]) -> Vec<FuncInfo> {
    let mut funcs: Vec<FuncInfo> = Vec::new();
    let mut depth = 0usize;
    let mut ns_stack: Vec<(usize, String)> = Vec::new();
    let mut func_stack: Vec<(usize, usize)> = Vec::new();
    for (li, line) in masked.iter().enumerate() {
        for (col, b) in line.bytes().enumerate() {
            if b == b'{' {
                let header = header_before_brace(masked, li, col);
                if let Some(ns_m) = r.ns_header.captures(&header) {
                    ns_stack.push((depth, ns_m[1].to_string()));
                } else if let Some(&(_, owner)) = func_stack.last() {
                    if let Some(lm) = r.lambda_header.captures(&header) {
                        let idx = funcs.len();
                        funcs.push(FuncInfo {
                            file_idx,
                            name: lm[1].to_string(),
                            qualified: String::new(),
                            owner_func: Some(owner),
                            params: parse_params(r, &lm[2]),
                            start_line: li,
                            end_line: li,
                        });
                        func_stack.push((depth, idx));
                    }
                } else if let Some((raw_name, params)) = parse_func_header(r, &header) {
                    let short = raw_name.rsplit("::").next().unwrap_or(&raw_name).to_string();
                    let qualified = if raw_name.contains("::") || ns_stack.is_empty() {
                        raw_name
                    } else {
                        let ns = ns_stack.iter().map(|(_, s)| s.as_str()).collect::<Vec<_>>().join("::");
                        format!("{ns}::{raw_name}")
                    };
                    let idx = funcs.len();
                    funcs.push(FuncInfo {
                        file_idx,
                        name: short,
                        qualified,
                        owner_func: None,
                        params,
                        start_line: li,
                        end_line: li,
                    });
                    func_stack.push((depth, idx));
                }
                depth += 1;
            } else if b == b'}' {
                depth = depth.saturating_sub(1);
                if ns_stack.last().is_some_and(|(d, _)| *d == depth) {
                    ns_stack.pop();
                }
                if func_stack.last().is_some_and(|(d, _)| *d == depth) {
                    let (_, f_idx) = func_stack.pop().unwrap();
                    funcs[f_idx].end_line = li;
                }
            }
        }
    }
    funcs
}

fn extract_multiline_call_args(lines: &[&str], masked: &[String], line_idx: usize, open_col: usize) -> Option<Vec<String>> {
    let mut depth = 0usize;
    let mut raw = String::new();
    let end_j = (line_idx + 7).min(lines.len());
    for j in line_idx..end_j {
        let mbytes = masked[j].as_bytes();
        let rline = lines[j];
        let start = if j == line_idx { open_col } else { 0 };
        let mut chunk_start: Option<usize> = if depth >= 1 { Some(0) } else { None };
        for (col, &b) in mbytes.iter().enumerate().skip(start) {
            if b == b'(' {
                depth += 1;
                if depth == 1 {
                    chunk_start = Some(col + 1);
                }
            } else if b == b')' {
                depth = depth.saturating_sub(1);
                if depth == 0 {
                    if let Some(cs) = chunk_start {
                        raw.push_str(&rline[cs..col]);
                    }
                    return Some(split_top_level_args(&raw));
                }
            }
        }
        if depth >= 1 {
            if let Some(cs) = chunk_start {
                raw.push_str(&rline[cs..]);
            }
            raw.push(' ');
        }
    }
    None
}

fn unwrap_expr(r: &Res, expr: &str) -> String {
    let mut s = expr.trim().to_string();
    for _ in 0..8 {
        let prev = s.clone();
        if s.starts_with('(') && s.ends_with(')') {
            let mut depth = 0usize;
            let mut balanced = true;
            for (i, ch) in s.char_indices() {
                if ch == '(' {
                    depth += 1;
                } else if ch == ')' {
                    depth = depth.saturating_sub(1);
                    if depth == 0 && i + ch.len_utf8() < s.len() {
                        balanced = false;
                        break;
                    }
                }
            }
            if balanced {
                s = s[1..s.len() - 1].trim().to_string();
            }
        }
        if let Some(cm) = r.cpp_cast_prefix.find(&s) {
            if s.ends_with(')') {
                let mut depth = 0usize;
                let mut close_pos = None;
                let open_at = cm.end() - 1;
                for (rel_i, ch) in s[open_at..].char_indices() {
                    if ch == '(' {
                        depth += 1;
                    } else if ch == ')' {
                        depth = depth.saturating_sub(1);
                        if depth == 0 {
                            close_pos = Some(open_at + rel_i);
                            break;
                        }
                    }
                }
                if close_pos == Some(s.len() - 1) {
                    s = s[cm.end()..s.len() - 1].trim().to_string();
                }
            }
        }
        if let Some(c_m) = r.c_cast_prefix.find(&s) {
            s = s[c_m.end()..].trim().to_string();
        }
        let mut q_pos: Option<usize> = None;
        let mut c_pos: Option<usize> = None;
        let (mut dp, mut db) = (0usize, 0usize);
        let bytes = s.as_bytes();
        for (i, &b) in bytes.iter().enumerate() {
            match b {
                b'(' => dp += 1,
                b')' => dp = dp.saturating_sub(1),
                b'[' => db += 1,
                b']' => db = db.saturating_sub(1),
                b'?' if dp == 0 && db == 0 && q_pos.is_none() => q_pos = Some(i),
                b':' if dp == 0
                    && db == 0
                    && q_pos.is_some()
                    && bytes.get(i + 1) != Some(&b':')
                    && i.checked_sub(1).and_then(|p| bytes.get(p)) != Some(&b':') =>
                {
                    c_pos = Some(i);
                    break;
                }
                _ => {}
            }
        }
        if let (Some(qp), Some(cp)) = (q_pos, c_pos) {
            let lhs = s[qp + 1..cp].trim();
            let rhs = s[cp + 1..].trim();
            if matches!(rhs, "nullptr" | "NULL" | "0") {
                s = lhs.to_string();
            } else if matches!(lhs, "nullptr" | "NULL" | "0") {
                s = rhs.to_string();
            }
        }
        if s == prev {
            break;
        }
    }
    s
}

fn dx_vtable_info(r: &Res, func: &FuncInfo, lines: &[&str]) -> (BTreeSet<String>, HashSet<String>, HashSet<String>) {
    let mut dx_ifaces: BTreeSet<String> = BTreeSet::new();
    for (ptype, pname) in &func.params {
        if !pname.is_empty() && r.dx_iface_type.is_match(ptype) && ptype.contains('*') {
            dx_ifaces.insert(pname.clone());
        }
    }
    let body = &lines[func.start_line..=func.end_line.min(lines.len().saturating_sub(1))];
    for l in body {
        if comment_line(r, l) {
            continue;
        }
        for dm in r.dx_iface_decl.captures_iter(l) {
            dx_ifaces.insert(dm[1].to_string());
        }
    }
    let mut dx_vtables: HashSet<String> = HashSet::new();
    let mut dx_slots: HashSet<String> = HashSet::new();
    if dx_ifaces.is_empty() {
        return (dx_ifaces, dx_vtables, dx_slots);
    }
    let iface_pat = dx_ifaces.iter().map(|x| regex::escape(x)).collect::<Vec<_>>().join("|");
    let deref_iface_re = Regex::new(&format!(
        r"^\*\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*\(?({iface_pat})\)?\)*$"
    ))
    .unwrap();
    let direct_slot_re = Regex::new(&format!(
        r"^\(\s*\*\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*\(?({iface_pat})\)?\)*\s*\)\s*\[[^\]]+\]$"
    ))
    .unwrap();
    for l in body {
        if comment_line(r, l) {
            continue;
        }
        for am in r.assign_simple.captures_iter(l) {
            let rhs_raw = &am[2];
            if rhs_raw.starts_with('=') {
                continue;
            }
            let var = am[1].to_string();
            let rhs = unwrap_expr(r, rhs_raw);
            if deref_iface_re.is_match(&rhs) {
                dx_vtables.insert(var.clone());
                dx_slots.remove(&var);
            } else if direct_slot_re.is_match(&rhs) {
                dx_slots.insert(var.clone());
                dx_vtables.remove(&var);
            } else if let Some(vt_m) = r.vt_index_exact.captures(&rhs) {
                if dx_vtables.contains(&vt_m[1]) {
                    dx_slots.insert(var);
                } else {
                    dx_vtables.remove(&var);
                    dx_slots.remove(&var);
                }
            } else {
                dx_vtables.remove(&var);
                dx_slots.remove(&var);
            }
        }
    }
    (dx_ifaces, dx_vtables, dx_slots)
}

fn expr_is_dx_vtable_slot(
    r: &Res,
    expr: &str,
    dx_ifaces: &BTreeSet<String>,
    dx_vtables: &HashSet<String>,
    dx_slots: &HashSet<String>,
) -> bool {
    let u = unwrap_expr(r, expr);
    if dx_slots.contains(&u) {
        return true;
    }
    if let Some(vt_m) = r.vt_index_exact.captures(&u) {
        if dx_vtables.contains(&vt_m[1]) {
            return true;
        }
    }
    if !dx_ifaces.is_empty() {
        let iface_pat = dx_ifaces.iter().map(|x| regex::escape(x)).collect::<Vec<_>>().join("|");
        let direct_slot_re = Regex::new(&format!(
            r"^\(\s*\*\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*\(?({iface_pat})\)?\)*\s*\)\s*\[[^\]]+\]$"
        ))
        .unwrap();
        if direct_slot_re.is_match(&u) {
            return true;
        }
    }
    false
}

fn is_call_preceding_ok(r: &Res, masked_line: &str, match_start: usize) -> bool {
    let before = masked_line[..match_start].trim_end();
    if before.is_empty() {
        return true;
    }
    if before.ends_with('.') || before.ends_with("->") || before.ends_with('*') {
        return false;
    }
    if before.ends_with('&') && !before.ends_with("&&") {
        return false;
    }
    if let Some(m) = r.prev_ident_tail.captures(before) {
        if !CALL_PREV_KEYWORDS.contains(&&m[1]) {
            return false;
        }
    }
    true
}

struct WrapperCtx<'a> {
    r: &'a Res,
    files: Vec<Vec<&'a str>>,
    masked: Vec<Vec<String>>,
    code_texts: Vec<String>,
    all_funcs: Vec<FuncInfo>,
    funcs_by_file: Vec<Vec<usize>>,
    dx_cache: HashMap<usize, (BTreeSet<String>, HashSet<String>, HashSet<String>)>,
}

impl<'a> WrapperCtx<'a> {
    fn get_dx(&mut self, f_idx: usize) -> &(BTreeSet<String>, HashSet<String>, HashSet<String>) {
        if !self.dx_cache.contains_key(&f_idx) {
            let fi = self.all_funcs[f_idx].file_idx;
            let info = dx_vtable_info(self.r, &self.all_funcs[f_idx], &self.files[fi]);
            self.dx_cache.insert(f_idx, info);
        }
        self.dx_cache.get(&f_idx).unwrap()
    }

    fn enclosing_func(&self, fi: usize, line_idx: usize) -> Option<usize> {
        let mut best: Option<usize> = None;
        let mut best_span = usize::MAX;
        for &f_idx in &self.funcs_by_file[fi] {
            let fn_info = &self.all_funcs[f_idx];
            if fn_info.start_line <= line_idx && line_idx <= fn_info.end_line {
                let span = fn_info.end_line - fn_info.start_line;
                if span <= best_span {
                    best = Some(f_idx);
                    best_span = span;
                }
            }
        }
        best
    }

    fn find_call_sites(&self, target_f_idx: usize) -> Vec<(usize, usize, usize, Vec<String>)> {
        let fn_info = &self.all_funcs[target_f_idx];
        let esc_name = regex::escape(&fn_info.name);
        let call_re = Regex::new(&format!(r"(?:([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)::)?\b{esc_name}\s*\(")).unwrap();
        let mut sites = Vec::new();
        let ranges: Vec<(usize, usize, usize)> = if let Some(owner_idx) = fn_info.owner_func {
            let owner = &self.all_funcs[owner_idx];
            vec![(fn_info.file_idx, owner.start_line, owner.end_line)]
        } else {
            self.masked
                .iter()
                .enumerate()
                .filter(|(_, m)| !m.is_empty())
                .map(|(fi, m)| (fi, 0, m.len() - 1))
                .collect()
        };
        for (fi, lo, hi) in ranges {
            let mlines = &self.masked[fi];
            let rlines = &self.files[fi];
            let hi = hi.min(mlines.len().saturating_sub(1));
            for li in lo..=hi {
                if fi == fn_info.file_idx
                    && fn_info.owner_func.is_some()
                    && fn_info.start_line <= li
                    && li <= fn_info.end_line
                {
                    continue;
                }
                let mline = &mlines[li];
                if !mline.contains(&fn_info.name) || self.r.using_typedef.is_match(mline) {
                    continue;
                }
                for cm in call_re.captures_iter(mline) {
                    let whole = cm.get(0).unwrap();
                    if fi == fn_info.file_idx && li == fn_info.start_line {
                        continue;
                    }
                    if let Some(qp) = cm.get(1) {
                        if fn_info.owner_func.is_some() {
                            continue;
                        }
                        let want = format!("{}::{}", qp.as_str(), fn_info.name);
                        if !(fn_info.qualified == want || fn_info.qualified.ends_with(&format!("::{want}"))) {
                            continue;
                        }
                    }
                    if !is_call_preceding_ok(self.r, mline, whole.start()) {
                        continue;
                    }
                    let Some(rel_open) = mline[whole.start()..].find('(') else {
                        continue;
                    };
                    let Some(args) = extract_multiline_call_args(rlines, mlines, li, whole.start() + rel_open) else {
                        continue;
                    };
                    let Some(caller) = self.enclosing_func(fi, li) else {
                        return vec![];
                    };
                    sites.push((fi, li, caller, args));
                }
            }
        }
        sites
    }

    fn param_index(&self, f_idx: usize, ident: &str) -> Option<usize> {
        self.all_funcs[f_idx].params.iter().position(|(_, pname)| pname == ident)
    }

    fn is_sys_module(&mut self, expr: &str, f_idx: usize, line_idx: usize, depth: usize) -> bool {
        let fi = self.all_funcs[f_idx].file_idx;
        let start_line = self.all_funcs[f_idx].start_line;
        let u = unwrap_expr(self.r, expr);
        if let Some(m) = self.r.direct_mod_lit.captures(&u) {
            return system_dll(&m[1]);
        }
        if let Some(m) = self.r.direct_mod_var.captures(&u) {
            return load_var_is_system_dlls(self.r, &m[1], &self.code_texts[fi]);
        }
        if !self.r.ident_exact.is_match(&u) {
            return false;
        }
        let esc = regex::escape(&u);
        let assign_any = Regex::new(&format!(r"\b{esc}\s*=")).unwrap();
        let mod_lit = Regex::new(&format!(
            r#"\b{esc}\s*=\s*[^=;]*\b(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']"#
        ))
        .unwrap();
        let mod_var = Regex::new(&format!(
            r"\b{esc}\s*=\s*[^=;]*\b(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:,|\))"
        ))
        .unwrap();
        let lo = start_line.max(line_idx.saturating_sub(24));
        for k in (lo..=line_idx).rev() {
            let l = self.files[fi][k];
            if comment_line(self.r, l) {
                continue;
            }
            if let Some(mm) = mod_lit.captures(l) {
                return system_dll(&mm[1]);
            }
            if let Some(mv) = mod_var.captures(l) {
                return load_var_is_system_dlls(self.r, &mv[1], &self.code_texts[fi]);
            }
            if assign_any.find_iter(l).any(|m| l.as_bytes().get(m.end()) != Some(&b'=')) {
                return false;
            }
        }
        if let Some(p_idx) = self.param_index(f_idx, &u) {
            if depth < 4 {
                let sites = self.find_call_sites(f_idx);
                if sites.is_empty() {
                    return false;
                }
                for (_, c_li, c_func, c_args) in sites {
                    if p_idx >= c_args.len() {
                        return false;
                    }
                    if c_func == f_idx && unwrap_expr(self.r, &c_args[p_idx]) == u {
                        continue;
                    }
                    if !self.is_sys_module(&c_args[p_idx], c_func, c_li, depth + 1) {
                        return false;
                    }
                }
                return true;
            }
        }
        false
    }

    fn classify_target(&mut self, expr: &str, f_idx: usize, line_idx: usize, depth: usize) -> Option<&'static str> {
        let fi = self.all_funcs[f_idx].file_idx;
        let start_line = self.all_funcs[f_idx].start_line;
        let u = unwrap_expr(self.r, expr);
        if let Some(dm) = self.r.direct_gpa_literal.captures(&u) {
            return system_dll(&dm[1]).then_some("dll");
        }
        if let Some(vm) = self.r.direct_gpa_var.captures(&u) {
            let mv = vm[1].to_string();
            return self.is_sys_module(&mv, f_idx, line_idx, depth).then_some("dll");
        }
        {
            let r = self.r;
            let (dx_ifaces, dx_vtables, dx_slots) = self.get_dx(f_idx);
            if expr_is_dx_vtable_slot(r, &u, dx_ifaces, dx_vtables, dx_slots) {
                return Some("dx");
            }
        }
        if !self.r.ident_exact.is_match(&u) {
            return None;
        }
        let esc = regex::escape(&u);
        let assign_any = Regex::new(&format!(r"\b{esc}\s*=")).unwrap();
        let gpa_assign = Regex::new(&format!(
            r#"\b{esc}\s*=\s*[^=;]*\bGetProcAddress\s*\(\s*(?:(?:GetModuleHandle(?:Ex)?[AW]?|LoadLibrary(?:Ex)?[AW]?)\s*\(\s*(?:(?:TEXT|_T)\s*\(\s*)?(?:L|u8|u)?["']([^"']+)["']|([A-Za-z_]\w*)\s*,)"#
        ))
        .unwrap();
        let lo = start_line.max(line_idx.saturating_sub(12));
        for j in (lo..=line_idx).rev() {
            let l = self.files[fi][j];
            if comment_line(self.r, l) {
                continue;
            }
            if let Some(am) = gpa_assign.captures(l) {
                if let Some(dll) = am.get(1) {
                    return system_dll(dll.as_str()).then_some("dll");
                }
                if let Some(mv) = am.get(2) {
                    let mv = mv.as_str().to_string();
                    return self.is_sys_module(&mv, f_idx, j, depth).then_some("dll");
                }
            }
            if assign_any.find_iter(l).any(|m| l.as_bytes().get(m.end()) != Some(&b'=')) {
                return None;
            }
        }
        if let Some(p_idx) = self.param_index(f_idx, &u) {
            if depth < 4 {
                let sites = self.find_call_sites(f_idx);
                if sites.is_empty() {
                    return None;
                }
                let mut saw_dx = false;
                let mut saw_any = false;
                for (_, c_li, c_func, c_args) in sites {
                    if p_idx >= c_args.len() {
                        return None;
                    }
                    if c_func == f_idx && unwrap_expr(self.r, &c_args[p_idx]) == u {
                        continue;
                    }
                    let kind = self.classify_target(&c_args[p_idx], c_func, c_li, depth + 1)?;
                    saw_any = true;
                    if kind == "dx" {
                        saw_dx = true;
                    }
                }
                if saw_any {
                    return Some(if saw_dx { "dx" } else { "dll" });
                }
            }
        }
        None
    }

    fn is_dx_vtable_protect(&mut self, expr: &str, f_idx: usize, _line_idx: usize, depth: usize) -> bool {
        let mut u = unwrap_expr(self.r, expr);
        if let Some(rest) = u.strip_prefix('&') {
            u = rest.trim().to_string();
        }
        let base_match = {
            let r = self.r;
            let (dx_ifaces, dx_vtables, _) = self.get_dx(f_idx);
            if !dx_ifaces.is_empty() {
                let iface_pat = dx_ifaces.iter().map(|x| regex::escape(x)).collect::<Vec<_>>().join("|");
                let direct_vp_re = Regex::new(&format!(
                    r"^\(\s*\*\s*(?:(?:reinterpret_cast|static_cast|const_cast)\s*<[^>]*>\s*\(\s*|\([^()]*\)\s*)*\(?({iface_pat})\)?\)*\s*\)\s*(?:\[[^\]]+\]|\+.*)?$"
                ))
                .unwrap();
                if direct_vp_re.is_match(&u) {
                    return true;
                }
            }
            let Some(bm) = r.vp_base_var.captures(&u) else {
                return false;
            };
            let base_var = bm[1].to_string();
            if dx_vtables.contains(&base_var) {
                return true;
            }
            base_var
        };
        if let Some(p_idx) = self.param_index(f_idx, &base_match) {
            if depth < 4 {
                let sites = self.find_call_sites(f_idx);
                if sites.is_empty() {
                    return false;
                }
                let mut saw_any = false;
                for (_, c_li, c_func, c_args) in sites {
                    if p_idx >= c_args.len() {
                        return false;
                    }
                    if c_func == f_idx && unwrap_expr(self.r, &c_args[p_idx]) == base_match {
                        continue;
                    }
                    if !self.is_dx_vtable_protect(&c_args[p_idx], c_func, c_li, depth + 1) {
                        return false;
                    }
                    saw_any = true;
                }
                return saw_any;
            }
        }
        false
    }
}

fn reclassify_wrapper_hooks(cpp_files: &[(String, String)], hooks: &mut [HookHit]) {
    if !hooks
        .iter()
        .any(|h| h.what == "MinHook function hook" || h.what == "VirtualProtect (usually a byte patch)")
    {
        return;
    }
    let r = res();
    let file_index: HashMap<&str, usize> = cpp_files.iter().enumerate().map(|(i, (rel, _))| (rel.as_str(), i)).collect();
    let files: Vec<Vec<&str>> = cpp_files.iter().map(|(_, s)| text::splitlines(s)).collect();
    let masked: Vec<Vec<String>> = files.iter().map(|lines| blank_comments_and_strings(lines)).collect();
    let code_texts: Vec<String> = files
        .iter()
        .map(|lines| lines.iter().copied().filter(|l| !comment_line(r, l)).collect::<Vec<_>>().join("\n"))
        .collect();
    let mut all_funcs: Vec<FuncInfo> = Vec::new();
    let mut funcs_by_file: Vec<Vec<usize>> = Vec::with_capacity(files.len());
    for (fi, mlines) in masked.iter().enumerate() {
        let mut f_list = extract_functions(r, fi, mlines);
        let base_idx = all_funcs.len();
        let mut idxs = Vec::with_capacity(f_list.len());
        for fn_info in &mut f_list {
            if let Some(o) = fn_info.owner_func.as_mut() {
                *o += base_idx;
            }
            idxs.push(all_funcs.len());
            all_funcs.push(fn_info.clone());
        }
        funcs_by_file.push(idxs);
    }
    let mut ctx = WrapperCtx {
        r,
        files,
        masked,
        code_texts,
        all_funcs,
        funcs_by_file,
        dx_cache: HashMap::new(),
    };
    for h in hooks.iter_mut() {
        let Some(&fi) = file_index.get(h.file.as_str()) else {
            continue;
        };
        let li = h.line.saturating_sub(1);
        if li >= ctx.masked[fi].len() {
            continue;
        }
        let Some(f_idx) = ctx.enclosing_func(fi, li) else {
            continue;
        };
        if h.what == "MinHook function hook" {
            let Some(m) = r.mh_create.find(&ctx.masked[fi][li]) else {
                continue;
            };
            let Some(rel_open) = ctx.masked[fi][li][m.start()..].find('(') else {
                continue;
            };
            let Some(args) = extract_multiline_call_args(&ctx.files[fi], &ctx.masked[fi], li, m.start() + rel_open) else {
                continue;
            };
            if let Some(first) = args.first() {
                match ctx.classify_target(first, f_idx, li, 0) {
                    Some("dx") => {
                        h.what = HOOK_CALLS[7].1.to_string();
                        h.action = HOOK_CALLS[7].2.to_string();
                    }
                    Some("dll") => {
                        h.what = HOOK_CALLS[0].1.to_string();
                        h.action = HOOK_CALLS[0].2.to_string();
                    }
                    _ => {}
                }
            }
        } else if h.what == "VirtualProtect (usually a byte patch)" {
            let Some(m) = r.vp_call.find(&ctx.masked[fi][li]) else {
                continue;
            };
            let Some(rel_open) = ctx.masked[fi][li][m.start()..].find('(') else {
                continue;
            };
            let Some(args) = extract_multiline_call_args(&ctx.files[fi], &ctx.masked[fi], li, m.start() + rel_open) else {
                continue;
            };
            if let Some(first) = args.first() {
                if ctx.is_dx_vtable_protect(first, f_idx, li, 0) {
                    h.what = HOOK_CALLS[7].1.to_string();
                    h.action = HOOK_CALLS[7].2.to_string();
                }
            }
        }
    }
}

fn load_var_is_system_dlls(r: &Res, ident: &str, code_text: &str) -> bool {
    let pat = format!(r"\b{}\s*(?:\[[^\]]*\])?\s*=", regex::escape(ident));
    let assign_re = Regex::new(&pat).unwrap();
    let matches: Vec<_> = assign_re
        .find_iter(code_text)
        .filter(|m| code_text.as_bytes().get(m.end()) != Some(&b'='))
        .collect();
    if matches.is_empty() {
        return false;
    }
    for m in matches {
        let rest = code_text[m.end()..].trim_start();
        if let Some(after_brace) = rest.strip_prefix('{') {
            let Some(end) = after_brace.find('}') else {
                return false;
            };
            let inner = &after_brace[..end];
            let strs: Vec<&str> = r.quoted_str.captures_iter(inner).filter_map(|c| c.get(1).map(|g| g.as_str())).collect();
            if strs.is_empty() || !strs.iter().all(|s| system_dll(s)) {
                return false;
            }
            let stripped = r.quoted_str.replace_all(inner, "");
            if !r.init_token.replace_all(&stripped, "").is_empty() {
                return false;
            }
        } else {
            let Some(sm) = r.single_str_init.captures(rest) else {
                return false;
            };
            if !system_dll(&sm[1]) {
                return false;
            }
        }
    }
    true
}

fn scan_text(
    cat: &Catalog,
    prep: &Prepared,
    rel: &str,
    content: &str,
    preprocess: bool,
    code_file: bool,
    cpp_file: bool,
) -> FileResult {
    let r = res();
    let mut fr = FileResult::default();
    let mut lines = text::splitlines(content);
    if preprocess {
        let (dropped, parts) = left_out(&lines);
        fr.left_out = parts
            .into_iter()
            .map(|(line, end, why)| LeftOut { file: rel.to_string(), line, end, why })
            .collect();
        for (l, d) in lines.iter_mut().zip(dropped) {
            if d {
                *l = "";
            }
        }
    }
    let kept = lines.join("\n");
    // Lines whose first literal was joined onto the pattern of a line above.
    let mut joined = vec![false; lines.len()];
    for (i, line) in lines.iter().enumerate() {
        let n = i + 1;
        if comment_line(r, line) {
            continue;
        }
        for c in r.pattern.captures_iter(line) {
            let whole = c.get(0).unwrap();
            if joined[i] && line[..whole.start()].trim().is_empty() {
                continue;
            }
            let (mut pat, mut together) = spaced(&c[1]);
            // A pattern written as several adjacent string literals, one per line, is one pattern.
            if line[whole.end()..].trim().is_empty() {
                let mut j = i + 1;
                while let Some(p) = lines.get(j).and_then(|l| r.piece.captures(l)) {
                    let (piece, t) = spaced(&p[1]);
                    pat.push(' ');
                    pat.push_str(&piece);
                    together |= t;
                    joined[j] = true;
                    if !lines[j][p.get(0).unwrap().end()..].trim().is_empty() {
                        break;
                    }
                    j += 1;
                }
            }
            let pat = pat.trim().to_string();
            let parsed = parse_pattern(&pat);
            if parsed.len() < MIN_BYTES {
                continue;
            }
            let matches = match_pattern(cat, prep, &parsed);
            // A pattern of 4 or 5 bytes is too short to judge by overlap, and short hex strings are common in
            // other code: keep it only when it is exactly a CDAL signature (often a retired one).
            if parsed.len() < MIN_PATTERN && (parsed.contains(&None) || !matches.iter().any(|m| m.how == How::Same)) {
                continue;
            }
            // Hex written without spaces is also how hashes, GUIDs and keys look: without a ?? wildcard it is a
            // pattern only when CDAL has those bytes.
            if together && !parsed.contains(&None) && matches.is_empty() {
                continue;
            }
            fr.patterns.push(PatternHit {
                file: rel.to_string(),
                line: n,
                pattern: pat,
                matches,
            });
        }
        for c in r.hex.captures_iter(line) {
            if let Ok(v) = u64::from_str_radix(&c[1], 16) {
                if let Some(list) = prep.by_value.get(&v) {
                    for (s, build, status) in list {
                        fr.values.push(ValueHit {
                            file: rel.to_string(),
                            line: n,
                            text: text::take_chars(line.trim(), 160),
                            id: s.id,
                            name: s.name.clone(),
                            cpp: s.cpp.clone(),
                            build: build.to_string(),
                            status: status.to_string(),
                        });
                    }
                }
            }
        }
        for (rx, what, action) in &r.hooks {
            if rx.is_match(line) {
                let (w, a) = if *what == "MinHook function hook" && is_system_dll_proc_hook(r, &lines, i) {
                    (HOOK_CALLS[0].1, HOOK_CALLS[0].2)
                } else {
                    (*what, *action)
                };
                fr.hooks.push(HookHit {
                    file: rel.to_string(),
                    line: n,
                    what: w.to_string(),
                    action: a.to_string(),
                    text: text::take_chars(line.trim(), 160),
                });
                break;
            }
        }
        if r.dllmain.is_match(line) {
            fr.dllmain.push(format!("{rel}:{n}"));
        }
        if r.game_check.is_match(line) && !r.comment.is_match(line) {
            fr.game_check = true;
        }
    }
    fr.binaries = binary_hits_full(rel, &kept, false, code_file.then_some(&prep.pe_timestamps), None, None);
    if cpp_file {
        fr.cpp_kept = Some(kept);
    }
    fr
}

fn base_name(name: &str) -> String {
    name.rsplit(['/', '\\']).next().unwrap_or(name).to_string()
}

fn system_dll(name: &str) -> bool {
    let b = base_name(name).to_lowercase();
    SYSTEM_DLLS.contains(&b.strip_suffix(".dll").unwrap_or(&b))
}

fn check_asset_line(r: &Res, line: &str, has_asset: &mut bool) -> bool {
    for c in r.quoted_str.captures_iter(line) {
        let low = c[1].to_lowercase();
        if low.ends_with(".asi") || low.ends_with(".dll") || low.ends_with(".exe") {
            return false;
        }
        if ASSET_EXTS.iter().any(|ext| low.ends_with(ext)) {
            *has_asset = true;
        }
    }
    true
}

fn window_asset_only(r: &Res, code: &[(usize, &str)], lo: usize, hi: usize) -> bool {
    let mut has_asset = false;
    for (ln, l) in code {
        if *ln >= lo && *ln <= hi && !check_asset_line(r, l, &mut has_asset) {
            return false;
        }
    }
    for (ln, l) in code.iter().rev() {
        if *ln >= lo {
            continue;
        }
        if lo - *ln > 5 || l.contains('}') {
            break;
        }
        if !check_asset_line(r, l, &mut has_asset) {
            return false;
        }
    }
    has_asset
}

/// The other-program and version-pin lines of one file; `resource`: a .rc or assembly file. Same as port_scan.py.
pub fn binary_hits(rel: &str, content: &str, resource: bool) -> Vec<BinaryHit> {
    binary_hits_full(rel, content, resource, None, None, None)
}

pub fn binary_hits_with_builds(
    rel: &str,
    content: &str,
    resource: bool,
    pe_timestamps: Option<&HashMap<u32, String>>,
) -> Vec<BinaryHit> {
    binary_hits_full(rel, content, resource, pe_timestamps, None, None)
}

fn binary_hits_full(
    rel: &str,
    content: &str,
    resource: bool,
    pe_timestamps: Option<&HashMap<u32, String>>,
    rc_dir: Option<&Path>,
    scan_root: Option<&Path>,
) -> Vec<BinaryHit> {
    let r = res();
    let lines = text::splitlines(content);
    let code: Vec<(usize, &str)> =
        lines.iter().enumerate().filter(|(_, l)| !comment_line(r, l)).map(|(i, l)| (i + 1, *l)).collect();
    let hit = |n: usize, kind: &str, name: String, line: &str| BinaryHit {
        file: rel.to_string(),
        line: n,
        kind: kind.into(),
        name,
        text: text::take_chars(line.trim(), 160),
    };
    let mut out = Vec::new();
    if resource {
        for (n, line) in &code {
            let src_hit = r.embed_src.is_match(line);
            if r.embed_res.is_match(line) || src_hit {
                let name = r
                    .asi_name
                    .captures(line)
                    .map(|c| c[2].to_string())
                    .or_else(|| r.dll_name.captures(line).map(|c| base_name(&c[1])))
                    .unwrap_or_default();
                if !src_hit
                    && name.is_empty()
                    && (window_asset_only(r, &[(*n, *line)], *n, *n)
                        || rc_line_is_non_pe_asset(r, line, rc_dir, scan_root))
                {
                    continue;
                }
                out.push(hit(*n, "embed", name, line));
            }
        }
        return out;
    }
    let code_text: String = code.iter().map(|(_, l)| *l).collect::<Vec<_>>().join("\n");
    let writes: Vec<usize> = code.iter().filter(|(_, l)| r.memory_write.is_match(l)).map(|(n, _)| *n).collect();
    for (code_idx, (n, line)) in code.iter().enumerate() {
        let mut loaded = false;
        for c in r.load.captures_iter(line) {
            let whole = c.get(0).unwrap();
            let name = c.get(1).map(|m| m.as_str());
            if name.is_some_and(system_dll) {
                continue;
            }
            if name.is_none() {
                if let Some(im) = r.load_ident.captures(&line[whole.start()..]) {
                    if load_var_is_system_dlls(r, &im[1], &code_text)
                        || load_sysdir_buf_is_system_dll(r, &im[1], &code, code_idx, whole.start())
                    {
                        continue;
                    }
                }
            }
            out.push(hit(*n, "load", base_name(name.unwrap_or("")), line));
            loaded = true;
        }
        if r.embed_src.is_match(line) {
            out.push(hit(*n, "embed", String::new(), line));
        }
        if r.pin_line.is_match(line) {
            out.push(hit(*n, "pin", String::new(), line));
        } else if let Some(ts_map) = pe_timestamps {
            for c in r.pe_ts_hex.captures_iter(line) {
                if let Ok(ts) = u32::from_str_radix(&c[1], 16) {
                    if let Some(bname) = ts_map.get(&ts) {
                        out.push(hit(*n, "pin", bname.clone(), line));
                        break;
                    }
                }
            }
        }
        if !loaded && writes.iter().any(|w| w.abs_diff(*n) <= 3) {
            for c in r.asi_name.captures_iter(line) {
                out.push(hit(*n, "other_mod", c[2].to_string(), line));
            }
        }
    }
    let file_writes: Vec<usize> = code
        .iter()
        .filter(|(_, l)| r.write_file.is_match(l))
        .map(|(n, _)| *n)
        .collect();
    if let Some((n, line)) = code.iter().find(|(n, l)| {
        r.find_resource.is_match(l)
            && !r.non_bin_res.is_match(l)
            && file_writes
                .iter()
                .any(|w| w.abs_diff(*n) <= 40 && !window_asset_only(r, &code, (*n).min(*w), (*n).max(*w)))
    }) {
        out.push(hit(*n, "extract", String::new(), line));
    }
    if let Some((n, line)) = code.iter().find(|(_, l)| r.hash.is_match(l)) {
        if code.iter().any(|(_, l)| r.exe_name.is_match(l)) {
            out.push(hit(*n, "pin", String::new(), line));
        }
    }
    out
}

/// Every .asi and DLL under `root` that isn't build output, CDAL or a known runtime or loader.
fn carried(root: &Path) -> Vec<BinaryHit> {
    if root.is_file() {
        return vec![];
    }
    let skip = |d: &str| {
        let l = d.to_lowercase();
        BUILD_DIRS.contains(&l.as_str()) || d.starts_with('.') || l == "cdal" || l.starts_with("cdal-sdk")
    };
    text::walk_limit(root, &skip, text::MAX_ENTRIES)
        .0
        .into_iter()
        .filter(|p| BINARY_EXTS.contains(&text::ext_lower(p).as_str()))
        .filter_map(|p| {
            let n = p.file_name()?.to_string_lossy().to_string();
            (!KNOWN_BINARIES.contains(&n.to_lowercase().as_str())).then(|| BinaryHit {
                file: text::rel(root, &p),
                line: 0,
                kind: "file".into(),
                name: n,
                text: String::new(),
            })
        })
        .collect()
}

/// Resource scripts and assembly in the mod's own folders, where a program is built into the mod.
fn embedded(root: &Path) -> (Vec<BinaryHit>, Vec<LeftOut>) {
    if root.is_file() {
        return (vec![], vec![]);
    }
    let skip = |d: &str| VENDOR_DIRS.contains(&d.to_lowercase().as_str()) || d.starts_with('.');
    let mut hits = Vec::new();
    let mut lo = Vec::new();
    for p in text::walk_limit(root, &skip, text::MAX_ENTRIES)
        .0
        .into_iter()
        .filter(|p| EMBED_EXTS.contains(&text::ext_lower(p).as_str()) && !is_generated(p))
    {
        let Ok(t) = text::read_lossy(&p) else { continue };
        let rel = text::rel(root, &p);
        if text::ext_lower(&p) == ".rc" {
            let mut lines = text::splitlines(&t);
            let (dropped, parts) = left_out(&lines);
            lo.extend(parts.into_iter().map(|(line, end, why)| LeftOut {
                file: rel.clone(),
                line,
                end,
                why,
            }));
            for (l, d) in lines.iter_mut().zip(dropped) {
                if d {
                    *l = "";
                }
            }
            let kept = lines.join("\n");
            hits.extend(binary_hits_full(&rel, &kept, true, None, p.parent(), Some(root)));
        } else {
            hits.extend(binary_hits(&rel, &t, true));
        }
    }
    (hits, lo)
}

/// Scans a mod's source folder (or one file). `vendor` includes bundled libraries.
pub fn scan(cat: &Catalog, root: &Path, vendor: bool) -> Result<Report> {
    if !root.exists() {
        return Err(Error::new(format!("{} doesn't exist", root.display())));
    }
    let prep = prepare(cat);
    let files = source_files(root, vendor)?;
    let read: Vec<(&std::path::PathBuf, String, Option<String>)> =
        files.par_iter().map(|p| (p, text::rel(root, p), text::read_lossy(p).ok())).collect();
    let (once, copies, unreadable) = read_once(read);
    let results: Vec<(String, FileResult)> = once
        .par_iter()
        .map(|(p, rel, s)| {
            let ext = text::ext_lower(p);
            (
                rel.clone(),
                scan_text(
                    cat,
                    &prep,
                    rel,
                    s,
                    PREPROCESSED_EXTS.contains(&ext.as_str()),
                    CODE_EXTS.contains(&ext.as_str()),
                    CPP_EXTS.contains(&ext.as_str()),
                ),
            )
        })
        .collect();
    let mut rep = Report {
        root: root.display().to_string(),
        files: once.len() + unreadable,
        latest_build: cat.latest().map(|b| b.build.clone()),
        copies,
        ..Default::default()
    };
    let mut cpp_files: Vec<(String, String)> = Vec::new();
    for (rel, fr) in results {
        rep.patterns.extend(fr.patterns);
        rep.values.extend(fr.values);
        rep.hooks.extend(fr.hooks);
        rep.dllmain.extend(fr.dllmain);
        rep.game_check |= fr.game_check;
        rep.binaries.extend(fr.binaries);
        rep.left_out.extend(fr.left_out);
        if let Some(kept) = fr.cpp_kept {
            cpp_files.push((rel, kept));
        }
    }
    reclassify_wrapper_hooks(&cpp_files, &mut rep.hooks);
    let (emb_hits, emb_left_out) = embedded(root);
    rep.binaries.extend(emb_hits);
    rep.left_out.extend(emb_left_out);
    rep.binaries.extend(carried(root));
    Ok(rep)
}

/// The files to scan, by path, and the copies left out: a file whose text is exactly another's (line endings
/// aside) is read once, so a folder that holds the mod's source twice doesn't count every finding twice. Empty files
/// are never copies. Also returns how many files couldn't be read. Same as `_read_once` in port_scan.py.
#[allow(clippy::type_complexity)]
fn read_once<P>(mut read: Vec<(P, String, Option<String>)>) -> (Vec<(P, String, String)>, Vec<Copy>, usize) {
    // By folder, then name: src/ comes before src-copy/.
    read.sort_by(|a, b| a.1.split('/').cmp(b.1.split('/')));
    let mut first: HashMap<String, String> = HashMap::new();
    let (mut once, mut copies, mut unreadable) = (Vec::new(), Vec::new(), 0);
    for (p, rel, s) in read {
        let Some(s) = s else {
            unreadable += 1;
            continue;
        };
        let key = s.replace("\r\n", "\n").replace('\r', "\n");
        if !key.trim().is_empty() {
            if let Some(f) = first.get(&key) {
                copies.push(Copy { file: rel, same_as: f.clone() });
                continue;
            }
            first.insert(key, rel.clone());
        }
        once.push((p, rel, s));
    }
    (once, copies, unreadable)
}

/// Scans text that isn't a source folder (for example the strings pulled out of a built mod) as one
/// file named `label`.
pub fn scan_plain(cat: &Catalog, label: &str, content: &str) -> Report {
    let prep = prepare(cat);
    let fr = scan_text(cat, &prep, label, content, false, false, false);
    Report {
        root: label.to_string(),
        files: 1,
        latest_build: cat.latest().map(|b| b.build.clone()),
        patterns: fr.patterns,
        values: fr.values,
        hooks: fr.hooks,
        dllmain: fr.dllmain,
        game_check: fr.game_check,
        binaries: fr.binaries,
        left_out: fr.left_out,
        copies: vec![],
    }
}

pub const LEFT_OUT_NOTE: &str = "A CDAL build doesn't compile these blocks (`#if 0`, or a CDAL build switch such as `#ifndef KC_CDAL`), so their patterns, addresses and hooks don't count:";
pub const COPIES_NOTE: &str = "These files are exact copies of other files, so they were read once:";
/// A whole second copy of the source would fill the report.
pub const MAX_COPIES: usize = 10;

/// The report's "Code the scan left out" part, worded like port_scan.py's. Empty when nothing was left out.
pub fn left_out_section(rep: &Report) -> Vec<String> {
    let mut out = Vec::new();
    if rep.left_out.is_empty() && rep.copies.is_empty() {
        return out;
    }
    out.push("## Code the scan left out".into());
    out.push(String::new());
    if !rep.left_out.is_empty() {
        out.push(LEFT_OUT_NOTE.into());
        out.push(String::new());
        out.extend(rep.left_out.iter().map(|b| format!("- `{}:{}-{}` (`{}`)", b.file, b.line, b.end, b.why)));
        out.push(String::new());
    }
    if !rep.copies.is_empty() {
        out.push(COPIES_NOTE.into());
        out.push(String::new());
        out.extend(rep.copies.iter().take(MAX_COPIES).map(|c| format!("- `{}` (same as `{}`)", c.file, c.same_as)));
        if rep.copies.len() > MAX_COPIES {
            out.push(format!("- and {} more.", rep.copies.len() - MAX_COPIES));
        }
        out.push(String::new());
    }
    out
}

pub const BINARIES_NOTE: &str = "A mod that carries or loads another program is two mods: each part is ported from its own source, or that part stays off (docs/agents/PORTING.md, recipe 12). This is a text scan: it warns, it can't prove.";

fn where_(b: &BinaryHit) -> String {
    if b.line == 0 {
        format!("`{}`", b.file)
    } else {
        format!("`{}:{}`", b.file, b.line)
    }
}

/// One report line for a BinaryHit, worded like port_scan.py's.
pub fn binary_line(b: &BinaryHit) -> String {
    let w = where_(b);
    let name = if b.name.is_empty() { "a file".to_string() } else { format!("`{}`", b.name) };
    match b.kind.as_str() {
        "file" => format!("{w}: the mod carries another program, {name}."),
        "embed" if b.name.is_empty() => format!("{w}: another program is built into the mod."),
        "embed" => format!("{w}: another program is built into the mod ({name})."),
        "load" if b.name.is_empty() => format!("{w}: the mod loads a file named at run time."),
        "load" => format!("{w}: the mod loads {name}."),
        "extract" => format!("{w}: the mod unpacks a resource into a file, probably another program."),
        "pin" if !b.name.is_empty() => format!("{w}: build-pinned game PE timestamp for {name} (private address table outside CDAL and site packs)."),
        "pin" => format!("{w}: the mod checks the game exe's hash, version, timestamp or size."),
        _ => format!("{w}: the mod names another mod's file, {name}, next to a memory write."),
    }
}

/// Which to-do a BinaryHit belongs to: "pin", "other_mod" or "part" (another program to port or leave out).
pub fn binary_group(b: &BinaryHit) -> &'static str {
    match b.kind.as_str() {
        "pin" => "pin",
        "other_mod" => "other_mod",
        _ => "part",
    }
}

/// The hits grouped one per program (or check), in first-seen order: (group, hits).
pub fn binary_groups(hits: &[BinaryHit]) -> Vec<(&'static str, Vec<&BinaryHit>)> {
    let mut out: Vec<(&'static str, String, Vec<&BinaryHit>)> = Vec::new();
    for b in hits {
        let g = binary_group(b);
        let key = if g == "pin" { String::new() } else { b.name.to_lowercase() };
        match out.iter_mut().find(|(og, ok, _)| *og == g && *ok == key) {
            Some(e) => e.2.push(b),
            None => out.push((g, key, vec![b])),
        }
    }
    out.into_iter().map(|(g, _, v)| (g, v)).collect()
}

/// The plain-words to-dos for BinaryHits, one per program, for "Needs a decision or a request".
pub fn binary_asks(hits: &[BinaryHit]) -> Vec<String> {
    binary_groups(hits)
        .into_iter()
        .map(|(g, bs)| {
            let w: Vec<String> = bs.iter().map(|b| where_(b)).collect();
            let w = w.join(", ");
            let name = if bs[0].name.is_empty() { "another program".to_string() } else { format!("`{}`", bs[0].name) };
            match g {
                "pin" => format!("remove the game-version check ({w}): CDAL says which game build runs (`cdal::build()`, PORTING.md step 7)"),
                "other_mod" => format!("don't write into another mod ({name}, {w}): port that part from its source, or leave it off"),
                _ => format!("the mod uses {name} ({w}), which is a mod of its own: port its source too, or leave it out of the build and that part stays off"),
            }
        })
        .collect()
}

/// The report as Markdown, worded like port_scan.py's.
pub fn to_markdown(rep: &Report, cat: &Catalog) -> String {
    let latest = cat.latest();
    let lb = latest.map(|b| b.build.as_str()).unwrap_or("?");
    let mut out: Vec<String> = vec![
        "# CDAL port scan".into(),
        String::new(),
        format!(
            "Scanned {} files under `{}`. Follow `docs/agents/PORTING.md` in the CDAL SDK for each line below. Latest CDAL build: `{}`.",
            rep.files, rep.root, lb
        ),
        String::new(),
    ];
    let mut asks: Vec<String> = Vec::new();
    out.extend(left_out_section(rep));
    out.push("## Byte patterns".into());
    out.push(String::new());
    if rep.patterns.is_empty() {
        out.push("None found.".into());
        out.push(String::new());
    }
    for h in &rep.patterns {
        out.push(format!("- `{}:{}` `{}`", h.file, h.line, h.pattern));
        let live: Vec<&Match> = h.matches.iter().filter(|m| !m.retired).collect();
        if h.matches.is_empty() {
            out.push("  - **No CDAL id has these bytes.** Search docs/reference/ids.md by what the address does. If no id fits: request one if other mods could use it (docs/guides/REQUEST_IDS.md), or put it in the mod's site pack (docs/guides/PACKS.md). PORTING.md recipe 9. Don't keep the pattern in the code.".into());
            asks.push(format!(
                "pattern at `{}:{}`: find an id, request one, or add it to the site pack",
                h.file, h.line
            ));
        }
        for m in &h.matches {
            let where_ = match m.how {
                How::Same => "same bytes".to_string(),
                How::ModInsideSig => format!("the mod's bytes start at byte {} of the CDAL signature", m.offset),
                How::SigInsideMod => format!("the CDAL signature starts at byte {} of the mod's pattern", m.offset),
            };
            let state = if m.retired {
                "retired, don't use".to_string()
            } else if let Some(v) = &m.value {
                format!("{} `{}` on {}", m.status.as_deref().unwrap_or(""), v, lb)
            } else {
                format!("**no value on {lb}**")
            };
            let ops = if m.ops.is_empty() {
                "; CDAL's recipe: none (the match itself)".to_string()
            } else {
                format!("; CDAL's recipe: `{}`", m.ops.join(" ; "))
            };
            out.push(format!(
                "  - id {} `{}` ({}): {}{}; {}",
                m.id, m.cpp, m.kind, where_, ops, state
            ));
        }
        if !live.is_empty() {
            out.push("  - Check that the mod's own offset or RIP-relative read lands where the id points: compare the mod's offset with the recipe above, and read the id's description in docs/reference/ids.md.".into());
            let ev: Vec<&str> = live.iter().filter_map(|m| bsx_event(m.id)).collect();
            if !ev.is_empty() {
                out.push(format!(
                    "  - A BSX plugin can subscribe to {} instead of hooking this itself.",
                    ev.join(", ")
                ));
            }
            if live.iter().any(|m| m.value.is_none()) {
                asks.push(format!(
                    "id for `{}:{}` has no value on {}: that feature must switch off",
                    h.file, h.line, lb
                ));
            }
        }
    }
    out.push(String::new());
    out.push("## Hardcoded addresses".into());
    out.push(String::new());
    if rep.values.is_empty() {
        out.push("None that equal a CDAL value.".into());
        out.push(String::new());
    }
    for v in &rep.values {
        out.push(format!(
            "- `{}:{}` is id {} `{}` on build {} ({}), if the mod targets that build: `{}`",
            v.file, v.line, v.id, v.cpp, v.build, v.status, v.text
        ));
    }
    if !rep.values.is_empty() {
        out.push(String::new());
        out.push("Hex numbers that match by chance are possible: check the id's description fits the use.".into());
        out.push(String::new());
    }
    out.push("## Hooks and patches".into());
    out.push(String::new());
    if rep.hooks.is_empty() {
        out.push("None found.".into());
        out.push(String::new());
    }
    for h in &rep.hooks {
        out.push(format!("- `{}:{}` {}: {}", h.file, h.line, h.what, h.action));
    }
    out.push(String::new());
    out.push("## Other programs and game-version checks".into());
    out.push(String::new());
    if rep.binaries.is_empty() {
        out.push("None found.".into());
        out.push(String::new());
    } else {
        out.push(BINARIES_NOTE.into());
        out.push(String::new());
        out.extend(rep.binaries.iter().map(|b| format!("- {}", binary_line(b))));
        out.push(String::new());
    }
    asks.extend(binary_asks(&rep.binaries));
    out.push("## Start-up".into());
    out.push(String::new());
    if !rep.dllmain.is_empty() {
        let at: Vec<String> = rep.dllmain.iter().map(|d| format!("`{d}`")).collect();
        out.push(format!(
            "- DllMain at {}. Rule: start a worker thread, never call cdal::init() or hook inside DllMain.",
            at.join(", ")
        ));
    }
    if !rep.game_check {
        out.push("- **No CrimsonDesert.exe check found.** ASI loaders also load the mod into crashpad_handler.exe; add `in_game_process()` (docs/agents/PORTING.md, step 3).".into());
        asks.push("add the CrimsonDesert.exe process check".into());
    } else {
        out.push("- The mod checks the process name already.".into());
    }
    out.push(String::new());
    if !asks.is_empty() {
        out.push("## Needs a decision or a request".into());
        out.push(String::new());
        out.extend(asks.into_iter().map(|t| format!("- {t}")));
        out.push(String::new());
    }
    out.join("\n")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn steps_into_download_wrappers() {
        let d = std::env::temp_dir().join(format!("studio-root-{}", std::process::id()));
        let inner = d.join("Mod@1a2b3c4").join("Mod");
        std::fs::create_dir_all(inner.join("src")).unwrap();
        std::fs::create_dir_all(d.join("Mod@1a2b3c4").join("__MACOSX")).unwrap();
        std::fs::write(inner.join("src").join("a.cpp"), "int a;").unwrap();
        std::fs::write(inner.join("README.md"), "x").unwrap();
        assert_eq!(source_root(&d.join("Mod@1a2b3c4")), inner);
        assert_eq!(source_root(&inner), inner);
        assert_eq!(source_root(&d.join("nope")), d.join("nope"));
        std::fs::remove_dir_all(&d).ok();
    }

    #[test]
    fn conditions_a_cdal_build_knows() {
        // The same table as test_port_scan_condition in python/tests/test_tools.py.
        for (kind, rest, want) in [
            ("ifdef", "KC_CDAL", Some(true)),
            ("ifndef", "KC_CDAL", Some(false)),
            ("ifdef", "USE_CDAL  // on", Some(true)),
            ("ifdef", "CDAL_BUILD", Some(true)),
            ("ifndef", "NO_CDAL", None),
            ("ifdef", "MYCDAL", None),
            ("ifndef", "CDAL_PORT_HPP", None),
            ("ifdef", "_DEBUG", None),
            ("if", "0", Some(false)),
            ("if", "1", Some(true)),
            ("ifdef", "CDAL_HAS_HOOKS", None),
            ("ifndef", "CDAL_SHARED", None),
            ("ifndef", "FASTLOAD_CDAL_SCAN_TEST", None),
            ("ifdef", "CDAL", Some(true)),
            ("ifndef", "DISABLE_CDAL", None),
            ("ifdef", "kc_cdal", Some(true)),
            ("if", "defined(KC_CDAL)", Some(true)),
            ("if", "!defined KC_CDAL", Some(false)),
            ("if", "!KC_CDAL", Some(false)),
            ("if", "(defined(KC_CDAL))", Some(true)),
            ("if", "defined(KC_CDAL) && defined(_DEBUG)", None),
            ("if", "defined(KC_CDAL) || defined(_DEBUG)", None),
            ("if", "KC_CDAL_VERSION >= 2", None),
            ("if", "!defined(KC_CDAL) && X > 1", Some(false)),
        ] {
            assert_eq!(condition(kind, rest), want, "#{kind} {rest}");
        }
    }

    #[test]
    fn left_out_blocks_and_unspaced_patterns() {
        let lines = [
            "#ifndef KC_CDAL",
            "MH_CreateHook(a, b, c);",
            "#else",
            "int on;",
            "#endif",
            "#ifndef KC_CDAL_GUARD",
            "#define KC_CDAL_GUARD",
            "#endif",
            "#if 0",
            "#ifdef KC_CDAL",
            "x",
            "#endif",
            "#endif",
        ];
        let (drop, parts) = left_out(&lines);
        assert_eq!(drop.iter().enumerate().filter(|(_, d)| **d).map(|(i, _)| i + 1).collect::<Vec<_>>(), vec![2, 11]);
        assert_eq!(parts, vec![(1, 3, "#ifndef KC_CDAL".to_string()), (9, 13, "#if 0".to_string())]);
        assert_eq!(spaced("48895C24 ?? 05????"), ("48 89 5C 24 ?? 05 ?? ??".to_string(), true));
        assert_eq!(spaced("48 8B ? 05"), ("48 8B ? 05".to_string(), false));
    }

    #[test]
    fn copies_are_read_once() {
        let read = vec![
            ("b", "src-copy/a.inc".to_string(), Some("x\r\ny\r\n".to_string())),
            ("a", "src/a.inc".to_string(), Some("x\ny\n".to_string())),
            ("c", "src/e.h".to_string(), Some("\n".to_string())),
            ("d", "src-copy/e.h".to_string(), Some("\n".to_string())),
            ("e", "src/gone.h".to_string(), None),
        ];
        let (once, copies, unreadable) = read_once(read);
        assert_eq!(once.iter().map(|o| o.1.as_str()).collect::<Vec<_>>(), vec!["src/a.inc", "src/e.h", "src-copy/e.h"]);
        assert_eq!(copies, vec![Copy { file: "src-copy/a.inc".into(), same_as: "src/a.inc".into() }]);
        assert_eq!(unreadable, 1);
    }

    #[test]
    fn overlap_rules() {
        let a = parse_pattern("48 8B 05 ?? ?? ?? ?? 48 85 C0");
        assert_eq!(overlap(&a, &a), Some((How::Same, 0)));
        let inner = parse_pattern("8B 05 ?? ?? ?? ?? 48 85 C0");
        // Only 5 fixed bytes agree: too generic.
        assert_eq!(overlap(&inner, &a), None);
        let long = parse_pattern("90 90 48 8B 05 11 22 33 44 48 85 C0");
        assert_eq!(overlap(&a, &long), Some((How::ModInsideSig, 2)));
    }

    #[test]
    fn short_patterns_count_only_when_exactly_a_signature() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-short-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        // Retired ID 21's whole signature is 5 bytes; the others are 5-byte strings that aren't signatures.
        std::fs::write(
            dir.join("a.cpp"),
            "auto a = \"49 01 4C 38 10\";\nauto b = \"49 01 4C 38 11\";\nauto c = \"49 01 ?? 38 10\";\nauto d = \"01 02 03\";\n",
        )
        .unwrap();
        let rep = scan(&cat, &dir, false).unwrap();
        assert_eq!(rep.patterns.len(), 1, "{:?}", rep.patterns);
        let m = &rep.patterns[0].matches[0];
        assert_eq!((m.id, m.how, m.retired), (21, How::Same, true));
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn comment_lines_are_not_code() {
        let cat = Catalog::embedded().unwrap();
        let dir = std::env::temp_dir().join(format!("studio-comment-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        // Commented-out example patterns and hook calls (Trinity's scanner.h has both) don't count; a #define
        // pattern and code after a closed block comment do.
        std::fs::write(
            dir.join("a.h"),
            "// auto old = \"48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0A\";\n\
             // MH_Initialize();\n\
             /* MH_CreateHook(a, b, c); */\n\
              * \"48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0B\"\n\
             #define kSig \"48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0C\"\n\
             /* setup */ MH_CreateHook(a, b, c);\n",
        )
        .unwrap();
        let rep = scan(&cat, &dir, false).unwrap();
        assert_eq!(rep.patterns.iter().map(|p| p.line).collect::<Vec<_>>(), vec![5], "{:?}", rep.patterns);
        assert_eq!(rep.hooks.iter().map(|h| h.line).collect::<Vec<_>>(), vec![6], "{:?}", rep.hooks);
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn adjacent_literals_are_one_pattern() {
        let cat = Catalog::embedded().unwrap();
        let w = cat.by_name("WorldSystem::sInstance").unwrap();
        let toks: Vec<&str> = w.signatures[0].pattern.split(' ').collect();
        let (a, b) = toks.split_at(toks.len() / 2);
        let dir = std::env::temp_dir().join(format!("studio-join-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        // Split over two lines, as C++ writes long patterns; the next pattern stays on its own.
        std::fs::write(
            dir.join("a.h"),
            format!(
                "auto p =\n    \"{} \"\n    \"{}\";\nauto q = \"DE AD BE EF 01 02\";\n",
                a.join(" "),
                b.join(" ")
            ),
        )
        .unwrap();
        let rep = scan(&cat, &dir, false).unwrap();
        assert_eq!(rep.patterns.len(), 2, "{:?}", rep.patterns);
        assert_eq!(
            (rep.patterns[0].line, rep.patterns[0].pattern.as_str()),
            (2, w.signatures[0].pattern.as_str())
        );
        assert!(rep.patterns[0].matches.iter().any(|m| m.id == 1 && m.how == How::Same));
        assert_eq!(rep.patterns[1].line, 4);
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn scan_finds_patterns_hooks_and_startup() {
        let cat = Catalog::embedded().unwrap();
        let w = cat.by_name("WorldSystem::sInstance").unwrap();
        let sig = &w.signatures[0].pattern;
        let dir = std::env::temp_dir().join(format!("studio-scan-{}", std::process::id()));
        std::fs::create_dir_all(dir.join("minhook")).unwrap();
        std::fs::write(
            dir.join("main.cpp"),
            format!("auto p = \"{sig}\";\nMH_CreateHook(target, det, &orig);\nBOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID) {{ return TRUE; }}\n"),
        )
        .unwrap();
        std::fs::write(dir.join("minhook/hook.c"), "MH_Initialize();").unwrap();
        let rep = scan(&cat, &dir, false).unwrap();
        assert_eq!(rep.files, 1);
        assert_eq!(rep.patterns.len(), 1);
        assert!(rep.patterns[0].matches.iter().any(|m| m.id == 1 && m.how == How::Same));
        assert_eq!(rep.hooks.len(), 1);
        assert_eq!(rep.dllmain, vec!["main.cpp:3".to_string()]);
        assert!(!rep.game_check);
        let md = to_markdown(&rep, &cat);
        assert!(md.contains("No CrimsonDesert.exe check found"));
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn system_dlls_rc_assets_and_prologue_overlaps_do_not_false_positive() {
        let dir = std::env::temp_dir().join(format!("studio-fp-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("src")).unwrap();
        std::fs::create_dir_all(dir.join("res")).unwrap();
        std::fs::write(
            dir.join("src/video.cpp"),
            "#include <windows.h>\n\
             void init() { LoadLibraryA(\"mfreadwrite.dll\"); LoadLibraryW(L\"d2d1.dll\"); LoadLibraryW(TEXT(\"mfplat.dll\")); LoadLibraryW(L\"windowscodecs.dll\"); }\n\
             void custom() { LoadLibraryA(\"custom_helper.dll\"); LoadLibrary(_T(\"custom2.dll\")); }\n\
             void res_icon(HMODULE m) { FindResourceW(m, L\"A\", RT_FONT); }\n\
             void write_log() { std::ofstream f(\"mod.log\"); }\n\
             void write_video_multiline(HMODULE m, const std::wstring& dir) {\n\
               HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(101), RT_RCDATA);\n\
               std::wstring p = dir + L\"\\\\intro.mp4\";\n\
               HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);\n\
               DWORD w; WriteFile(f, h, 4, &w, nullptr);\n\
             }\n",
        )
        .unwrap();
        std::fs::write(
            dir.join("res/assets.rc"),
            "101 RCDATA \"videos\\\\intro.mp4\"\n\
             102 RCDATA \"fonts/ui.ttf\"\n\
             103 RCDATA \"images/bg.png\"\n\
             104 RCDATA \"shaders/menu.hlsl\"\n\
             105 RCDATA \"config/menu.json\"\n\
             106 RCDATA \"payload.bin\"\n\
             107 RCDATA \"bin\\\\helper.dll\"\n\
             108 RCDATA \"bin\\\\core.asi\"\n\
             109 RCDATA \"bin\\\\tool.exe\"\n",
        )
        .unwrap();
        let cat = Catalog::embedded().unwrap();
        let rep = scan(&cat, &dir, false).unwrap();
        let loads: Vec<_> = rep.binaries.iter().filter(|b| b.kind == "load").map(|b| b.name.as_str()).collect();
        assert_eq!(loads, vec!["custom_helper.dll", "custom2.dll"]);
        assert!(rep.binaries.iter().all(|b| b.kind != "extract"), "{:?}", rep.binaries);
        let embeds: Vec<_> = rep.binaries.iter().filter(|b| b.kind == "embed").map(|b| b.line).collect();
        assert_eq!(embeds, vec![6, 7, 8, 9], "{:?}", rep.binaries);

        // Generic x64 prologue must not partial-overlap StatEntry::GetValueAt, while exact match still works.
        let prologue = parse_pattern("48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20");
        let get_val = cat.by_name("StatEntry::GetValueAt").unwrap();
        let get_val_sig = parse_pattern(&get_val.signatures[0].pattern);
        assert_eq!(overlap(&prologue, &get_val_sig), None);
        assert_eq!(overlap(&prologue, &prologue), Some((How::Same, 0)));

        // Genuine nearby non-RT_* FindResource + non-asset write (single-line, multi-line .asi, or unextended variable) still flags extract.
        for sample in [
            "void f(HMODULE m) {\n  HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(1), RT_RCDATA);\n  HANDLE f = CreateFileW(L\"core.asi\", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);\n}\n",
            "void f(HMODULE m, const std::wstring& dir) {\n  HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(1), RT_RCDATA);\n  std::wstring p = dir + L\"\\\\core.asi\";\n  HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);\n  DWORD w; WriteFile(f, h, 4, &w, nullptr);\n}\n",
            "void f(HMODULE m, const wchar_t* path) {\n  HRSRC h = FindResourceW(m, MAKEINTRESOURCEW(1), RT_RCDATA);\n  HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);\n}\n",
        ] {
            let hits = binary_hits("extract.cpp", sample, false);
            assert!(hits.iter().any(|h| h.kind == "extract"), "{sample} -> {hits:?}");
        }
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn dual_build_rc_system_dll_arrays_packaging_and_proc_hooks() {
        let dir = std::env::temp_dir().join(format!("studio-dual-fp-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("src")).unwrap();
        std::fs::create_dir_all(dir.join("res")).unwrap();
        std::fs::create_dir_all(dir.join("packaging/game_builds")).unwrap();

        std::fs::write(
            dir.join("res/mod.rc"),
            "#ifndef KC_CDAL\n\
             5000 RCDATA \"gc_core.bin\"\n\
             #endif\n\
             6001 RCDATA \"gc_bar.uibin\"\n\
             6002 RCDATA \"kc_hud.uibinary\"\n\
             6003 RCDATA \"payload.bin\"\n\
             6004 RCDATA \"extra.asi\"\n",
        )
        .unwrap();

        std::fs::write(
            dir.join("src/hooks.cpp"),
            "#include <windows.h>\n\
             const wchar_t* kXiDlls[3] = { L\"xinput1_4.dll\", L\"xinput1_3.dll\", L\"xinput9_1_0.dll\" };\n\
             const wchar_t* kMixed[2] = { L\"xinput1_4.dll\", L\"core.asi\" };\n\
             void load_pads(int i, const wchar_t* path) {\n\
               HMODULE m = LoadLibraryW(kXiDlls[i]);\n\
               HMODULE bad1 = LoadLibraryW(kMixed[i]);\n\
               HMODULE bad2 = LoadLibraryW(path);\n\
             }\n\
             void hook_win32() {\n\
               HMODULE k = GetModuleHandleW(L\"kernel32.dll\");\n\
               void* cf = k ? (void*)GetProcAddress(k, \"CreateFileW\") : nullptr; void* ga = k ? (void*)GetProcAddress(k, \"GetFileAttributesExW\") : nullptr;\n\
               MH_CreateHook(cf, nullptr, nullptr);\n\
               MH_CreateHook(ga, nullptr, nullptr);\n\
               HMODULE nt = GetModuleHandleW(L\"ntdll.dll\");\n\
               void* f = (void*)GetProcAddress(nt, \"NtCreateFile\");\n\
               MH_CreateHook(f, nullptr, nullptr);\n\
               HMODULE other = GetModuleHandleW(L\"OtherMod.asi\");\n\
               void* op = (void*)GetProcAddress(other, \"Init\");\n\
               MH_CreateHook(op, nullptr, nullptr);\n\
               void* gameFn = (void*)(base + 0x1234);\n\
               MH_CreateHook(gameFn, nullptr, nullptr);\n\
             }\n",
        )
        .unwrap();

        std::fs::write(
            dir.join("packaging/game_builds/harness.cpp"),
            "const char* p = \"48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0A\";\n",
        )
        .unwrap();
        std::fs::write(dir.join("packaging/game_builds/vt2.py"), "x = 0x5a0fd98\n").unwrap();
        std::fs::write(dir.join("packaging/extra.asi"), b"MZ").unwrap();

        let cat = Catalog::embedded().unwrap();
        let rep = scan(&cat, &dir, false).unwrap();

        // .rc #ifndef KC_CDAL goes to left_out; .uibin/.uibinary are skipped; payload.bin & extra.asi still flag.
        assert!(
            rep.left_out.iter().any(|l| l.file.replace('\\', "/") == "res/mod.rc" && l.line == 1 && l.end == 3),
            "{:?}",
            rep.left_out
        );
        let embeds: Vec<_> = rep.binaries.iter().filter(|b| b.kind == "embed").map(|b| b.line).collect();
        assert_eq!(embeds, vec![6, 7], "{:?}", rep.binaries);

        // packaging/ source files are skipped, while packaging/extra.asi is still caught by carried().
        assert!(rep.patterns.is_empty(), "{:?}", rep.patterns);
        assert!(
            rep.binaries.iter().any(|b| b.kind == "file" && b.name == "extra.asi"),
            "{:?}",
            rep.binaries
        );

        // kXiDlls is skipped; kMixed and dynamic path still flag as load.
        let load_lines: Vec<_> = rep.binaries.iter().filter(|b| b.kind == "load").map(|b| b.line).collect();
        assert_eq!(load_lines, vec![6, 7], "{:?}", rep.binaries);

        // kernel32/ntdll GetProcAddress hooks become DLL export hooks; OtherMod.asi and gameFn stay MinHook function hook.
        let hooks: Vec<_> = rep.hooks.iter().map(|h| (h.line, h.what.as_str())).collect();
        assert_eq!(
            hooks,
            vec![
                (12, "MinHook hook on a DLL export"),
                (13, "MinHook hook on a DLL export"),
                (16, "MinHook hook on a DLL export"),
                (19, "MinHook function hook"),
                (21, "MinHook function hook"),
            ],
            "{:?}",
            hooks
        );
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn detects_pe_timestamp_pin_table_in_code_not_pack_json() {
        let cat = Catalog::embedded().unwrap();
        let b = cat.builds.iter().find(|b| b.pe_timestamp >= MIN_PE_TIMESTAMP).unwrap();
        let ts_hex = format!("0x{:08X}", b.pe_timestamp);
        let dir = std::env::temp_dir().join(format!("studio-scan-pe-pins-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("next_pins.hpp"),
            format!(
                "// {ts_hex} in comment\n\
                 #ifndef USE_CDAL\n\
                 static constexpr unsigned kOld = {ts_hex}u;\n\
                 #endif\n\
                 static constexpr unsigned kPin = {ts_hex}u;\n"
            ),
        )
        .unwrap();
        std::fs::write(
            dir.join("pack.json"),
            format!("{{\"name\":\"demo\",\"reference\":{{\"build\":\"{}\",\"pe_timestamp\":\"{ts_hex}\"}}}}\n", b.build),
        )
        .unwrap();

        let rep = scan(&cat, &dir, false).unwrap();
        let pins: Vec<_> = rep
            .binaries
            .iter()
            .filter(|h| h.kind == "pin")
            .map(|h| (h.file.as_str(), h.line, h.name.as_str()))
            .collect();
        assert_eq!(pins, vec![("next_pins.hpp", 5, b.build.as_str())], "{:?}", rep.binaries);
        assert!(binary_line(&rep.binaries[0]).contains("build-pinned game PE timestamp"));
        std::fs::remove_dir_all(dir).ok();
    }

    #[test]
    fn rc_non_pe_bin_sysdir_load_and_overlay_hook_wrappers() {
        let dir = std::env::temp_dir().join(format!("studio-overlay-fp-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("res")).unwrap();
        std::fs::create_dir_all(dir.join("data")).unwrap();
        std::fs::create_dir_all(dir.join("src/core")).unwrap();
        std::fs::create_dir_all(dir.join("src/overlay")).unwrap();

        // Verified non-PE .bin data assets vs PE/archive/missing/.asi resources.
        std::fs::write(dir.join("data/pictures.bin"), b"KCBP\x2c\x02\x00\x00data").unwrap();
        std::fs::write(dir.join("data/allkeys.bin"), b"\xd2\x1d\x00\x00\x01\x00\x00\x00").unwrap();
        std::fs::write(dir.join("data/hidden_pe.bin"), b"MZ\x90\x00\x03\x00\x00\x00").unwrap();
        std::fs::write(dir.join("data/packed.bin"), b"PK\x03\x04\x14\x00\x00\x00").unwrap();
        std::fs::write(dir.join("data/helper.asi"), b"DATA1234").unwrap();
        std::fs::write(
            dir.join("res/mod.rc"),
            "1001 RCDATA \"../data/pictures.bin\"\n\
             1002 RCDATA \"../data/allkeys.bin\"\n\
             1003 RCDATA \"../data/missing.bin\"\n\
             1004 RCDATA \"../data/hidden_pe.bin\"\n\
             1005 RCDATA \"../data/packed.bin\"\n\
             1006 RCDATA \"../data/helper.asi\"\n",
        )
        .unwrap();

        std::fs::write(
            dir.join("src/core/OwnedHookInstall.h"),
            "#pragma once\n\
             namespace dl_owned_hook {\n\
             struct Slot { void* target = nullptr; };\n\
             inline bool Arm(Slot& s, void* target, void* detour, void** orig) {\n\
               if (MH_CreateHook(target, detour, orig) != MH_OK) return false;\n\
               return true;\n\
             }\n\
             inline bool ArmGame(Slot& s, void* target, void* detour, void** orig) {\n\
               if (MH_CreateHook(target, detour, orig) != MH_OK) return false;\n\
               return true;\n\
             }\n\
             inline bool UnusedArm(void* target) {\n\
               return MH_CreateHook(target, nullptr, nullptr) == MH_OK;\n\
             }\n\
             }\n",
        )
        .unwrap();

        std::fs::write(
            dir.join("src/overlay/DlOverlay.cpp"),
            "#include <windows.h>\n\
             const wchar_t* kXiDlls[3] = { L\"xinput1_4.dll\", L\"xinput1_3.dll\", L\"xinput9_1_0.dll\" };\n\
             void load_sys() {\n\
               wchar_t sys[MAX_PATH]; const UINT n = GetSystemDirectoryW(sys, MAX_PATH);\n\
               if (n) { wcscat_s(sys, L\"\\\\dxgi.dll\"); LoadLibraryW(sys); }\n\
               wchar_t sys3[MAX_PATH]; GetSystemDirectoryW(sys3, MAX_PATH);\n\
               wcscat_s(sys3, MAX_PATH, L\"\\\\d3d12.dll\"); LoadLibraryW(sys3);\n\
               wchar_t bad1[MAX_PATH]; GetSystemDirectoryW(bad1, MAX_PATH);\n\
               wcscat_s(bad1, L\"\\\\custom_mod.dll\"); LoadLibraryW(bad1);\n\
               wchar_t bad2[MAX_PATH]; GetSystemDirectoryW(bad2, MAX_PATH);\n\
               wcscat_s(bad2, other_var); LoadLibraryW(bad2);\n\
               wchar_t bad3[MAX_PATH]; GetSystemDirectoryW(bad3, MAX_PATH);\n\
               wcscat_s(bad3, L\"\\\\dxgi.dll\"); wcscpy_s(bad3, evil); LoadLibraryW(bad3);\n\
             }\n\
             static bool PatchVtableSlotUnlocked(void** vt, int index, void* fn, void** orig) {\n\
               DWORD old = 0;\n\
               if (!VirtualProtect(&vt[index], sizeof(void*), PAGE_READWRITE, &old)) return false;\n\
               VirtualProtect(&vt[index], sizeof(void*), old, &old);\n\
               return true;\n\
             }\n\
             bool PatchVtableSlot(void** vt, int index, void* fn, void** orig) {\n\
               return PatchVtableSlotUnlocked(vt, index, fn, orig);\n\
             }\n\
             bool PatchFactoryVtable(IDXGIFactory2* factory) {\n\
               IDXGIFactory2* v2 = factory;\n\
               void** vt = *reinterpret_cast<void***>(v2);\n\
               return PatchVtableSlot(vt, 15, nullptr, nullptr);\n\
             }\n\
             static bool PatchGameVtable(void** vt, int index, void* fn) {\n\
               DWORD old = 0;\n\
               return VirtualProtect(&vt[index], sizeof(void*), PAGE_READWRITE, &old) != 0;\n\
             }\n\
             void patch_actor(void* actor) {\n\
               void** vt = *reinterpret_cast<void***>(actor);\n\
               PatchGameVtable(vt, 3, nullptr);\n\
             }\n\
             bool HookOneExport(HMODULE m, const char* api) {\n\
               void* p = reinterpret_cast<void*>(GetProcAddress(m, api));\n\
               return dl_owned_hook::Arm(g_slot, p, nullptr, nullptr);\n\
             }\n\
             bool HookFactoryExportsFor(HMODULE m) { return HookOneExport(m, \"CreateDXGIFactory2\"); }\n\
             void InstallFactoryHooks() {\n\
               if (HMODULE m = GetModuleHandleW(L\"dxgi.dll\")) HookFactoryExportsFor(m);\n\
               if (HMODULE m = GetModuleHandleW(L\"sl.interposer.dll\")) HookFactoryExportsFor(m);\n\
             }\n\
             bool ArmProbeHook(int slot, void* target) {\n\
               return dl_owned_hook::Arm(g_slot, target, nullptr, nullptr);\n\
             }\n\
             void HookPresentClass(IDXGISwapChain* sc) {\n\
               void** vt = *reinterpret_cast<void***>(sc);\n\
               IDXGISwapChain1* sc1 = nullptr;\n\
               void* pP = vt[8];\n\
               void* pP1 = sc1 ? (*reinterpret_cast<void***>(sc1))[22] : nullptr;\n\
               ArmProbeHook(0, pP);\n\
               ArmProbeHook(1, pP1);\n\
             }\n\
             void InstallInputHooks() {\n\
               for (int i = 0; i < 3; ++i) {\n\
                 HMODULE m = GetModuleHandleW(kXiDlls[i]);\n\
                 FARPROC p = GetProcAddress(m, \"XInputGetState\");\n\
                 dl_owned_hook::Arm(g_slot, reinterpret_cast<void*>(p), nullptr, nullptr);\n\
               }\n\
               auto armInput = [](void* target) { return dl_owned_hook::Arm(g_slot, target, nullptr, nullptr); };\n\
               if (HMODULE u32 = GetModuleHandleW(L\"user32.dll\")) {\n\
                 if (void* p = reinterpret_cast<void*>(GetProcAddress(u32, \"GetAsyncKeyState\"))) armInput(p);\n\
               }\n\
               dl_owned_hook::ArmGame(g_slot, (void*)(base + 0x1234), nullptr, nullptr);\n\
             }\n",
        )
        .unwrap();

        let cat = Catalog::embedded().unwrap();
        let rep = scan(&cat, &dir, false).unwrap();

        // Only missing/PE/archive/.asi .rc lines flag (lines 3, 4, 5, 6); pictures.bin and allkeys.bin are skipped.
        let embeds: Vec<_> = rep.binaries.iter().filter(|b| b.kind == "embed").map(|b| b.line).collect();
        assert_eq!(embeds, vec![3, 4, 5, 6], "{:?}", rep.binaries);

        // SystemDirectoryW + system DLL appends are skipped; bad1, bad2, bad3 still flag (lines 9, 11, 13).
        let loads: Vec<_> = rep.binaries.iter().filter(|b| b.kind == "load").map(|b| b.line).collect();
        assert_eq!(loads, vec![9, 11, 13], "{:?}", rep.binaries);

        // Wrapper classification: Arm -> DirectX (non-game), ArmGame & UnusedArm stay MinHook function hook;
        // PatchVtableSlotUnlocked VirtualProtect -> DirectX, PatchGameVtable VirtualProtect stays VirtualProtect.
        let owned_hooks: Vec<_> = rep
            .hooks
            .iter()
            .filter(|h| h.file.replace('\\', "/").ends_with("OwnedHookInstall.h"))
            .map(|h| (h.line, h.what.as_str()))
            .collect();
        assert_eq!(
            owned_hooks,
            vec![
                (5, "DirectX Present / swap chain hook"),
                (9, "MinHook function hook"),
                (13, "MinHook function hook"),
            ],
            "{:?}",
            owned_hooks
        );
        let vp_hooks: Vec<_> = rep
            .hooks
            .iter()
            .filter(|h| h.file.replace('\\', "/").ends_with("DlOverlay.cpp") && (h.line == 17 || h.line == 18 || h.line == 31))
            .map(|h| (h.line, h.what.as_str()))
            .collect();
        assert_eq!(
            vp_hooks,
            vec![
                (17, "DirectX Present / swap chain hook"),
                (18, "DirectX Present / swap chain hook"),
                (31, "VirtualProtect (usually a byte patch)"),
            ],
            "{:?}",
            vp_hooks
        );
        std::fs::remove_dir_all(dir).ok();
    }
}
