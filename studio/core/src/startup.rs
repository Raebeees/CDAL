//! What `DllMain` actually does, for Check's start-up line (AGENTS.md rules 1 and 2, PORTING.md step 3).
//!
//! Finds the body of `DllMain` by matching braces, with comments and string literals blanked out, and looks one
//! level into the functions it calls that are defined in the same file. Lambdas (a thread started with
//! `[]{ ... }`) run later on their own thread, so their bodies don't count. A text reading, not a compiler: when
//! it can't find the body, Check says to look by eye.

use std::sync::OnceLock;

use regex::Regex;

/// One call `DllMain` (or a function it calls) must not make.
#[derive(Debug, Clone, PartialEq)]
pub struct Problem {
    /// The call as written, such as `LoadLibraryW` or `std::filesystem`.
    pub call: String,
    /// `file:line`.
    pub at: String,
}

/// What [`read`] found in one `DllMain`.
#[derive(Debug, Clone)]
pub struct DllMain {
    /// `file:line` of `DllMain`.
    pub at: String,
    pub problems: Vec<Problem>,
    /// The CrimsonDesert.exe check is in `DllMain` or a function it calls.
    pub checks_process: bool,
}

struct Res {
    dllmain: Regex,
    forbidden: Regex,
    call: Regex,
    lambda: Regex,
    game_check: Regex,
}

fn res() -> &'static Res {
    static R: OnceLock<Res> = OnceLock::new();
    R.get_or_init(|| Res {
        dllmain: Regex::new(r"\bDllMain\s*\(").unwrap(),
        forbidden: Regex::new(concat!(
            r"\b(LoadLibrary(?:Ex)?[AW]?|CreateFile[AW2]?|MoveFile(?:Ex)?[AW]?|DeleteFile[AW]?|CopyFile(?:Ex)?[AW]?|",
            r"GetPrivateProfile\w*|WritePrivateProfile\w*|FindResource(?:Ex)?[AW]?|VirtualProtect(?:Ex)?|Sleep(?:Ex)?|",
            r"WaitForSingleObject(?:Ex)?|WaitForMultipleObjects(?:Ex)?|fopen|_wfopen|MH_\w+|DetourAttach|",
            r"DetourTransactionBegin|WriteProcessMemory)\s*\(|",
            r"\b(cdal::init|cdal_init|cdal::require|cdal_require|safetyhook::create_\w+|MidHook::create(?:_at)?|",
            r"Patch::create(?:_at)?)\s*\(|",
            r"(\.install(?:_at)?|\.require)\s*\(|",
            r"\b(std::filesystem|std::ifstream|std::ofstream|std::fstream)\b",
        ))
        .unwrap(),
        call: Regex::new(r"(?:^|[^\w:.>])([A-Za-z_]\w*)\s*\(").unwrap(),
        lambda: Regex::new(r"\[[^\[\]\n]*\]\s*(?:\([^()]*\))?[^{};()\[\]]*\{").unwrap(),
        game_check: Regex::new(r#"(?i)L?["']CrimsonDesert\.exe["']|\bin_game_process\s*\("#).unwrap(),
    })
}

/// `s` with comments and the insides of string and character literals turned into spaces (newlines kept), so
/// byte offsets and line numbers stay the same.
pub fn blank(s: &str) -> String {
    let b = s.as_bytes();
    let mut out = b.to_vec();
    let mut i = 0;
    let space = |out: &mut Vec<u8>, from: usize, to: usize| {
        for c in out.iter_mut().take(to).skip(from) {
            if *c != b'\n' {
                *c = b' ';
            }
        }
    };
    while i < b.len() {
        match b[i] {
            b'/' if b.get(i + 1) == Some(&b'/') => {
                let end = b[i..].iter().position(|&c| c == b'\n').map(|p| i + p).unwrap_or(b.len());
                space(&mut out, i, end);
                i = end;
            }
            b'/' if b.get(i + 1) == Some(&b'*') => {
                let end = s[i + 2..].find("*/").map(|p| i + 2 + p + 2).unwrap_or(b.len());
                space(&mut out, i, end);
                i = end;
            }
            q @ (b'"' | b'\'') => {
                let mut j = i + 1;
                while j < b.len() && b[j] != q && b[j] != b'\n' {
                    j += if b[j] == b'\\' { 2 } else { 1 };
                }
                let end = j.min(b.len());
                space(&mut out, i + 1, end);
                i = end + 1;
            }
            _ => i += 1,
        }
    }
    // Only ASCII bytes were replaced, by spaces, so this stays UTF-8.
    String::from_utf8(out).unwrap_or_default()
}

