//! EPX launcher: drop a table, or pick one, and play. License: GPLv3+
#![cfg_attr(windows, windows_subsystem = "windows")]
mod settings;
mod tables;

use eframe::egui::{self, pos2, vec2, Align2, Color32, CornerRadius, FontId, Key, Rect, Sense, Stroke, StrokeKind};
use settings::Settings;
use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::process::Child;
use std::sync::mpsc::{channel, Receiver};
use std::time::{Duration, Instant};
use tables::Table;

// Grey and black, nothing else
const BG: Color32 = Color32::from_gray(0x2A);
const FIELD: Color32 = Color32::from_gray(0x16);
const RAISED: Color32 = Color32::from_gray(0x3A);
const HOVER: Color32 = Color32::from_gray(0x46);
const LINE: Color32 = Color32::from_gray(0x5A);
const DIM: Color32 = Color32::from_gray(0xA6);
const TEXT: Color32 = Color32::from_gray(0xEC);

fn french() -> bool {
    use std::sync::OnceLock;
    static F: OnceLock<bool> = OnceLock::new();
    *F.get_or_init(|| {
        if let Ok(l) = std::env::var("EPX_LANG") { return l.starts_with("fr"); }
        #[cfg(windows)]
        {
            #[link(name = "kernel32")]
            extern "system" { fn GetUserDefaultUILanguage() -> u16; }
            // SAFETY: no argument, returns a plain number
            return unsafe { GetUserDefaultUILanguage() } & 0x3FF == 0x0C;
        }
        #[cfg(not(windows))]
        ["LC_ALL", "LC_MESSAGES", "LANG"].iter().find_map(|v| std::env::var(v).ok().filter(|s| !s.is_empty())).is_some_and(|l| l.starts_with("fr"))
    })
}
fn tr(en: &'static str, fr: &'static str) -> &'static str { if french() { fr } else { en } }

/// A frame with its title set in the line, as in the old desktops.
fn group(ui: &mut egui::Ui, title: &str, add: impl FnOnce(&mut egui::Ui)) {
    ui.add_space(9.0);
    let wide = ui.available_width();
    let r = egui::Frame::new().inner_margin(egui::Margin { left: 16, right: 16, top: 20, bottom: 14 }).show(ui, |ui| {
        ui.set_width(wide - 32.0);
        add(ui);
    }).response.rect;
    let p = ui.painter();
    p.rect_stroke(r, 3.0, Stroke::new(1.0, LINE), StrokeKind::Inside);
    let g = p.layout_no_wrap(title.into(), FontId::proportional(15.0), TEXT);
    let at = r.min + vec2(12.0, -g.size().y * 0.5);
    p.rect_filled(Rect::from_min_size(at - vec2(6.0, 0.0), g.size() + vec2(12.0, 0.0)), 0.0, BG);
    p.galley(at, g, TEXT);
    ui.add_space(6.0);
}

struct App {
    dirs: Vec<PathBuf>,
    recent: HashMap<PathBuf, u64>, // last played
    tables: Vec<Table>,
    loading: Option<Receiver<Table>>,
    logo: egui::TextureHandle,
    search: String,
    chosen: Option<PathBuf>,
    follow: bool,
    folders: bool,
    settings: Settings,
    game: Option<(Child, Instant, String)>,
    message: Option<String>,
}

fn list_file() -> PathBuf { settings::folder().join("launcher.txt") }

fn engine() -> Option<PathBuf> {
    let here = std::env::current_exe().ok()?.parent()?.to_path_buf();
    let n = if cfg!(windows) { "epx-engine.exe" } else { "epx" };
    [here.join("engine").join(n), here.join(n)].into_iter().find(|p| p.is_file())
}

