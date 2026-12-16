//! "Update the ID list": the newest `ids.json` from CDAL's data releases on GitHub, so Studio knows a game
//! build and its IDs as soon as CDAL's data for it is out, without waiting for the next Studio.
//!
//! Each `data-<build>` release carries `ids.json.gz` (.github/workflows/data-release.yml). Studio asks GitHub
//! for the releases, takes the newest data release that has it, downloads it with the curl that ships with
//! Windows 10 and 11, checks its SHA-256 against the one GitHub lists, checks that it loads as a catalog, and
//! only then puts it in place. Anonymous downloads work for the public repository; if GH_TOKEN, GITHUB_TOKEN
//! or the GitHub CLI (`gh auth token`) provides a token, Studio sends it to avoid GitHub API rate limits.

use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};

use crate::catalog::{Catalog, Source};
use crate::i18n::tr;

/// Where CDAL's releases are.
pub const REPO: &str = "cdal-dev/CDAL";
/// The file on each data release.
pub const ASSET: &str = "ids.json.gz";
/// Bigger than any ID list: a download over this is not one.
const MAX_DOWNLOAD: u64 = 64 << 20;
const MAX_UNPACKED: u64 = 256 << 20;

/// The release asset to download.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Pick {
    pub tag: String,
    /// The API URL of the asset (downloads with `Accept: application/octet-stream`).
    pub url: String,
    pub sha256: String,
}

