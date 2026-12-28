//! Tables on disk: finding them, and reading the name and author stored inside each .vpx.
use std::io::Read;
use std::path::{Path, PathBuf};

#[derive(Clone, Default)]
pub struct Table {
    pub path: PathBuf,
    pub name: String,
    pub inner: String, // the shared name, when several tables carry it
    pub author: String,
}

pub fn find(dir: &Path, depth: u32, out: &mut Vec<PathBuf>) {
    let Ok(list) = std::fs::read_dir(dir) else { return };
    for e in list.flatten() {
        let p = e.path();
        // file_type() does not follow links: a looping link cannot trap the scan
        match e.file_type() {
            Ok(t) if t.is_dir() && depth > 0 => find(&p, depth - 1, out),
            Ok(_) if is_table(&p) => out.push(p),
            _ => {}
        }
    }
}

pub fn is_table(p: &Path) -> bool {
    p.is_file() && p.extension().is_some_and(|e| e.eq_ignore_ascii_case("vpx"))
}

fn stream(f: &mut cfb::CompoundFile<std::fs::File>, name: &str, max: u64) -> Option<Vec<u8>> {
    let mut v = Vec::new();
    f.open_stream(format!("/TableInfo/{name}")).ok()?.take(max).read_to_end(&mut v).ok()?;
    Some(v)
}

fn text(v: Option<Vec<u8>>) -> String {
    let u: Vec<u16> = v.unwrap_or_default().chunks_exact(2).map(|c| u16::from_le_bytes([c[0], c[1]])).collect();
    String::from_utf16_lossy(&u).chars().filter(|c| !c.is_control()).collect::<String>().trim().to_string()
}

/// Never fails: a damaged file still shows up under its file name.
pub fn read(p: &Path) -> Table {
    let stem = p.file_stem().map(|s| s.to_string_lossy().to_string()).unwrap_or_default();
    let mut t = Table { path: p.into(), name: stem, ..Default::default() };
    if let Ok(mut f) = std::fs::File::open(p).and_then(cfb::CompoundFile::open) {
        let n = text(stream(&mut f, "TableName", 4096));
        if !n.is_empty() { t.name = n; }
        t.author = text(stream(&mut f, "AuthorName", 4096));
    }
    t
}