impl App {
    fn new(cc: &eframe::CreationContext, open: Vec<PathBuf>) -> Self {
        let mut f = egui::FontDefinitions::default();
        f.font_data.insert("epx".into(), egui::FontData::from_static(include_bytes!("police.ttf")).into());
        f.families.get_mut(&egui::FontFamily::Proportional).unwrap().insert(0, "epx".into());
        cc.egui_ctx.set_fonts(f);
        cc.egui_ctx.set_theme(egui::Theme::Dark);
        cc.egui_ctx.all_styles_mut(|s| {
            s.visuals.panel_fill = BG;
            s.visuals.window_fill = BG;
            s.visuals.window_stroke = Stroke::new(1.0, LINE);
            s.visuals.extreme_bg_color = FIELD;
            s.visuals.override_text_color = Some(TEXT);
            s.visuals.selection.bg_fill = LINE;
            s.visuals.selection.stroke = Stroke::new(1.0, TEXT);
            let w = &mut s.visuals.widgets;
            for (w, fill) in [(&mut w.inactive, RAISED), (&mut w.hovered, HOVER), (&mut w.active, FIELD), (&mut w.open, HOVER)] {
                w.corner_radius = CornerRadius::same(3);
                w.expansion = 0.0;
                w.weak_bg_fill = fill;
                w.bg_fill = fill;
                w.bg_stroke = Stroke::new(1.0, LINE);
                w.fg_stroke = Stroke::new(1.5, TEXT);
            }
            for (_, id) in s.text_styles.iter_mut() { id.size = 15.0; }
            s.spacing.button_padding = vec2(14.0, 6.0);
            s.spacing.item_spacing = vec2(10.0, 8.0);
            s.spacing.interact_size.y = 30.0;
            s.spacing.icon_width = 18.0;
            s.spacing.icon_width_inner = 10.0;
        });
        let (mut dirs, mut recent) = (Vec::new(), HashMap::new());
        for l in std::fs::read_to_string(list_file()).unwrap_or_default().lines() {
            if let Some(d) = l.strip_prefix("folder ") { dirs.push(PathBuf::from(d)); }
            if let Some((t, p)) = l.strip_prefix("played ").and_then(|r| r.split_once(' ')) { recent.insert(PathBuf::from(p), t.parse().unwrap_or(0)); }
        }
        if dirs.is_empty() {
            if let Some(d) = std::env::current_exe().ok().and_then(|e| e.parent().map(|p| p.join("tables"))).filter(|d| d.is_dir()) { dirs.push(d); }
        }
        let l = image::load_from_memory(include_bytes!("../logo/epx-logo.png")).unwrap().thumbnail(920, 920).to_rgba8();
        let logo = cc.egui_ctx.load_texture("logo", egui::ColorImage::from_rgba_unmultiplied([l.width() as usize, l.height() as usize], &l), egui::TextureOptions::LINEAR);
        let mut a = Self { dirs, recent, tables: vec![], loading: None, logo, search: String::new(), chosen: None, follow: false, folders: false, settings: Settings::load(), game: None, message: None };
        a.scan(&cc.egui_ctx);
        a.receive(open, &cc.egui_ctx);
        a
    }

    fn save(&mut self) {
        let mut t: String = self.dirs.iter().map(|d| format!("folder {}\n", d.display())).collect();
        for (p, w) in &self.recent { t += &format!("played {w} {}\n", p.display()); }
        let r = std::fs::create_dir_all(settings::folder()).and_then(|_| std::fs::write(list_file(), t));
        if let Err(e) = r { self.message = Some(format!("{} {e}", tr("Could not save the table list:", "Impossible d'enregistrer la liste des tables :"))); }
    }

    /// Reads every table on another thread: the window stays fluid with hundreds of them.
    fn scan(&mut self, ctx: &egui::Context) {
        let (tx, rx) = channel();
        let (dirs, extra, ctx) = (self.dirs.clone(), self.recent.keys().filter(|p| p.is_file()).cloned().collect::<Vec<_>>(), ctx.clone());
        self.tables.clear();
        self.loading = Some(rx);
        std::thread::spawn(move || {
            let mut found = extra;
            for d in dirs { tables::find(&d, 4, &mut found); }
            found.sort();
            found.dedup();
            for p in found {
                if tx.send(tables::read(&p)).is_err() { return; }
                ctx.request_repaint();
            }
        });
    }