/// What was installed, kept next to the list as `ids-release.json`.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
pub struct Installed {
    pub tag: String,
    pub sha256: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct Updated {
    /// The ids.json to load.
    pub path: String,
    pub tag: String,
    /// False when the newest list was already the one installed.
    pub downloaded: bool,
}

#[derive(Deserialize)]
struct RawAsset {
    name: String,
    url: String,
    #[serde(default)]
    digest: Option<String>,
}

#[derive(Deserialize)]
struct RawRelease {
    tag_name: String,
    #[serde(default)]
    draft: bool,
    #[serde(default)]
    published_at: Option<String>,
    #[serde(default)]
    assets: Vec<RawAsset>,
}

/// The newest published data release with an `ids.json.gz` that GitHub lists a SHA-256 for.
pub fn pick(releases: &[u8]) -> Option<Pick> {
    let mut all: Vec<RawRelease> = serde_json::from_slice(releases).ok()?;
    all.retain(|r| !r.draft && r.tag_name.starts_with("data-"));
    // ISO 8601 times sort as text.
    all.sort_by(|a, b| b.published_at.cmp(&a.published_at));
    all.into_iter().find_map(|r| {
        let a = r.assets.into_iter().find(|a| a.name == ASSET)?;
        let sha = a.digest.as_deref()?.strip_prefix("sha256:")?.to_ascii_lowercase();
        (sha.len() == 64 && sha.chars().all(|c| c.is_ascii_hexdigit())).then(|| Pick {
            tag: r.tag_name,
            url: a.url,
            sha256: sha,
        })
    })
}

/// Where Studio's GitHub sign-in comes from, or why there is none.
pub enum SignIn {
    /// A token, and where it came from: GH_TOKEN, GITHUB_TOKEN, or the gh.exe that gave it.
    Token { token: String, from: String },
    /// No GH_TOKEN or GITHUB_TOKEN, and no GitHub CLI on the PATH or in the folders it installs to.
    NoCli,
    /// The GitHub CLI is there, but `gh auth token` gave no token (not signed in, or it failed), and why.
    NotSignedIn { gh: PathBuf, why: String },
}

impl SignIn {
    fn token(&self) -> Option<&str> {
        match self {
            SignIn::Token { token, .. } => Some(token),
            _ => None,
        }
    }
}

/// The GitHub CLI: on the PATH Studio started with, then (on Windows) on the PATH Windows has now and in the
/// folders its installers use. An install made while Studio was open only reaches programs started after
/// it, so the PATH Studio started with may not have it yet.
pub fn find_gh() -> Option<PathBuf> {
    let exe = if cfg!(windows) { "gh.exe" } else { "gh" };
    #[allow(unused_mut)]
    let mut dirs: Vec<PathBuf> = std::env::var_os("PATH").map(|p| std::env::split_paths(&p).collect()).unwrap_or_default();
    #[cfg(windows)]
    {
        use winreg::enums::{HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE};
        use winreg::RegKey;
        let keys = [
            (HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment"),
            (HKEY_CURRENT_USER, "Environment"),
        ];
        for (root, key) in keys {
            if let Ok(path) = RegKey::predef(root).open_subkey(key).and_then(|k| k.get_value::<String, _>("Path")) {
                dirs.extend(expand_vars(&path).split(';').map(PathBuf::from));
            }
        }
        let folders = [
            ("ProgramFiles", "GitHub CLI"),
            ("ProgramFiles(x86)", "GitHub CLI"),
            ("LOCALAPPDATA", "Programs\\GitHub CLI"),
            ("LOCALAPPDATA", "Microsoft\\WinGet\\Links"),
            ("USERPROFILE", "scoop\\shims"),
            ("ProgramData", "chocolatey\\bin"),
        ];
        for (var, sub) in folders {
            if let Some(base) = std::env::var_os(var) {
                dirs.push(PathBuf::from(base).join(sub));
            }
        }
    }
    dirs.into_iter()
        .filter(|d| !d.as_os_str().is_empty())
        .map(|d| d.join(exe))
        .find(|p| p.is_file())
}

/// `%NAME%` in a registry PATH, filled from the environment. An unknown name stays as it is.
#[cfg_attr(not(windows), allow(dead_code))]
fn expand_vars(s: &str) -> String {
    let mut out = String::new();
    let mut rest = s;
    while let Some(i) = rest.find('%') {
        out.push_str(&rest[..i]);
        let after = &rest[i + 1..];
        let Some(j) = after.find('%') else {
            out.push_str(&rest[i..]);
            return out;
        };
        let name = &after[..j];
        match std::env::var(name) {
            Ok(v) if !name.is_empty() => out.push_str(&v),
            _ => {
                out.push('%');
                out.push_str(name);
                out.push('%');
            }
        }
        rest = &after[j + 1..];
    }
    out.push_str(rest);
    out
}

/// The GitHub sign-in from GH_TOKEN, GITHUB_TOKEN or the GitHub CLI, or why there is none.
pub fn sign_in() -> SignIn {
    for v in ["GH_TOKEN", "GITHUB_TOKEN"] {
        if let Ok(t) = std::env::var(v) {
            if !t.trim().is_empty() {
                return SignIn::Token { token: t.trim().to_string(), from: v.to_string() };
            }
        }
    }
    let Some(gh) = find_gh() else {
        return SignIn::NoCli;
    };
    let mut cmd = Command::new(&gh);
    cmd.args(["auth", "token"]).stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::piped());
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x0800_0000); // no console window
    }
    let mut child = match cmd.spawn() {
        Ok(c) => c,
        Err(e) => return SignIn::NotSignedIn { gh, why: e.to_string() },
    };
    let out_pipe = child.stdout.take();
    let err_pipe = child.stderr.take();
    let out_reader = std::thread::spawn(move || {
        let mut buf = Vec::new();
        if let Some(mut p) = out_pipe {
            let _ = p.read_to_end(&mut buf);
        }
        buf
    });
    let err_reader = std::thread::spawn(move || {
        let mut buf = Vec::new();
        if let Some(mut p) = err_pipe {
            let _ = p.read_to_end(&mut buf);
        }
        buf
    });
    let started = std::time::Instant::now();
    let status = loop {
        match child.try_wait() {
            Ok(Some(s)) => break s,
            Ok(None) if started.elapsed() < std::time::Duration::from_secs(5) => {
                std::thread::sleep(std::time::Duration::from_millis(20));
            }
            Ok(None) => {
                let _ = child.kill();
                let _ = child.wait();
                return SignIn::NotSignedIn { gh, why: "gh auth token timed out".into() };
            }
            Err(e) => return SignIn::NotSignedIn { gh, why: e.to_string() },
        }
    };
    let stdout = out_reader.join().unwrap_or_default();
    let stderr = err_reader.join().unwrap_or_default();
    let t = String::from_utf8_lossy(&stdout).trim().to_string();
    if status.success() && !t.is_empty() {
        return SignIn::Token { token: t, from: gh.display().to_string() };
    }
    let err = String::from_utf8_lossy(&stderr);
    let why = err.lines().map(str::trim).find(|l| !l.is_empty()).map(str::to_string);
    SignIn::NotSignedIn { why: why.unwrap_or_else(|| status.to_string()), gh }
}