/// The index just past the bracket that closes the one at `open`, in blanked text.
fn closing(b: &[u8], open: usize, o: u8, c: u8) -> Option<usize> {
    let mut depth = 0usize;
    for (k, &ch) in b.iter().enumerate().skip(open) {
        if ch == o {
            depth += 1;
        } else if ch == c {
            depth -= 1;
            if depth == 0 {
                return Some(k + 1);
            }
        }
    }
    None
}

/// The body (between its braces) of the function whose name ends at `name_end`, if this is a definition.
fn body_after(b: &[u8], paren: usize) -> Option<(usize, usize)> {
    let close = closing(b, paren, b'(', b')')?;
    let mut k = close;
    // Qualifiers between `)` and `{`: const, noexcept, override, a trailing return type.
    while k < b.len() && b[k] != b'{' && b[k] != b';' && b[k] != b'(' && b[k] != b')' && b[k] != b'}' && b[k] != b',' {
        k += 1;
    }
    if b.get(k) != Some(&b'{') {
        return None;
    }
    let end = closing(b, k, b'{', b'}')?;
    Some((k + 1, end - 1))
}

/// Where the bodies of lambdas are in `body` (blanked text): they run on their own thread, later.
fn lambdas(body: &str) -> Vec<(usize, usize)> {
    let r = res();
    let mut out = Vec::new();
    let mut from = 0;
    while let Some(m) = r.lambda.find_at(body, from) {
        let open = m.end() - 1;
        match closing(body.as_bytes(), open, b'{', b'}') {
            Some(end) => {
                out.push((open + 1, end - 1));
                from = end;
            }
            None => break,
        }
    }
    out
}

/// `text` with the byte ranges in `cut` turned into spaces (newlines kept).
fn cut_out(text: &str, cut: &[(usize, usize)]) -> String {
    let mut out: Vec<u8> = text.as_bytes().to_vec();
    for &(a, b) in cut {
        for c in out.iter_mut().take(b).skip(a) {
            if *c != b'\n' {
                *c = b' ';
            }
        }
    }
    // A cut can split a multi-byte character; lossy keeps the length close enough for a search.
    String::from_utf8_lossy(&out).into_owned()
}

const NOT_CALLS: &[&str] = &[
    "if", "while", "for", "switch", "return", "sizeof", "catch", "defined", "static_cast", "reinterpret_cast",
    "const_cast", "dynamic_cast", "decltype", "alignof", "DllMain", "TRUE", "FALSE",
];

fn line_of(text: &str, at: usize) -> usize {
    text[..at.min(text.len())].matches('\n').count() + 1
}