    /// Dropped or chosen: a folder joins the library, a table is played at once.
    fn receive(&mut self, list: Vec<PathBuf>, ctx: &egui::Context) {
        let mut again = false;
        for p in list {
            let p = p.canonicalize().map(clean).unwrap_or(p);
            if p.is_dir() {
                if !self.dirs.contains(&p) { self.dirs.push(p); }
                again = true;
            } else if tables::is_table(&p) {
                self.add(tables::read(&p));
                self.play(&p);
                break;
            } else {
                self.message = Some(tr("EPX plays .vpx tables. This file is something else.", "EPX lit les tables .vpx. Ce fichier est autre chose.").into());
            }
        }
        if again {
            self.save();
            self.scan(ctx);
        }
    }

    fn add(&mut self, new: Table) {
        if !self.tables.iter().any(|t| t.path == new.path) {
            self.tables.push(new);
            // Two tables with the same inner name (often an untouched template): the file names tell them apart
            let n = self.tables.last().unwrap().name.clone();
            if self.tables.iter().filter(|t| t.inner == n || t.name == n).count() > 1 {
                for t in self.tables.iter_mut().filter(|t| t.inner == n || t.name == n) {
                    t.inner = n.clone();
                    t.name = t.path.file_stem().unwrap_or_default().to_string_lossy().to_string();
                }
            }
        }
        self.tables.sort_by_cached_key(|t| t.name.to_lowercase());
    }