/// Why a GET failed: GitHub's HTTP status (with curl's words), or a message ready to show.
enum Fail {
    Http(u16, String),
    Said(String),
}

/// The HTTP status in curl's "The requested URL returned error: 404".
fn http_status(curl_said: &str) -> Option<u16> {
    let at = curl_said.find("returned error: ")? + "returned error: ".len();
    let digits: String = curl_said[at..].chars().take_while(char::is_ascii_digit).collect();
    digits.parse().ok()
}

/// One GET with curl. The token goes in through curl's config on stdin, so it never shows in the process
/// list, and curl doesn't send it on to the download host GitHub redirects to.
fn get(url: &str, accept: &str, token: Option<&str>, out: &Path) -> Result<(), Fail> {
    let github = url.starts_with("https://api.github.com/");
    let mut cmd = Command::new(if cfg!(windows) { "curl.exe" } else { "curl" });
    cmd.args(["-fsSL", "--proto", "=https", "--proto-redir", "=https", "--max-time", "120", "--max-filesize"])
        .arg(MAX_DOWNLOAD.to_string())
        .args(["-K", "-", "-H"])
        .arg(format!("Accept: {accept}"))
        .args(["-H", "User-Agent: CDAL-Studio"]);
    if github {
        cmd.args(["-H", "X-GitHub-Api-Version: 2022-11-28"]);
    }
    cmd.arg("-o")
        .arg(out)
        .arg(url)
        .stdin(Stdio::piped())
        .stdout(Stdio::null())
        .stderr(Stdio::piped());
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x0800_0000);
    }
    let mut child = cmd.spawn().map_err(|e| {
        Fail::Said(tr("Couldn't run curl ({error}). Windows 10 and 11 include it.", &[("error", e.to_string())]))
    })?;
    if let Some(mut stdin) = child.stdin.take() {
        let config = token.map(|t| format!("header = \"Authorization: Bearer {t}\"\n")).unwrap_or_default();
        let _ = stdin.write_all(config.as_bytes());
    }
    let r = child.wait_with_output().map_err(|e| Fail::Said(e.to_string()))?;
    if r.status.success() {
        return Ok(());
    }
    let _ = std::fs::remove_file(out);
    let why = String::from_utf8_lossy(&r.stderr).trim().to_string();
    if let Some(code) = http_status(&why) {
        return Err(Fail::Http(code, why));
    }
    Err(Fail::Said(network_error(github, &why)))
}

fn network_error(github: bool, why: &str) -> String {
    let unreachable = why.contains("resolve") || why.contains("connect") || why.contains("timed out");
    match (github, unreachable) {
        (true, true) => tr("Studio couldn't reach GitHub: check the internet connection.", &[]),
        (true, false) => tr("GitHub didn't answer ({why}). Try again later.", &[("why", why.to_string())]),
        (false, true) => tr("Studio couldn't reach the CDAL Hub: check the internet connection.", &[]),
        (false, false) => tr("The CDAL Hub didn't answer ({why}). Try again later.", &[("why", why.to_string())]),
    }
}

