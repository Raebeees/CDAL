//! CDAL Studio's engine: everything the app and the `cdal-studio` command line do, without a window.
//!
//! - [`catalog`]: the CDAL ID catalog (docs/reference/ids.json), embedded, with ranked search.
//! - [`scan`]: the port scan, the same findings as `python -m cdal_tools port-scan`.
//! - [`features`]: the features a mod's source declares (`require({...})`, `CDAL_ID_` arrays, script.json),
//!   the same reader as `cdal enroll --source`.
//! - [`enroll`]: enrollment files (db/mods/<key>.json), their checks and the status on each game build.
//! - [`plan`]: the port plan: feature table, `require()` blocks, agent hand-off, pack and request drafts.
//! - [`check`]: the "Done means" checklist, checked against the mod's source, and the "Requires CDAL" line.
//! - [`scaffold`]: new projects that already follow the rules (C++ plugin, BSX plugin, BSX Lua script).
//! - [`doctor`]: finds the game, names its build and checks the CDAL, BSX and ASI loader install.
//! - [`hookslog`]: reads CDAL/hooks.log.
//! - [`lastrun`]: reads local run diagnostics (session.json, notes, kept runs, and logs).
//! - [`i18n`]: the translations of the texts the app shows (English for the command line).
//! - [`pe`]: PE fingerprint, file version and imports.
//! - [`fetch`]: downloads a mod's source from GitHub, for porting a mod you only had the .asi of.
//! - [`installer`]: installs, updates and removes CDAL and BSX, by running `tools/update-data.ps1`.
//! - [`loader`]: which ASI loader the game has, whether it loads mods from bin64, and installing one.
//! - [`status`]: what a player has and the one thing to do next, with what the public Hub says.
//! - [`inspect`]: a built mod (.asi or .dll) without its source: what it uses and how to port it.

pub mod autoport;
pub mod bsx_config;
pub mod build;
pub mod catalog;
pub mod check;
pub mod dev_bridge;
pub mod doctor;
pub mod enroll;
pub mod features;
pub mod fetch;
pub mod handover;
pub mod hookslog;
pub mod i18n;
pub mod ids_update;
pub mod inspect;
pub mod installer;
pub mod lastrun;
pub mod loader;
pub mod mcp;
pub mod pe;
pub mod plan;
pub mod scaffold;
pub mod scan;
pub mod scripter;
pub mod startup;
pub mod status;
mod text;
pub mod workcopy;

pub use catalog::Catalog;

#[derive(Debug, Clone)]
pub struct Error(pub String);

impl Error {
    pub fn new(msg: impl Into<String>) -> Self {
        Error(msg.into())
    }
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for Error {}

impl From<std::io::Error> for Error {
    fn from(e: std::io::Error) -> Self {
        Error(e.to_string())
    }
}

pub type Result<T> = std::result::Result<T, Error>;

/// The CDAL release this Studio was built for, from the catalog it embeds.
pub const STUDIO_VERSION: &str = env!("CARGO_PKG_VERSION");

/// The newest released CDAL this Studio knows: the first versioned heading in CHANGELOG.md when it was built.
pub const CDAL_KNOWN_VERSION: &str = env!("CDAL_KNOWN_VERSION");

/// "0.6.0", "0.6" or "0.6.0.0" as numbers, for comparing versions; None when it doesn't start with a number.
pub fn version_parts(v: &str) -> Option<Vec<u32>> {
    let v = v.trim().trim_start_matches(['v', 'V']);
    let parts: Vec<u32> = v.split('.').map_while(|p| p.trim().parse().ok()).collect();
    (!parts.is_empty()).then_some(parts)
}

/// Compares two versions by their numbers; missing parts count as 0 ("0.6" == "0.6.0.0").
pub fn version_cmp(a: &str, b: &str) -> Option<std::cmp::Ordering> {
    let (mut a, mut b) = (version_parts(a)?, version_parts(b)?);
    let n = a.len().max(b.len());
    a.resize(n, 0);
    b.resize(n, 0);
    Some(a.cmp(&b))
}

#[cfg(test)]
mod version_tests {
    use super::*;
    use std::cmp::Ordering::*;

    #[test]
    fn compares_versions() {
        assert_eq!(version_cmp("0.6", "0.6.0.0"), Some(Equal));
        assert_eq!(version_cmp("0.5.2", "0.6"), Some(Less));
        assert_eq!(version_cmp("v0.10.0", "0.9.9"), Some(Greater));
        assert_eq!(version_cmp("unknown", "0.6"), None);
        assert!(version_parts(CDAL_KNOWN_VERSION).is_some(), "{CDAL_KNOWN_VERSION}");
    }
}
