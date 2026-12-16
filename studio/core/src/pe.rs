//! Just enough PE reading: the fingerprint CDAL matches builds by, a DLL's file version and the DLLs it imports.

use std::io::Read;
use std::path::Path;

use serde::Serialize;

use crate::{Error, Result};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
pub struct Fingerprint {
    pub pe_timestamp: u32,
    pub size_of_image: u32,
}

fn u16_at(b: &[u8], o: usize) -> Option<u16> {
    b.get(o..o + 2).map(|s| u16::from_le_bytes([s[0], s[1]]))
}
fn u32_at(b: &[u8], o: usize) -> Option<u32> {
    b.get(o..o + 4).map(|s| u32::from_le_bytes([s[0], s[1], s[2], s[3]]))
}

fn nt_offset(b: &[u8]) -> Result<usize> {
    if b.get(0..2) != Some(b"MZ") {
        return Err(Error::new("not a Windows executable (no MZ header)"));
    }
    let lfanew = u32_at(b, 0x3C).ok_or_else(|| Error::new("truncated PE"))? as usize;
    if b.get(lfanew..lfanew.saturating_add(4)) != Some(b"PE\0\0") {
        return Err(Error::new("not a PE file"));
    }
    Ok(lfanew)
}

/// The PE timestamp and SizeOfImage of headers already in memory.
pub fn fingerprint_bytes(b: &[u8]) -> Result<Fingerprint> {
    let nt = nt_offset(b)?;
    let ts = u32_at(b, nt + 8).ok_or_else(|| Error::new("truncated PE"))?;
    let soi = u32_at(b, nt + 24 + 56).ok_or_else(|| Error::new("truncated PE"))?;
    Ok(Fingerprint {
        pe_timestamp: ts,
        size_of_image: soi,
    })
}

/// Reads only the first 4 KiB of the file.
pub fn fingerprint(path: &Path) -> Result<Fingerprint> {
    let mut f = std::fs::File::open(path).map_err(|e| Error::new(format!("{}: {e}", path.display())))?;
    let mut buf = vec![0u8; 4096];
    let n = f.read(&mut buf)?;
    buf.truncate(n);
    fingerprint_bytes(&buf)
}

struct Section {
    va: u32,
    vsize: u32,
    raw: u32,
    rsize: u32,
}

fn sections(b: &[u8], nt: usize) -> Vec<Section> {
    let n = u16_at(b, nt + 6).unwrap_or(0) as usize;
    let opt = u16_at(b, nt + 20).unwrap_or(0) as usize;
    let first = nt + 24 + opt;
    (0..n.min(96))
        .filter_map(|i| {
            let o = first + i * 40;
            Some(Section {
                vsize: u32_at(b, o + 8)?,
                va: u32_at(b, o + 12)?,
                rsize: u32_at(b, o + 16)?,
                raw: u32_at(b, o + 20)?,
            })
        })
        .collect()
}

fn rva_to_off(secs: &[Section], rva: u32) -> Option<usize> {
    // Checked arithmetic throughout: a damaged or hostile header must not overflow.
    secs.iter()
        .find(|s| rva >= s.va && (rva as u64) < s.va as u64 + s.vsize.max(s.rsize) as u64)
        .map(|s| (rva - s.va) as usize + s.raw as usize)
}

/// Where the headers say the resources are: (their RVA, the file's sections).
fn resource_dir(b: &[u8]) -> Option<(u32, Vec<Section>)> {
    let nt = nt_offset(b).ok()?;
    let magic = u16_at(b, nt + 24)?;
    let dirs = nt + 24 + if magic == 0x20B { 112 } else { 96 };
    let res_rva = u32_at(b, dirs + 2 * 8).filter(|r| *r != 0)?;
    Some((res_rva, sections(b, nt)))
}