    fn play(&mut self, p: &Path) {
        if self.game.is_some() { return; }
        let Some(e) = engine() else {
            self.message = Some(tr("The game engine is missing. Unzip the whole EPX folder, then start it again.", "Le moteur du jeu est introuvable. Décompresse tout le dossier d'EPX, puis relance-le.").into());
            return;
        };
        let name = self.tables.iter().find(|t| t.path == p).map_or_else(|| p.display().to_string(), |t| t.name.clone());
        let log = std::fs::create_dir_all(settings::folder()).ok().and_then(|_| std::fs::File::create(settings::folder().join("last-game.log")).ok());
        let mut c = std::process::Command::new(&e);
        c.arg("-Play").arg(p).current_dir(e.parent().unwrap_or(Path::new(".")));
        if let Some((a, b)) = log.and_then(|l| l.try_clone().ok().map(|b| (l, b))) { c.stdout(a).stderr(b); }
        match c.spawn() {
            Ok(g) => {
                self.message = None;
                self.game = Some((g, Instant::now(), name));
                self.recent.insert(p.into(), std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs()));
                self.save();
            }
            Err(e) => self.message = Some(format!("{} {e}", tr("The engine did not start:", "Le moteur n'a pas démarré :"))),
        }
    }

    fn shown(&self) -> Vec<usize> {
        let words: Vec<String> = self.search.to_lowercase().split_whitespace().map(str::to_string).collect();
        let mut v: Vec<usize> = (0..self.tables.len()).filter(|&i| {
            let t = &self.tables[i];
            let s = format!("{} {} {}", t.name, t.author, t.path.file_stem().unwrap_or_default().to_string_lossy()).to_lowercase();
            words.iter().all(|w| s.contains(w))
        }).collect();
        v.sort_by_key(|&i| std::cmp::Reverse(self.recent.get(&self.tables[i].path).copied().unwrap_or(0)));
        v
    }

    fn library(&mut self, ui: &mut egui::Ui) {
        ui.add_sized([ui.available_width(), 32.0], egui::TextEdit::singleline(&mut self.search).hint_text(tr("Search", "Chercher")).margin(vec2(8.0, 7.0)));
        let ctx = ui.ctx().clone();
        let list = self.shown();
        let now = list.iter().position(|&i| Some(&self.tables[i].path) == self.chosen.as_ref());
        let mut go = false;
        if self.game.is_none() && !list.is_empty() {
            let n = ctx.input(|i| {
                go = i.key_pressed(Key::Enter);
                if i.key_pressed(Key::ArrowDown) { Some(now.map_or(0, |n| (n + 1).min(list.len() - 1))) }
                else if i.key_pressed(Key::ArrowUp) { Some(now.unwrap_or(0).saturating_sub(1)) }
                else { None }
            });
            if let Some(n) = n {
                self.chosen = Some(self.tables[list[n]].path.clone());
                self.follow = true;
            } else if now.is_none() {
                self.chosen = Some(self.tables[list[0]].path.clone());
            }
        }
        let field = Rect::from_min_size(ui.cursor().min, ui.available_size() - vec2(0.0, 52.0));
        ui.painter().rect(field, 3.0, FIELD, Stroke::new(1.0, LINE), StrokeKind::Inside);
        if self.tables.is_empty() && self.loading.is_none() {
            let p = ui.painter();
            p.text(field.center() - vec2(0.0, 12.0), Align2::CENTER_CENTER, tr("Drop a table here", "Dépose une table ici"), FontId::proportional(22.0), TEXT);
            p.text(field.center() + vec2(0.0, 18.0), Align2::CENTER_CENTER, tr(".vpx file or folder", "Fichier .vpx ou dossier"), FontId::proportional(15.0), DIM);
        } else if list.is_empty() && self.loading.is_none() {
            ui.painter().text(field.center(), Align2::CENTER_CENTER, tr("No table found", "Aucune table trouvée"), FontId::proportional(15.0), DIM);
        }
        ui.scope_builder(egui::UiBuilder::new().max_rect(field.shrink(2.0)), |ui| {
            ui.spacing_mut().item_spacing.y = 0.0;
            egui::ScrollArea::vertical().auto_shrink([false, false]).show(ui, |ui| {
                for &i in &list {
                    let t = &self.tables[i];
                    let (r, resp) = ui.allocate_exact_size(vec2(ui.available_width(), 30.0), Sense::click());
                    let on = Some(&t.path) == self.chosen.as_ref();
                    if on && self.follow { ui.scroll_to_rect(r, None); }
                    if !ui.is_rect_visible(r) { continue; }
                    resp.widget_info(|| egui::WidgetInfo::labeled(egui::Role::Button, true, &t.name));
                    let p = ui.painter();
                    if on { p.rect_filled(r, 2.0, LINE); } else if resp.hovered() { p.rect_filled(r, 2.0, BG); }
                    let mut j = egui::text::LayoutJob::single_section(t.name.clone(), egui::TextFormat::simple(FontId::proportional(15.0), TEXT));
                    j.wrap = egui::text::TextWrapping::truncate_at_width(r.width() - 20.0);
                    let g = ui.fonts_mut(|f| f.layout_job(j));
                    p.galley(pos2(r.min.x + 10.0, r.center().y - g.size().y * 0.5), g, TEXT);
                    let (click, twice) = (resp.clicked(), resp.double_clicked());
                    resp.on_hover_text(if t.author.is_empty() { t.path.display().to_string() } else { format!("{}\n{}", t.author, t.path.display()) });
                    if click { self.chosen = Some(t.path.clone()); }
                    go |= twice;
                }
                self.follow = false;
            });
        });
        ui.advance_cursor_after_rect(field);
        ui.add_space(2.0);
        ui.horizontal(|ui| {
            if ui.add_sized([130.0, 38.0], egui::Button::new(tr("Folders...", "Dossiers..."))).clicked() { self.folders = true; }
            let ready = self.chosen.is_some() && !list.is_empty() && self.game.is_none();
            let b = egui::Button::new(egui::RichText::new(tr("Play", "Jouer")).size(17.0).color(FIELD)).fill(TEXT);
            go |= ui.add_enabled_ui(ready, |ui| ui.add_sized([ui.available_width(), 38.0], b)).inner.clicked();
        });
        if let Some(p) = self.chosen.clone().filter(|_| go) { self.play(&p); }
    }

    fn folder_list(&mut self, ctx: &egui::Context) {
        let (mut open, mut gone, mut add) = (self.folders, None, false);
        egui::Window::new(tr("Table folders", "Dossiers de tables")).open(&mut open).collapsible(false).resizable(false).anchor(Align2::CENTER_CENTER, vec2(0.0, 0.0)).show(ctx, |ui| {
            ui.set_min_width(460.0);
            if self.dirs.is_empty() { ui.label(egui::RichText::new(tr("No folder yet.", "Aucun dossier pour l'instant.")).color(DIM)); }
            for (i, d) in self.dirs.iter().enumerate() {
                ui.horizontal(|ui| {
                    if ui.button(tr("Remove", "Retirer")).on_hover_text(tr("Your files stay on the disk", "Tes fichiers restent sur le disque")).clicked() { gone = Some(i); }
                    ui.label(d.display().to_string());
                });
            }
            ui.add_space(6.0);
            add = ui.button(tr("Add a folder...", "Ajouter un dossier...")).clicked();
        });
        self.folders = open;
        if let Some(i) = gone {
            let d = self.dirs.remove(i);
            self.recent.retain(|p, _| !p.starts_with(&d));
            self.save();
            self.scan(ctx);
        }
        if add { self.pick(ctx); }
    }

    fn pick(&mut self, ctx: &egui::Context) {
        if let Some(d) = rfd::FileDialog::new().set_title(tr("Folder with your tables", "Dossier de tes tables")).pick_folder() { self.receive(vec![d], ctx); }
    }

    fn change(&mut self, key: &str, v: String) {
        if let Err(e) = self.settings.set(key, &v) { self.message = Some(format!("{} {e}", tr("Could not save this setting:", "Impossible d'enregistrer ce réglage :"))); }
    }

    fn options(&mut self, ui: &mut egui::Ui) {
        egui::ScrollArea::vertical().auto_shrink([false, false]).show(ui, |ui| {
            group(ui, tr("Picture", "Image"), |ui| {
                let now = self.settings.get("Performance").unwrap_or("0".into());
                for (v, t) in [("0", tr("Exact", "Exacte")), ("1", tr("Performance, for small graphics chips", "Performance, pour les petites cartes graphiques"))] {
                    if ui.radio(now == v, t).clicked() && now != v { self.change("Performance", v.into()); }
                }
                ui.add_space(4.0);
                self.combo(ui, "MaxFPS", "", tr("Images per second", "Images par seconde"), &[("", tr("Same as the screen", "Comme l'écran")), ("60", "60"), ("120", "120"), ("144", "144"), ("0", tr("No limit", "Sans limite"))]);
            });
            group(ui, tr("Screens", "Écrans"), |ui| {
                self.check(ui, "TableFullScreen", false, tr("Full screen", "Plein écran"));
                self.check(ui, "Cabinet", false, tr("Pinball cabinet (screen on its side)", "Borne de flipper (écran couché)"));
                self.check(ui, "LoadingScreen", true, tr("Loading screen", "Écran de démarrage"));
                ui.add_space(4.0);
                let w = [("0", tr("Off", "Non")), ("1", tr("Own window", "Dans sa fenêtre")), ("2", tr("Inside the table", "Dans la table"))];
                self.combo(ui, "Backglass", "0", tr("Backglass", "Fronton"), &w);
                self.combo(ui, "DMD", "0", tr("Score display", "Afficheur de score"), &w);
            });
            group(ui, tr("Sound", "Son"), |ui| {
                self.volume(ui, "MusicVolume", tr("Music", "Musique"));
                self.volume(ui, "SoundVolume", tr("Table", "Table"));
            });
            ui.label(egui::RichText::new(tr("In the game: F12 for all the settings, Esc to leave.", "Dans le jeu : F12 pour tous les réglages, Échap pour quitter.")).size(13.0).color(DIM));
        });
    }

    fn line(ui: &mut egui::Ui, name: &str, add: impl FnOnce(&mut egui::Ui)) {
        ui.horizontal(|ui| {
            ui.allocate_ui_with_layout(vec2(150.0, 30.0), egui::Layout::left_to_right(egui::Align::Center), |ui| {
                ui.set_width(150.0);
                ui.label(name);
            });
            add(ui);
        });
    }
    fn check(&mut self, ui: &mut egui::Ui, key: &str, default: bool, name: &str) {
        let mut on = self.settings.get(key).map_or(default, |v| v != "0");
        if ui.checkbox(&mut on, name).changed() { self.change(key, if on { "1" } else { "0" }.into()); }
    }
    fn combo(&mut self, ui: &mut egui::Ui, key: &str, default: &str, name: &str, list: &[(&str, &str)]) {
        let now = self.settings.get(key).unwrap_or(default.into());
        let shown = list.iter().find(|(v, _)| *v == now).map_or(now.as_str(), |(_, t)| *t).to_string();
        let mut new = None;
        Self::line(ui, name, |ui| {
            egui::ComboBox::from_id_salt(key).width(ui.available_width() - 4.0).selected_text(shown).show_ui(ui, |ui| {
                for (v, t) in list {
                    if ui.selectable_label(*v == now, *t).clicked() && *v != now { new = Some(v.to_string()); }
                }
            });
        });
        if let Some(v) = new { self.change(key, v); }
    }
    fn volume(&mut self, ui: &mut egui::Ui, key: &'static str, name: &str) {
        let id = egui::Id::unique(key);
        let mut v = ui.data(|d| d.get_temp::<f32>(id)).unwrap_or_else(|| self.settings.num(key, 100.0));
        let mut done = false;
        Self::line(ui, name, |ui| {
            ui.spacing_mut().slider_width = ui.available_width() - 80.0;
            let r = ui.add(egui::Slider::new(&mut v, 0.0..=100.0).step_by(1.0).fixed_decimals(0).trailing_fill(true));
            if r.changed() { ui.data_mut(|d| d.insert_temp(id, v)); }
            done = r.drag_stopped() || r.lost_focus() || (r.changed() && !r.dragged());
        });
        if done {
            ui.data_mut(|d| d.remove::<f32>(id));
            self.change(key, format!("{v:.0}"));
        }
    }
}

