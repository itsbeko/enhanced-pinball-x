//! EPX.epx: only the [Settings] lines we change are touched, everything else is kept as the player wrote it.
use std::path::PathBuf;

pub fn folder() -> PathBuf {
    let base = if cfg!(windows) {
        std::env::var_os("APPDATA").map(PathBuf::from)
    } else {
        std::env::var_os("XDG_DATA_HOME").map(PathBuf::from).or_else(|| std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".local/share")))
    };
    base.unwrap_or_default().join("EPX")
}

pub struct Settings { path: PathBuf, lines: Vec<String> }

impl Settings {
    pub fn load() -> Self { Self::from(folder().join("10.8").join("EPX.epx")) }
    pub fn from(path: PathBuf) -> Self {
        let t = std::fs::read_to_string(&path).unwrap_or_default();
        Self { path, lines: t.lines().map(str::to_string).collect() }
    }

    fn find(&self, key: &str) -> (Option<usize>, Option<usize>) {
        let (mut inside, mut end, mut hit) = (false, None, None);
        for (i, l) in self.lines.iter().enumerate() {
            let l = l.trim();
            if l.starts_with('[') {
                inside = l.eq_ignore_ascii_case("[Settings]");
                if inside { end = Some(i) }
            } else if inside && !l.is_empty() {
                end = Some(i);
                if !l.starts_with(';') && l.split('=').next().is_some_and(|k| k.trim().eq_ignore_ascii_case(key)) { hit = Some(i) }
            }
        }
        (hit, end)
    }
    pub fn get(&self, key: &str) -> Option<String> {
        let v = self.lines[self.find(key).0?].split_once('=')?.1.trim().to_string();
        (!v.is_empty()).then_some(v)
    }
    pub fn num(&self, key: &str, default: f32) -> f32 { self.get(key).and_then(|v| v.parse().ok()).unwrap_or(default) }

    pub fn set(&mut self, key: &str, value: &str) -> std::io::Result<()> {
        // The game may have rewritten the file since we read it
        if self.path.exists() { *self = Self::from(self.path.clone()); }
        let line = format!("{key} = {value}");
        match self.find(key) {
            (Some(i), _) => self.lines[i] = line,
            (None, Some(e)) => self.lines.insert(e + 1, line),
            (None, None) => {
                self.lines.push("[Settings]".into());
                self.lines.push(line);
            }
        }
        if let Some(d) = self.path.parent() { std::fs::create_dir_all(d)?; }
        let tmp = self.path.with_extension("epx.new");
        std::fs::write(&tmp, self.lines.join("\n") + "\n")?;
        std::fs::rename(tmp, &self.path)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn keeps_the_rest() {
        let p = std::env::temp_dir().join(format!("epx-test-{}.epx", std::process::id()));
        std::fs::write(&p, "; hello\n[Settings]\nMaxFPS =\n; note\nPerformance = 0\n\n[Player]\nPerformance = 7\n").unwrap();
        let mut s = Settings::from(p.clone());
        assert_eq!(s.get("MaxFPS"), None);
        s.set("performance", "1").unwrap();
        s.set("DMD", "1").unwrap();
        assert_eq!(std::fs::read_to_string(&p).unwrap(), "; hello\n[Settings]\nMaxFPS =\n; note\nperformance = 1\nDMD = 1\n\n[Player]\nPerformance = 7\n");
        std::fs::remove_file(&p).unwrap();
        s.set("DMD", "2").unwrap(); // file gone: written again
        assert_eq!(Settings::from(p.clone()).get("DMD").as_deref(), Some("2"));
        std::fs::remove_file(&p).unwrap();
    }
}