/// The version resource's bytes. `b` is what `secs`' raw offsets point into.
fn version_blob<'a>(b: &'a [u8], res_rva: u32, secs: &[Section]) -> Option<&'a [u8]> {
    let base = rva_to_off(secs, res_rva)?;
    // Type 16 (RT_VERSION) -> first name -> first language -> data entry.
    let entry = |dir: usize, want: Option<u32>| -> Option<u32> {
        let named = u16_at(b, dir + 12)? as usize;
        let ids = u16_at(b, dir + 14)? as usize;
        for i in 0..(named + ids).min(4096) {
            let e = dir + 16 + i * 8;
            let id = u32_at(b, e)?;
            let off = u32_at(b, e + 4)?;
            if want.is_none_or(|w| id == w) {
                return Some(off);
            }
        }
        None
    };
    let t = entry(base, Some(16))?;
    let n = entry(base + (t & 0x7FFF_FFFF) as usize, None)?;
    let l = entry(base + (n & 0x7FFF_FFFF) as usize, None)?;
    let data = base + (l & 0x7FFF_FFFF) as usize;
    let rva = u32_at(b, data)?;
    let size = u32_at(b, data + 4)? as usize;
    let off = rva_to_off(secs, rva)?;
    b.get(off..off.checked_add(size)?)
}

/// The fixed file version (`VS_FIXEDFILEINFO`) as "a.b.c.d".
fn fixed_version(blob: &[u8]) -> Option<String> {
    let sig = 0xFEEF04BDu32.to_le_bytes();
    let at = blob.windows(4).position(|w| w == sig)?;
    let ms = u32_at(blob, at + 8)?;
    let ls = u32_at(blob, at + 12)?;
    Some(format!("{}.{}.{}.{}", ms >> 16, ms & 0xFFFF, ls >> 16, ls & 0xFFFF))
}

/// The fixed file version (`VS_FIXEDFILEINFO`) as "a.b.c.d", if the file has a version resource.
pub fn file_version_bytes(b: &[u8]) -> Option<String> {
    let (res_rva, secs) = resource_dir(b)?;
    fixed_version(version_blob(b, res_rva, &secs)?)
}

/// A text of the version resource, such as `ProductName` or `FileDescription`.
pub fn version_string_bytes(b: &[u8], key: &str) -> Option<String> {
    let (res_rva, secs) = resource_dir(b)?;
    string_in(version_blob(b, res_rva, &secs)?, key)
}

/// A `String` entry of a version resource: three 16-bit numbers (wLength, wValueLength, wType == 1) starting
/// on a 4-byte boundary, the key in UTF-16 with its zero, padding to 4 bytes, then the value.
fn string_in(blob: &[u8], key: &str) -> Option<String> {
    let want: Vec<u8> = key.encode_utf16().chain([0]).flat_map(u16::to_le_bytes).collect();
    for (at, w) in blob.windows(want.len()).enumerate() {
        if w != want.as_slice() || at < 6 || (at - 6) % 4 != 0 || u16_at(blob, at - 2) != Some(1) {
            continue;
        }
        let Some(len) = u16_at(blob, at - 4).map(usize::from) else {
            continue;
        };
        let start = (at + want.len()).next_multiple_of(4);
        let text: Vec<u16> = (0..len)
            .map_while(|i| u16_at(blob, start + i * 2))
            .take_while(|c| *c != 0)
            .collect();
        let s = String::from_utf16_lossy(&text).trim().to_string();
        if !s.is_empty() {
            return Some(s);
        }
    }
    None
}

/// The file version of a program of any size, such as the game's: reads only its headers and resources.
pub fn exe_version(path: &Path) -> Option<String> {
    use std::io::{Seek, SeekFrom};
    let mut f = std::fs::File::open(path).ok()?;
    let mut head = Vec::new();
    f.by_ref().take(64 << 10).read_to_end(&mut head).ok()?;
    let (res_rva, secs) = resource_dir(&head)?;
    let s = secs
        .into_iter()
        .find(|s| res_rva >= s.va && u64::from(res_rva) < u64::from(s.va) + u64::from(s.vsize.max(s.rsize)))?;
    f.seek(SeekFrom::Start(s.raw.into())).ok()?;
    let mut data = Vec::new();
    f.take(u64::from(s.rsize).min(64 << 20)).read_to_end(&mut data).ok()?;
    fixed_version(version_blob(&data, res_rva, &[Section { raw: 0, ..s }])?)
}

fn c_string(b: &[u8], off: usize) -> Option<String> {
    let s = b.get(off..)?;
    let end = s.iter().take(260).position(|&c| c == 0)?;
    let t = &s[..end];
    t.iter()
        .all(|c| c.is_ascii_graphic() || *c == b' ')
        .then(|| String::from_utf8_lossy(t).into_owned())
}