/// Windows writes canonical paths with a \\?\ prefix that old programs do not read.
fn clean(p: PathBuf) -> PathBuf {
    match p.to_str().and_then(|s| s.strip_prefix(r"\\?\")) {
        Some(s) if !s.starts_with("UNC") => s.into(),
        Some(s) => format!(r"\\{}", s.trim_start_matches(r"UNC\")).into(),
        None => p,
    }
}

impl eframe::App for App {
    fn clear_color(&self, _: &egui::Visuals) -> [f32; 4] { BG.to_normalized_gamma_f32() }

    fn ui(&mut self, ui: &mut egui::Ui, _: &mut eframe::Frame) {
        let ctx = ui.ctx().clone();
        let mut got = Vec::new();
        if let Some(rx) = &self.loading {
            loop {
                match rx.try_recv() {
                    Ok(l) => got.push(l),
                    Err(std::sync::mpsc::TryRecvError::Empty) => break,
                    Err(_) => { self.loading = None; break; }
                }
            }
        }
        for l in got { self.add(l); }

        if let Some((g, since, name)) = &mut self.game {
            match g.try_wait() {
                Ok(None) => ctx.request_repaint_after(Duration::from_millis(250)),
                r => {
                    // A game that ends at once never really started
                    if since.elapsed() < Duration::from_secs(4) || !matches!(&r, Ok(Some(s)) if s.success()) && since.elapsed() < Duration::from_secs(20) {
                        self.message = Some(format!("{} {name}. {} {}", tr("Could not play", "Impossible de lancer"), tr("The reason is in", "La raison est dans"), settings::folder().join("last-game.log").display()));
                    }
                    self.game = None;
                    self.settings = Settings::load();
                    ctx.send_viewport_cmd(egui::ViewportCommand::Focus);
                }
            }
        }
        let drop: Vec<PathBuf> = ctx.input(|i| i.raw.dropped_files.iter().map(|f| f.path().to_path_buf()).collect());
        if !drop.is_empty() { self.receive(drop, &ctx); }

        egui::Frame::new().fill(BG).inner_margin(egui::Margin::symmetric(24, 20)).show(ui, |ui| {
            ui.set_min_size(ui.available_size());
            ui.horizontal(|ui| {
                let s = self.logo.resolution_vec2();
                let (r, _) = ui.allocate_exact_size(vec2(300.0, 300.0 * s.y / s.x), Sense::hover());
                ui.painter().image(self.logo.id(), r, Rect::from_min_max(pos2(0.0, 0.0), pos2(1.0, 1.0)), Color32::WHITE);
            });
            ui.add_space(12.0);
            if let Some(m) = self.message.clone() {
                ui.horizontal_wrapped(|ui| {
                    if ui.button("OK").clicked() { self.message = None; }
                    ui.label(m);
                });
            }
            let (all, right) = (ui.available_rect_before_wrap(), 400.0);
            let l = Rect::from_min_max(all.min, pos2(all.max.x - right - 24.0, all.max.y));
            ui.scope_builder(egui::UiBuilder::new().max_rect(l), |ui| self.library(ui));
            ui.scope_builder(egui::UiBuilder::new().max_rect(Rect::from_min_max(pos2(l.max.x + 24.0, all.min.y - 9.0), all.max)), |ui| self.options(ui));
        });
        if self.folders { self.folder_list(&ctx); }

        // EPX_SHOT=file.png: takes a picture of this window, then leaves (used for the documentation)
        if let Some(f) = std::env::var_os("EPX_SHOT") {
            ctx.request_repaint();
            if ctx.cumulative_frame_nr() == 90 {
                ctx.send_viewport_cmd(egui::ViewportCommand::Screenshot(egui::ScreenshotCallback::new(move |i| {
                    let _ = image::save_buffer(&f, i.as_raw(), i.width() as u32, i.height() as u32, image::ColorType::Rgba8);
                    std::process::exit(0);
                })));
            }
        }
        let all = ctx.content_rect();
        let cover = |a: &str, b: &str| {
            let p = ctx.layer_painter(egui::LayerId::new(egui::Order::Foreground, egui::Id::unique("cover")));
            p.rect_filled(all, 0.0, Color32::from_black_alpha(215));
            p.text(all.center() - vec2(0.0, 16.0), Align2::CENTER_CENTER, a, FontId::proportional(28.0), TEXT);
            p.text(all.center() + vec2(0.0, 26.0), Align2::CENTER_CENTER, b, FontId::proportional(15.0), DIM);
        };
        if let Some((_, _, n)) = &self.game {
            cover(n, tr("Playing. Press Esc in the game to leave.", "Partie en cours. Échap dans le jeu pour quitter."));
        } else if ctx.input(|i| !i.raw.hovered_files.is_empty()) {
            cover(tr("Drop to play", "Lâche pour jouer"), tr("A table plays at once, a folder joins your library", "Une table se lance, un dossier rejoint ta liste"));
        }
    }
}

fn main() -> eframe::Result {
    let icon = image::load_from_memory(include_bytes!("../logo/epx-256.png")).ok().map(|i| {
        let i = i.to_rgba8();
        egui::IconData { width: i.width(), height: i.height(), rgba: i.into_raw() }
    });
    let mut v = egui::ViewportBuilder::default().with_title("Enhanced Pinball X").with_app_id("epx").with_inner_size([1040.0, 700.0]).with_min_inner_size([820.0, 520.0]);
    if let Some(i) = icon { v = v.with_icon(i); }
    let open: Vec<PathBuf> = std::env::args_os().skip(1).map(PathBuf::from).collect();
    eframe::run_native("epx", eframe::NativeOptions { viewport: v, ..Default::default() }, Box::new(|cc| Ok(Box::new(App::new(cc, open)))))
}