/// Every `DllMain` with a body in `files` (relative path, text), with what it and the functions it calls in the
/// same file do. `None` when there is a `DllMain` but no body Studio could read.
pub fn read(files: &[(String, String)]) -> Option<Vec<DllMain>> {
    let r = res();
    let mut found = Vec::new();
    let mut saw_any = false;
    for (rel, text) in files {
        let kept = crate::scan::strip_left_out(text);
        let bl = blank(&kept);
        let b = bl.as_bytes();
        for m in r.dllmain.find_iter(&bl) {
            saw_any = true;
            let Some((start, end)) = body_after(b, m.end() - 1) else { continue };
            let mut d = DllMain {
                at: format!("{rel}:{}", line_of(&kept, m.start())),
                problems: Vec::new(),
                checks_process: false,
            };
            let look = |from: usize, to: usize, d: &mut DllMain| {
                let cut = lambdas(&bl[from..to]);
                let code = cut_out(&bl[from..to], &cut);
                for c in r.forbidden.captures_iter(&code) {
                    let g = c.iter().skip(1).flatten().next().unwrap();
                    let call = g.as_str().trim_start_matches('.').to_string();
                    let at = format!("{rel}:{}", line_of(&kept, from + g.start()));
                    if !d.problems.iter().any(|p| p.at == at && p.call == call) {
                        d.problems.push(Problem { call, at });
                    }
                }
                // The exe name is a string literal, blanked in `code`: read the original, minus the lambdas.
                if r.game_check.is_match(&cut_out(&kept[from..to], &cut)) {
                    d.checks_process = true;
                }
                code
            };
            let code = look(start, end, &mut d);
            // One level into functions defined in this file.
            let mut seen: Vec<String> = Vec::new();
            for c in r.call.captures_iter(&code) {
                let name = c[1].to_string();
                if NOT_CALLS.contains(&name.as_str()) || seen.contains(&name) {
                    continue;
                }
                seen.push(name.clone());
                let def = Regex::new(&format!(r"\b{}\s*\(", regex::escape(&name))).unwrap();
                for dm in def.find_iter(&bl) {
                    if dm.start() >= start && dm.start() < end {
                        continue;
                    }
                    if let Some((s2, e2)) = body_after(b, dm.end() - 1) {
                        look(s2, e2, &mut d);
                        break;
                    }
                }
            }
            found.push(d);
        }
    }
    if saw_any && found.is_empty() {
        None
    } else {
        Some(found)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn one(text: &str) -> Option<Vec<DllMain>> {
        read(&[("main.cpp".to_string(), text.to_string())])
    }

    #[test]
    fn a_clean_dllmain_passes() {
        let t = "bool in_game_process() { wchar_t p[260]; GetModuleFileNameW(nullptr, p, 260); return wcsstr(p, L\"CrimsonDesert.exe\"); }\n\
                 DWORD WINAPI start(LPVOID) { Sleep(100); cdal::init(); return 0; }\n\
                 BOOL WINAPI DllMain(HINSTANCE m, DWORD r, LPVOID) {\n  if (r == DLL_PROCESS_ATTACH && in_game_process()) {\n    DisableThreadLibraryCalls(m);\n    if (HANDLE t = CreateThread(nullptr, 0, start, nullptr, 0, nullptr)) CloseHandle(t);\n  }\n  return TRUE;\n}\n";
        let d = one(t).unwrap();
        assert_eq!(d.len(), 1);
        assert!(d[0].problems.is_empty(), "{:?}", d[0].problems);
        assert!(d[0].checks_process);
    }

    #[test]
    fn loads_file_work_and_hooks_in_dllmain_or_a_helper_are_problems() {
        let t = "static void setup() {\n  CopyFileW(L\"a\", L\"b\", FALSE);\n  GetPrivateProfileIntW(L\"s\", L\"k\", 0, L\"x.ini\");\n}\n\
                 BOOL APIENTRY DllMain(HMODULE m, DWORD r, LPVOID) {\n  // LoadLibraryW(L\"old.asi\");\n  if (r == DLL_PROCESS_ATTACH) {\n    setup();\n    LoadLibraryW(L\"core.asi\");\n    g_hook.install(ids::A::B, &f, {\"M\", 0}, &e);\n    std::thread([] { cdal::init(); }).detach();\n  }\n  return TRUE;\n}\n";
        let d = one(t).unwrap();
        let calls: Vec<&str> = d[0].problems.iter().map(|p| p.call.as_str()).collect();
        assert_eq!(calls, vec!["LoadLibraryW", "install", "CopyFileW", "GetPrivateProfileIntW"], "{:?}", d[0].problems);
        assert_eq!(d[0].problems[0].at, "main.cpp:9");
        assert_eq!(d[0].problems[2].at, "main.cpp:2");
        assert!(!d[0].checks_process);
    }

    #[test]
    fn a_declaration_only_is_unreadable() {
        assert!(one("BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID);\n").is_none());
        assert!(one("int x;\n").unwrap().is_empty());
    }

    #[test]
    fn blank_keeps_offsets() {
        let s = "a(\"x{\"); // }\n/* { */ b('}');";
        let b = blank(s);
        assert_eq!(b.len(), s.len());
        assert!(!b.contains('}') && !b.contains('{'));
        assert_eq!(b.matches('\n').count(), 1);
    }

    #[test]
    fn dual_build_dllmain_skips_non_cdal_and_if_zero_branches() {
        let clean_dual = "static bool in_game_process();\n\
            static void open_paths() {\n  CopyFileW(L\"a\", L\"b\", FALSE);\n}\n\
            BOOL WINAPI DllMain(HINSTANCE m, DWORD r, LPVOID) {\n\
              if (r == DLL_PROCESS_ATTACH && in_game_process()) {\n\
            #ifdef KC_CDAL\n\
                HANDLE t = CreateThread(nullptr, 0, nullptr, nullptr, 0, nullptr);\n\
            #else\n\
                open_paths();\n\
                LoadLibraryW(L\"core.asi\");\n\
            #endif\n\
            #if 0\n\
                DeleteFileW(L\"old.ini\");\n\
            #endif\n\
              }\n\
              return TRUE;\n\
            }\n";
        let d = one(clean_dual).unwrap();
        assert_eq!(d.len(), 1);
        assert!(d[0].problems.is_empty(), "{:?}", d[0].problems);
        assert!(d[0].checks_process);

        let dirty_cdal = "static bool in_game_process();\n\
            BOOL WINAPI DllMain(HINSTANCE m, DWORD r, LPVOID) {\n\
              if (r == DLL_PROCESS_ATTACH && in_game_process()) {\n\
            #ifdef KC_CDAL\n\
                LoadLibraryW(L\"bad.asi\");\n\
            #else\n\
                CopyFileW(L\"a\", L\"b\", FALSE);\n\
            #endif\n\
              }\n\
              return TRUE;\n\
            }\n";
        let d2 = one(dirty_cdal).unwrap();
        assert_eq!(d2[0].problems.len(), 1);
        assert_eq!(d2[0].problems[0].call, "LoadLibraryW");
        assert_eq!(d2[0].problems[0].at, "main.cpp:5");
    }
}