/// The DLLs a PE file imports, normal and delay-loaded, in file order without repeats.
pub fn imports_bytes(b: &[u8]) -> Result<Vec<String>> {
    let nt = nt_offset(b)?;
    let magic = u16_at(b, nt + 24).ok_or_else(|| Error::new("truncated PE"))?;
    let dirs = nt + 24 + if magic == 0x20B { 112 } else { 96 };
    let secs = sections(b, nt);
    let mut out: Vec<String> = Vec::new();
    // (directory index, descriptor size, offset of the name RVA in a descriptor)
    for (index, size, name_at) in [(1usize, 20usize, 12usize), (13, 32, 4)] {
        let Some(rva) = u32_at(b, dirs + index * 8).filter(|r| *r != 0) else {
            continue;
        };
        let Some(base) = rva_to_off(&secs, rva) else { continue };
        for i in 0..512 {
            let d = base + i * size;
            let Some(desc) = b.get(d..d + size) else { break };
            if desc.iter().all(|&c| c == 0) {
                break;
            }
            let name = u32_at(b, d + name_at)
                .and_then(|r| rva_to_off(&secs, r))
                .and_then(|o| c_string(b, o));
            if let Some(n) = name {
                if !out.iter().any(|o| o.eq_ignore_ascii_case(&n)) {
                    out.push(n);
                }
            }
        }
    }
    Ok(out)
}

/// True if a PE file exports the named symbol by name.
pub fn has_export_bytes(b: &[u8], want: &str) -> bool {
    let Ok(nt) = nt_offset(b) else { return false };
    let Some(magic) = u16_at(b, nt + 24) else { return false };
    let dirs = nt + 24 + if magic == 0x20B { 112 } else { 96 };
    let Some(rva) = u32_at(b, dirs).filter(|r| *r != 0) else { return false };
    let secs = sections(b, nt);
    let Some(exp) = rva_to_off(&secs, rva) else { return false };
    let num_names = u32_at(b, exp + 24).unwrap_or(0).min(8192) as usize;
    let Some(names_off) = u32_at(b, exp + 32).and_then(|r| rva_to_off(&secs, r)) else {
        return false;
    };
    for i in 0..num_names {
        let Some(name) = u32_at(b, names_off + i * 4)
            .and_then(|r| rva_to_off(&secs, r))
            .and_then(|o| c_string(b, o))
        else {
            continue;
        };
        if name == want {
            return true;
        }
    }
    false
}

/// True for a 64-bit (PE32+) file.
pub fn is_64bit(b: &[u8]) -> bool {
    nt_offset(b).ok().and_then(|nt| u16_at(b, nt + 24)) == Some(0x20B)
}