/// One public file or GitHub API answer, downloaded into memory through a file in the temp folder. Uses the
/// author's GitHub sign-in for the API when there is one, and goes on without it when GitHub refuses it.
pub(crate) fn fetch_bytes(url: &str, accept: &str) -> Result<Vec<u8>, String> {
    static N: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);
    let n = N.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
    let tmp = std::env::temp_dir().join(format!("cdal-studio-{}-{n}.part", std::process::id()));
    let github = url.starts_with("https://api.github.com/");
    let auth = if github { sign_in() } else { SignIn::NoCli };
    let mut r = get(url, accept, auth.token(), &tmp);
    let mut used_anon_retry = false;
    if auth.token().is_some() && matches!(r, Err(Fail::Http(401 | 403 | 404, _))) {
        used_anon_retry = true;
        r = get(url, accept, None, &tmp);
    }
    let body = match r {
        Ok(()) => std::fs::read(&tmp).map_err(|e| e.to_string()),
        Err(Fail::Said(why)) => Err(why),
        Err(Fail::Http(code, why)) if github => {
            let effective = if used_anon_retry { &SignIn::NoCli } else { &auth };
            Err(explain(code, why, effective, None))
        }
        Err(Fail::Http(_, why)) => Err(tr("The CDAL Hub didn't answer ({why}). Try again later.", &[("why", why)])),
    };
    let _ = std::fs::remove_file(&tmp);
    body
}

/// The GitHub account a token belongs to, to name it when GitHub refuses it.
fn account(token: &str, dir: &Path) -> Option<String> {
    let tmp = dir.join("user.json.part");
    get("https://api.github.com/user", "application/vnd.github+json", Some(token), &tmp).ok()?;
    let body = std::fs::read(&tmp).ok();
    let _ = std::fs::remove_file(&tmp);
    let v: serde_json::Value = serde_json::from_slice(&body?).ok()?;
    v.get("login")?.as_str().map(str::to_string)
}

/// What to tell the author when GitHub answered `code`: the real cause, from the sign-in Studio had.
fn explain(code: u16, why: String, auth: &SignIn, account: Option<String>) -> String {
    if !matches!(code, 401 | 403 | 404) {
        return tr("GitHub didn't answer ({why}). Try again later.", &[("why", why)]);
    }
    match auth {
        SignIn::Token { from, .. } if code == 401 => tr(
            "GitHub didn't accept the sign-in from {source}: it may have expired. Run gh auth login again in PowerShell, then try again.",
            &[("source", from.clone())],
        ),
        SignIn::Token { .. } => match account {
            Some(name) => tr(
                "GitHub refused the account {account} access to CDAL's releases ({why}). Check your GitHub sign-in or try again later.",
                &[("account", name), ("why", why)],
            ),
            None => tr(
                "GitHub refused or rate-limited this account for CDAL's releases ({why}). Check your GitHub sign-in or try again later.",
                &[("why", why)],
            ),
        },
        SignIn::NoCli => tr(
            "GitHub didn't return CDAL's releases ({why}). It may have rate-limited anonymous requests; try again later, or install the GitHub CLI (cli.github.com) and run gh auth login once in PowerShell.",
            &[("why", why)],
        ),
        SignIn::NotSignedIn { gh, .. } => tr(
            "GitHub didn't return CDAL's releases ({why}). Try again later, or sign in with the GitHub CLI at {path} (gh auth login in PowerShell) to avoid anonymous rate limits.",
            &[("path", gh.display().to_string()), ("why", why)],
        ),
    }
}

pub(crate) fn sha256_hex(bytes: &[u8]) -> String {
    Sha256::digest(bytes).iter().map(|b| format!("{b:02x}")).collect()
}

/// Checks `gz` against `sha256`, unpacks it, checks that it is a CDAL ID list, and returns the JSON.
pub fn verify(gz: &[u8], sha256: &str) -> Result<Vec<u8>, String> {
    if sha256_hex(gz) != sha256.to_ascii_lowercase() {
        return Err(tr("The download doesn't match its SHA-256 on GitHub, so Studio didn't use it. Try again later.", &[]));
    }
    let mut json = Vec::new();
    flate2::read::GzDecoder::new(gz)
        .take(MAX_UNPACKED + 1)
        .read_to_end(&mut json)
        .map_err(|e| tr("The download isn't a CDAL ID list ({error}).", &[("error", e.to_string())]))?;
    if json.len() as u64 > MAX_UNPACKED {
        return Err(tr("The download isn't a CDAL ID list ({error}).", &[("error", "too big".to_string())]));
    }
    Catalog::from_json(&json, Source { kind: "file".into(), path: None })
        .map_err(|e| tr("The download isn't a CDAL ID list ({error}).", &[("error", e.to_string())]))?;
    Ok(json)
}