pub fn file_version(path: &Path) -> Option<String> {
    // Version resources sit near the end of small DLLs; cdal.dll is a few hundred KB, so read it whole.
    let meta = std::fs::metadata(path).ok()?;
    if meta.len() > 64 << 20 {
        return None;
    }
    file_version_bytes(&std::fs::read(path).ok()?)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Damaged headers (random bytes over a valid start) give an error or None, never a panic.
    #[test]
    fn never_panics_on_damaged_files() {
        let mut x: u64 = 0x2545F4914F6CDD1D;
        let mut next = || {
            x ^= x << 13;
            x ^= x >> 7;
            x ^= x << 17;
            x
        };
        for round in 0..3000 {
            let len = 64 + (next() % 1500) as usize;
            let mut b: Vec<u8> = (0..len).map(|_| next() as u8).collect();
            b[0..2].copy_from_slice(b"MZ");
            let nt = 0x40 + (next() % 64) as usize;
            if round % 2 == 0 && nt + 4 < len {
                b[0x3C..0x40].copy_from_slice(&(nt as u32).to_le_bytes());
                b[nt..nt + 4].copy_from_slice(b"PE\0\0");
            }
            let _ = fingerprint_bytes(&b);
            let _ = file_version_bytes(&b);
            let _ = version_string_bytes(&b, "ProductName");
            let _ = imports_bytes(&b);
            let _ = has_export_bytes(&b, "bsx_plugin_query");
            let _ = is_64bit(&b);
        }
    }

    #[test]
    fn rejects_non_pe() {
        assert!(fingerprint_bytes(b"hello").is_err());
        assert!(!has_export_bytes(b"hello", "bsx_plugin_query"));
    }

    #[test]
    fn detects_named_export() {
        let mut b = vec![0u8; 0x300];
        b[0..2].copy_from_slice(b"MZ");
        b[0x3C..0x40].copy_from_slice(&0x80u32.to_le_bytes());
        b[0x80..0x84].copy_from_slice(b"PE\0\0");
        b[0x80 + 6..0x80 + 8].copy_from_slice(&1u16.to_le_bytes()); // 1 section
        b[0x80 + 20..0x80 + 22].copy_from_slice(&240u16.to_le_bytes()); // SizeOfOptionalHeader
        b[0x80 + 24..0x80 + 26].copy_from_slice(&0x20Bu16.to_le_bytes()); // PE32+
        b[0x80 + 24 + 112..0x80 + 24 + 116].copy_from_slice(&0x200u32.to_le_bytes()); // Export RVA
        b[0x80 + 24 + 116..0x80 + 24 + 120].copy_from_slice(&40u32.to_le_bytes());
        let sec = 0x80 + 24 + 240;
        b[sec + 8..sec + 12].copy_from_slice(&0x200u32.to_le_bytes()); // VirtualSize
        b[sec + 12..sec + 16].copy_from_slice(&0x200u32.to_le_bytes()); // VirtualAddress
        b[sec + 16..sec + 20].copy_from_slice(&0x100u32.to_le_bytes()); // SizeOfRawData
        b[sec + 20..sec + 24].copy_from_slice(&0x200u32.to_le_bytes()); // PointerToRawData
        // Export directory at 0x200 (RVA 0x200)
        b[0x200 + 24..0x200 + 28].copy_from_slice(&1u32.to_le_bytes()); // NumberOfNames
        b[0x200 + 32..0x200 + 36].copy_from_slice(&0x230u32.to_le_bytes()); // AddressOfNames RVA
        b[0x230..0x234].copy_from_slice(&0x240u32.to_le_bytes()); // Name[0] RVA
        let sym = b"bsx_plugin_query\0";
        b[0x240..0x240 + sym.len()].copy_from_slice(sym);
        assert!(has_export_bytes(&b, "bsx_plugin_query"));
        assert!(!has_export_bytes(&b, "other_symbol"));
    }

    #[test]
    fn reads_a_minimal_header() {
        let mut b = vec![0u8; 512];
        b[0..2].copy_from_slice(b"MZ");
        b[0x3C..0x40].copy_from_slice(&0x80u32.to_le_bytes());
        b[0x80..0x84].copy_from_slice(b"PE\0\0");
        b[0x88..0x8C].copy_from_slice(&0x6AB28F00u32.to_le_bytes());
        b[0x80 + 24 + 56..0x80 + 24 + 60].copy_from_slice(&0x173AB000u32.to_le_bytes());
        let f = fingerprint_bytes(&b).unwrap();
        assert_eq!(
            f,
            Fingerprint {
                pe_timestamp: 0x6AB28F00,
                size_of_image: 0x173AB000
            }
        );
    }

    #[test]
    fn string_in_skips_unaligned_and_binary_matches() {
        let utf16 = |s: &str| s.encode_utf16().chain([0]).flat_map(u16::to_le_bytes).collect::<Vec<u8>>();
        let mut blob = Vec::new();
        // A value inside Comments mentioning ProductName (not a String header with wType == 1)
        blob.extend(0u16.to_le_bytes());
        blob.extend(12u16.to_le_bytes());
        blob.extend(1u16.to_le_bytes());
        blob.extend(utf16("Comments"));
        blob.resize(blob.len().next_multiple_of(4), 0);
        blob.extend(utf16("ProductName"));
        // A binary entry (wType == 0) with the key name
        blob.resize(blob.len().next_multiple_of(4), 0);
        blob.extend(0u16.to_le_bytes());
        blob.extend(5u16.to_le_bytes());
        blob.extend(0u16.to_le_bytes());
        blob.extend(utf16("ProductName"));
        blob.resize(blob.len().next_multiple_of(4), 0);
        blob.extend(utf16("Wrong"));
        // The real aligned text entry (wType == 1)
        blob.resize(blob.len().next_multiple_of(4), 0);
        blob.extend(0u16.to_le_bytes());
        blob.extend(20u16.to_le_bytes());
        blob.extend(1u16.to_le_bytes());
        blob.extend(utf16("ProductName"));
        blob.resize(blob.len().next_multiple_of(4), 0);
        blob.extend(utf16("Ultimate-ASI-Loader"));
        assert_eq!(string_in(&blob, "ProductName").as_deref(), Some("Ultimate-ASI-Loader"));
    }
}