/// The installed list's record in `dir`, if any.
pub fn installed(dir: &Path) -> Option<Installed> {
    let t = std::fs::read(dir.join("ids-release.json")).ok()?;
    serde_json::from_slice(&t).ok()
}

/// Downloads the newest ID list into `dir` (ids.json and ids-release.json), unless it is already there.
pub fn update(dir: &Path) -> Result<Updated, String> {
    std::fs::create_dir_all(dir)
        .map_err(|e| tr("Couldn't make {folder}: {error}", &[("folder", dir.display().to_string()), ("error", e.to_string())]))?;
    let auth = sign_in();
    let mut token = auth.token();
    let fail = |f: Fail, tok: Option<&str>| match f {
        Fail::Said(m) => m,
        Fail::Http(code, why) => {
            let name = if matches!(code, 403 | 404) { tok.and_then(|t| account(t, dir)) } else { None };
            explain(code, why, &auth, name)
        }
    };
    let tmp: PathBuf = dir.join("releases.json.part");
    let releases_url = format!("https://api.github.com/repos/{REPO}/releases?per_page=100");
    if let Err(err) = get(&releases_url, "application/vnd.github+json", token, &tmp) {
        if matches!(err, Fail::Http(401, _)) && token.is_some() {
            // Public releases don't need auth; fall back to an anonymous request if an expired token 401s.
            token = None;
            get(&releases_url, "application/vnd.github+json", None, &tmp)
                .map_err(|e| fail(e, None))?;
        } else {
            return Err(fail(err, token));
        }
    }
    let releases = std::fs::read(&tmp).map_err(|e| e.to_string())?;
    let _ = std::fs::remove_file(&tmp);
    let p = pick(&releases).ok_or_else(|| tr("No CDAL data release has an ID list yet. Studio keeps the one it has.", &[]))?;
    let path = dir.join("ids.json");
    if installed(dir).is_some_and(|i| i.sha256 == p.sha256) && path.is_file() {
        return Ok(Updated { path: path.display().to_string(), tag: p.tag, downloaded: false });
    }
    let part = dir.join("ids.json.gz.part");
    get(&p.url, "application/octet-stream", token, &part).map_err(|e| fail(e, token))?;
    let gz = std::fs::read(&part).map_err(|e| e.to_string())?;
    let _ = std::fs::remove_file(&part);
    let json = verify(&gz, &p.sha256)?;
    // Write, then swap in: a crash mid-write never leaves half a list.
    let new = dir.join("ids.json.new");
    std::fs::write(&new, &json)
        .and_then(|_| std::fs::rename(&new, &path))
        .map_err(|e| tr("Couldn't write {file}: {error}", &[("file", path.display().to_string()), ("error", e.to_string())]))?;
    let rec = Installed { tag: p.tag.clone(), sha256: p.sha256 };
    let _ = std::fs::write(dir.join("ids-release.json"), serde_json::to_vec_pretty(&rec).unwrap_or_default());
    Ok(Updated { path: path.display().to_string(), tag: p.tag, downloaded: true })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn picks_the_newest_data_release_with_a_checked_list() {
        let sha = "a".repeat(64);
        let raw = format!(
            r#"[
            {{"tag_name":"v0.7.7","draft":false,"published_at":"2026-11-18T00:00:00Z","assets":[{{"name":"ids.json.gz","url":"u0","digest":"sha256:{sha}"}}]}},
            {{"tag_name":"data-1.0.0.3732","draft":true,"published_at":"2026-11-20T00:00:00Z","assets":[{{"name":"ids.json.gz","url":"u1","digest":"sha256:{sha}"}}]}},
            {{"tag_name":"data-1.0.0.3663","draft":false,"published_at":"2026-11-13T00:00:00Z","assets":[{{"name":"ids.json.gz","url":"u2","digest":"sha256:{sha}"}}]}},
            {{"tag_name":"data-1.0.0.3700","draft":false,"published_at":"2026-11-19T00:00:00Z","assets":[{{"name":"ids.json.gz","url":"u3"}}]}},
            {{"tag_name":"data-1.0.0.3576","draft":false,"published_at":"2026-11-01T00:00:00Z","assets":[]}}
        ]"#
        );
        let p = pick(raw.as_bytes()).unwrap();
        assert_eq!((p.tag.as_str(), p.url.as_str()), ("data-1.0.0.3663", "u2"));
        assert_eq!(pick(b"[]"), None);
        assert_eq!(pick(b"not json"), None);
    }

    #[test]
    fn curls_http_status_is_read_from_its_message() {
        assert_eq!(http_status("curl: (22) The requested URL returned error: 404"), Some(404));
        assert_eq!(http_status("curl: (22) The requested URL returned error: 401 Unauthorized"), Some(401));
        assert_eq!(http_status("curl: (6) Could not resolve host: api.github.com"), None);
    }

    #[test]
    fn registry_paths_fill_known_variables_and_keep_the_rest() {
        let home = std::env::var("PATH").unwrap_or_default();
        assert_eq!(expand_vars("%PATH%\\x;%NO_SUCH_VAR_CDAL%;50%"), format!("{home}\\x;%NO_SUCH_VAR_CDAL%;50%"));
        assert_eq!(expand_vars("C:\\plain"), "C:\\plain");
    }

    #[test]
    fn a_refusal_names_its_real_cause() {
        let token = SignIn::Token { token: "t".into(), from: "GH_TOKEN".into() };
        let no_cli = explain(404, "404".into(), &SignIn::NoCli, None);
        assert!(no_cli.contains("GitHub CLI") && no_cli.contains("404"), "{no_cli}");
        let gh = SignIn::NotSignedIn { gh: PathBuf::from("C:\\gh.exe"), why: "no oauth token".into() };
        let not_in = explain(403, "rate limit".into(), &gh, None);
        assert!(not_in.contains("C:\\gh.exe") && not_in.contains("rate limit"), "{not_in}");
        assert!(explain(401, String::new(), &token, None).contains("didn't accept the sign-in from GH_TOKEN"));
        let named = explain(404, "404".into(), &token, Some("someone".into()));
        assert!(named.contains("account someone access") && named.contains("404"), "{named}");
        assert!(explain(404, "404".into(), &token, None).contains("refused or rate-limited"));
        assert!(explain(500, "boom".into(), &token, None).contains("boom"));
        assert!(network_error(false, "Could not resolve host").contains("CDAL Hub"));
        assert!(network_error(false, "HTTP 502").contains("CDAL Hub"));
        assert!(network_error(true, "Could not resolve host").contains("GitHub"));
    }

    #[test]
    fn a_list_is_used_only_when_its_hash_matches_and_it_loads() {
        let mut gz = Vec::new();
        {
            let mut e = flate2::write::GzEncoder::new(&mut gz, flate2::Compression::default());
            let list = std::fs::read(Path::new(env!("CARGO_MANIFEST_DIR")).join("../../docs/reference/ids.json")).unwrap();
            e.write_all(&list).unwrap();
            e.finish().unwrap();
        }
        let good = sha256_hex(&gz);
        assert!(verify(&gz, &good).is_ok(), "{:?}", verify(&gz, &good));
        assert!(verify(&gz, &"0".repeat(64)).is_err());
        let mut bad = Vec::new();
        {
            let mut e = flate2::write::GzEncoder::new(&mut bad, flate2::Compression::default());
            e.write_all(b"{\"nope\": 1}").unwrap();
            e.finish().unwrap();
        }
        assert!(verify(&bad, &sha256_hex(&bad)).is_err());
    }
}
