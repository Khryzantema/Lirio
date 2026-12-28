use crate::i18n::{
    load_all_timezones, matches_query, ordered_keymaps, ordered_timezones, KeymapDef,
    CUTEFISH_LANGUAGES,
};
use crate::install::{list_disks, run_install, DiskInfo, InstallConfig, InstallEvent};
use crate::tr::Translator;
use crossterm::event::{KeyCode, KeyModifiers};
use ratatui::layout::Rect;
use std::collections::{HashSet, VecDeque};
use std::fs;
use std::process::Command;
use std::sync::mpsc::{self, Receiver};
use std::thread;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Screen {
    Welcome,
    Disk,
    Account,
    Confirm,
    Installing,
    Done,
    Error,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum AccountField {
    FullName,
    Username,
    Password,
    PasswordConfirm,
    Hostname,
    TzSearch,
    KmSearch,
}

impl AccountField {
    pub fn next(self) -> Self {
        match self {
            Self::FullName => Self::Username,
            Self::Username => Self::Password,
            Self::Password => Self::PasswordConfirm,
            Self::PasswordConfirm => Self::Hostname,
            Self::Hostname => Self::TzSearch,
            Self::TzSearch => Self::KmSearch,
            Self::KmSearch => Self::FullName,
        }
    }

    pub fn prev(self) -> Self {
        match self {
            Self::FullName => Self::KmSearch,
            Self::Username => Self::FullName,
            Self::Password => Self::Username,
            Self::PasswordConfirm => Self::Password,
            Self::Hostname => Self::PasswordConfirm,
            Self::TzSearch => Self::Hostname,
            Self::KmSearch => Self::TzSearch,
        }
    }
}

#[derive(Debug, Clone)]
pub enum HitAction {
    Quit,
    Back,
    Next,
    RefreshDisks,
    SelectLang(usize),
    SelectDisk(usize),
    FocusField(AccountField),
    SelectTimezone(String),
    SelectKeymap(String),
    StartInstall,
    Reboot,
}

#[derive(Debug, Clone, Copy)]
pub enum ScrollZone {
    Lang,
    Tz,
    Km,
}

pub struct App {
    pub screen: Screen,
    pub should_quit: bool,
    pub tr: Translator,

    // Step 1: Language (MUST be manually selected to enable Continue)
    pub lang_search: String,
    pub lang_scroll: usize,
    pub lang_viewport: usize,
    pub selected_lang: Option<usize>,
    pub filtered_langs: Vec<usize>,

    // Step 2: Disk (MUST be manually selected to enable Continue)
    pub disks: Vec<DiskInfo>,
    pub selected_disk: Option<usize>,

    // Step 3: Account + Timezone + Keyboard
    pub full_name: String,
    pub username: String,
    pub username_edited: bool,
    pub password: String,
    pub password_confirm: String,
    pub hostname: String,
    pub active_field: AccountField,
    pub form_error: Option<String>,
    system_names: HashSet<String>,

    all_timezones: Vec<String>,
    pub tz_ordered: Vec<(String, bool)>,
    pub tz_search: String,
    pub tz_scroll: usize,
    pub tz_viewport: usize,
    pub selected_tz: String,
    pub filtered_tzs: Vec<usize>,

    pub km_ordered: Vec<(KeymapDef, bool)>,
    pub km_search: String,
    pub km_scroll: usize,
    pub km_viewport: usize,
    pub selected_km_xkb: String,
    pub filtered_kms: Vec<usize>,

    // Install progress
    pub install_rx: Option<Receiver<InstallEvent>>,
    pub current_step: usize,
    pub progress: u16,
    pub progress_detail: String,
    pub logs: VecDeque<String>,
    pub error_message: String,

    // Interactive regions rebuilt every frame
    pub hitboxes: Vec<(Rect, HitAction)>,
    pub scroll_zones: Vec<(Rect, ScrollZone)>,
}

fn load_system_names() -> HashSet<String> {
    let mut names = HashSet::new();
    for path in [
        "/System/Defaults/Config/passwd",
        "/System/Defaults/Config/group",
    ] {
        if let Ok(content) = fs::read_to_string(path) {
            for line in content.lines() {
                let name = line.split(':').next().unwrap_or("").trim();
                if !name.is_empty() && name != "guest" {
                    names.insert(name.to_string());
                }
            }
        }
    }
    names
}

impl App {
    pub fn new() -> Self {
        let disks = list_disks();
        let all_timezones = load_all_timezones();
        let default_lang = &CUTEFISH_LANGUAGES[0];
        let tz_ordered = ordered_timezones(&all_timezones, default_lang);
        let selected_tz = tz_ordered
            .first()
            .map(|(z, _)| z.clone())
            .unwrap_or_else(|| "UTC".to_string());
        let km_ordered = ordered_keymaps(default_lang);
        let selected_km_xkb = km_ordered
            .first()
            .map(|(k, _)| k.xkb.clone())
            .unwrap_or_else(|| "us".to_string());

        let mut app = Self {
            screen: Screen::Welcome,
            should_quit: false,
            tr: Translator::new("en_US.UTF-8"),
            lang_search: String::new(),
            lang_scroll: 0,
            lang_viewport: 8,
            selected_lang: None,
            filtered_langs: Vec::new(),
            disks,
            selected_disk: None,
            full_name: String::new(),
            username: String::new(),
            username_edited: false,
            password: String::new(),
            password_confirm: String::new(),
            hostname: "lirio".to_string(),
            active_field: AccountField::FullName,
            form_error: None,
            system_names: load_system_names(),
            all_timezones,
            tz_ordered,
            tz_search: String::new(),
            tz_scroll: 0,
            tz_viewport: 5,
            selected_tz,
            filtered_tzs: Vec::new(),
            km_ordered,
            km_search: String::new(),
            km_scroll: 0,
            km_viewport: 4,
            selected_km_xkb,
            filtered_kms: Vec::new(),
            install_rx: None,
            current_step: 0,
            progress: 0,
            progress_detail: String::new(),
            logs: VecDeque::new(),
            error_message: String::new(),
            hitboxes: Vec::new(),
            scroll_zones: Vec::new(),
        };
        app.update_filtered_langs();
        app.update_filtered_tzs();
        app.update_filtered_kms();
        app
    }

    fn update_filtered_langs(&mut self) {
        self.filtered_langs = CUTEFISH_LANGUAGES
            .iter()
            .enumerate()
            .filter(|(_, l)| {
                let hay = format!("{} {} {}", l.native_name, l.english_name, l.locale);
                matches_query(&hay, &self.lang_search)
            })
            .map(|(i, _)| i)
            .collect();
    }

    fn update_filtered_tzs(&mut self) {
        self.filtered_tzs = self
            .tz_ordered
            .iter()
            .enumerate()
            .filter(|(_, (tz, _))| matches_query(tz, &self.tz_search))
            .map(|(i, _)| i)
            .collect();
    }

    fn update_filtered_kms(&mut self) {
        self.filtered_kms = self
            .km_ordered
            .iter()
            .enumerate()
            .filter(|(_, (km, _))| {
                let hay = format!("{} {} {}", km.xkb, km.vconsole, km.label);
                matches_query(&hay, &self.km_search)
            })
            .map(|(i, _)| i)
            .collect();
    }

    fn apply_language_selection(&mut self, idx: usize) {
        if idx >= CUTEFISH_LANGUAGES.len() {
            return;
        }
        self.selected_lang = Some(idx);
        let lang = &CUTEFISH_LANGUAGES[idx];
        self.tr.set_locale(lang.locale);
        self.tz_ordered = ordered_timezones(&self.all_timezones, lang);
        self.tz_scroll = 0;
        self.tz_search.clear();
        if let Some((first_tz, _)) = self.tz_ordered.first() {
            self.selected_tz = first_tz.clone();
        }
        self.km_ordered = ordered_keymaps(lang);
        self.km_scroll = 0;
        self.km_search.clear();
        if let Some((first_km, _)) = self.km_ordered.first() {
            self.selected_km_xkb = first_km.xkb.clone();
        }
        self.update_filtered_tzs();
        self.update_filtered_kms();
    }

    pub fn selected_keymap(&self) -> KeymapDef {
        self.km_ordered
            .iter()
            .find(|(k, _)| k.xkb == self.selected_km_xkb)
            .map(|(k, _)| k.clone())
            .unwrap_or(KeymapDef {
                xkb: "us".into(),
                vconsole: "us".into(),
                label: "English (US)".into(),
            })
    }

    fn refresh_disks(&mut self) {
        let prev_path = self
            .selected_disk
            .and_then(|i| self.disks.get(i))
            .map(|d| d.path.clone());
        self.disks = list_disks();
        self.selected_disk = prev_path.and_then(|p| self.disks.iter().position(|d| d.path == p));
    }

    fn validate_account(&mut self) -> bool {
        let user = self.username.trim();
        if user.is_empty() {
            self.form_error = Some(self.tr.t("err_user_empty").to_string());
            return false;
        }
        if !user
            .chars()
            .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == '_' || c == '-')
            || !user.chars().next().unwrap().is_ascii_lowercase()
        {
            self.form_error = Some(self.tr.t("err_user_invalid").to_string());
            return false;
        }
        if matches!(user, "root" | "guest" | "bin" | "daemon" | "flatpak")
            || self.system_names.contains(user)
        {
            self.form_error = Some(self.tr.tf("err_user_reserved", "{user}", user));
            return false;
        }
        if self.password.chars().count() < 3 {
            self.form_error = Some(self.tr.t("err_pass_short").to_string());
            return false;
        }
        if self.password != self.password_confirm {
            self.form_error = Some(self.tr.t("err_pass_mismatch").to_string());
            return false;
        }
        let host = self.hostname.trim();
        if host.is_empty()
            || host.len() > 63
            || host.starts_with('-')
            || host.ends_with('-')
            || !host
                .chars()
                .all(|c| c.is_ascii_alphanumeric() || c == '-')
        {
            self.form_error = Some(self.tr.t("err_host_invalid").to_string());
            return false;
        }
        self.form_error = None;
        true
    }

    fn start_install(&mut self) {
        let Some(disk_idx) = self.selected_disk else {
            return;
        };
        let Some(disk) = self.disks.get(disk_idx).cloned() else {
            return;
        };
        let lang_idx = self.selected_lang.unwrap_or(0);
        let lang = &CUTEFISH_LANGUAGES[lang_idx];
        let km = self.selected_keymap();

        let full_name = if self.full_name.trim().is_empty() {
            self.username.trim().to_string()
        } else {
            self.full_name.trim().to_string()
        };
        let cfg = InstallConfig {
            disk,
            locale: lang.locale.to_string(),
            full_name,
            username: self.username.trim().to_string(),
            password: self.password.clone(),
            hostname: self.hostname.trim().to_string(),
            timezone: self.selected_tz.clone(),
            keymap: km.vconsole,
            xkb_layout: km.xkb,
        };

        let (tx, rx) = mpsc::channel();
        self.install_rx = Some(rx);
        self.current_step = 0;
        self.progress = 0;
        self.progress_detail = self.tr.t("installing_starting").to_string();
        self.logs.clear();
        self.screen = Screen::Installing;

        thread::spawn(move || {
            run_install(cfg, tx);
        });
    }

    pub fn step_label(&self, idx: usize) -> &str {
        match idx {
            0 => self.tr.t("inst_step_0"),
            1 => self.tr.t("inst_step_1"),
            2 => self.tr.t("inst_step_2"),
            3 => self.tr.t("inst_step_3"),
            4 => self.tr.t("inst_step_4"),
            _ => self.tr.t("inst_step_5"),
        }
    }

    pub fn poll_install(&mut self) {
        let mut events = Vec::new();
        let mut disconnected = false;
        if let Some(rx) = &self.install_rx {
            loop {
                match rx.try_recv() {
                    Ok(ev) => events.push(ev),
                    Err(mpsc::TryRecvError::Empty) => break,
                    Err(mpsc::TryRecvError::Disconnected) => {
                        disconnected = true;
                        break;
                    }
                }
            }
        }
        for ev in events {
            match ev {
                InstallEvent::Step { index, progress } => {
                    self.current_step = index;
                    self.progress = progress;
                    let localized = self.step_label(index).to_string();
                    self.progress_detail = localized.clone();
                    self.logs.push_back(format!("==> {}", localized));
                    if self.logs.len() > 200 {
                        self.logs.pop_front();
                    }
                }
                InstallEvent::Progress { progress, detail } => {
                    self.progress = progress;
                    self.progress_detail = detail;
                }
                InstallEvent::Log(line) => {
                    self.logs.push_back(line);
                    if self.logs.len() > 200 {
                        self.logs.pop_front();
                    }
                }
                InstallEvent::Done => {
                    self.password.clear();
                    self.password_confirm.clear();
                    self.progress = 100;
                    self.screen = Screen::Done;
                    self.install_rx = None;
                    break;
                }
                InstallEvent::Error(err) => {
                    self.error_message = err;
                    self.screen = Screen::Error;
                    self.install_rx = None;
                    break;
                }
            }
        }
        if disconnected && self.install_rx.is_some() {
            self.error_message = "Installation worker thread terminated unexpectedly.".to_string();
            self.screen = Screen::Error;
            self.install_rx = None;
        }
    }

    fn handle_action(&mut self, action: HitAction) {
        match action {
            HitAction::Quit => {
                if self.screen != Screen::Installing {
                    self.should_quit = true;
                }
            }
            HitAction::Back => match self.screen {
                Screen::Disk => self.screen = Screen::Welcome,
                Screen::Account => self.screen = Screen::Disk,
                Screen::Confirm => self.screen = Screen::Account,
                Screen::Error => self.screen = Screen::Confirm,
                _ => {}
            },
            HitAction::Next => match self.screen {
                Screen::Welcome => {
                    if self.selected_lang.is_some() {
                        self.refresh_disks();
                        self.screen = Screen::Disk;
                    }
                }
                Screen::Disk => {
                    if self.selected_disk.is_some() {
                        self.screen = Screen::Account;
                    }
                }
                Screen::Account => {
                    if self.validate_account() {
                        self.screen = Screen::Confirm;
                    }
                }
                _ => {}
            },
            HitAction::RefreshDisks => self.refresh_disks(),
            HitAction::SelectLang(idx) => {
                self.apply_language_selection(idx);
            }
            HitAction::SelectDisk(idx) => {
                if idx < self.disks.len() {
                    self.selected_disk = Some(idx);
                }
            }
            HitAction::FocusField(f) => {
                self.active_field = f;
            }
            HitAction::SelectTimezone(tz) => {
                self.selected_tz = tz;
            }
            HitAction::SelectKeymap(xkb) => {
                self.selected_km_xkb = xkb;
            }
            HitAction::StartInstall => {
                self.start_install();
            }
            HitAction::Reboot => {
                let _ = Command::new("systemctl").arg("reboot").status();
                self.should_quit = true;
            }
        }
    }

    pub fn handle_key(&mut self, code: KeyCode, mods: KeyModifiers) {
        if code == KeyCode::Char('c') && mods.contains(KeyModifiers::CONTROL) {
            if self.screen != Screen::Installing {
                self.should_quit = true;
            }
            return;
        }

        match self.screen {
            Screen::Welcome => match code {
                KeyCode::Esc => self.handle_action(HitAction::Quit),
                KeyCode::Enter => {
                    if self.selected_lang.is_some() {
                        self.handle_action(HitAction::Next);
                    } else if let Some(&first) = self.filtered_langs.first() {
                        self.apply_language_selection(first);
                    }
                }
                KeyCode::Up => {
                    if !self.filtered_langs.is_empty() {
                        let cur_pos = self
                            .selected_lang
                            .and_then(|sel| self.filtered_langs.iter().position(|&i| i == sel));
                        let new_pos = match cur_pos {
                            Some(p) if p > 0 => p - 1,
                            _ => 0,
                        };
                        let lang_idx = self.filtered_langs[new_pos];
                        self.apply_language_selection(lang_idx);
                        if new_pos < self.lang_scroll {
                            self.lang_scroll = new_pos;
                        }
                    }
                }
                KeyCode::Down => {
                    if !self.filtered_langs.is_empty() {
                        let cur_pos = self
                            .selected_lang
                            .and_then(|sel| self.filtered_langs.iter().position(|&i| i == sel));
                        let new_pos = match cur_pos {
                            Some(p) if p + 1 < self.filtered_langs.len() => p + 1,
                            Some(p) => p,
                            None => 0,
                        };
                        let lang_idx = self.filtered_langs[new_pos];
                        self.apply_language_selection(lang_idx);
                        let vis = self.lang_viewport.max(1);
                        if new_pos >= self.lang_scroll + vis {
                            self.lang_scroll = (new_pos + 1).saturating_sub(vis);
                        }
                    }
                }
                KeyCode::Backspace => {
                    self.lang_search.pop();
                    self.lang_scroll = 0;
                    self.update_filtered_langs();
                }
                KeyCode::Char(c) => {
                    if self.lang_search.chars().count() < 40 {
                        self.lang_search.push(c);
                        self.lang_scroll = 0;
                        self.update_filtered_langs();
                    }
                }
                _ => {}
            },
            Screen::Disk => match code {
                KeyCode::Up | KeyCode::Char('k') => {
                    if !self.disks.is_empty() {
                        let next = match self.selected_disk {
                            Some(i) if i > 0 => i - 1,
                            _ => 0,
                        };
                        self.selected_disk = Some(next);
                    }
                }
                KeyCode::Down | KeyCode::Char('j') => {
                    if !self.disks.is_empty() {
                        let next = match self.selected_disk {
                            Some(i) if i + 1 < self.disks.len() => i + 1,
                            Some(i) => i,
                            None => 0,
                        };
                        self.selected_disk = Some(next);
                    }
                }
                KeyCode::Char('r') => self.refresh_disks(),
                KeyCode::Enter => {
                    if self.selected_disk.is_some() {
                        self.handle_action(HitAction::Next);
                    }
                }
                KeyCode::Esc => self.handle_action(HitAction::Back),
                _ => {}
            },
            Screen::Account => match code {
                KeyCode::Tab => {
                    self.active_field = self.active_field.next();
                }
                KeyCode::BackTab => {
                    self.active_field = self.active_field.prev();
                }
                KeyCode::Esc => self.handle_action(HitAction::Back),
                KeyCode::Up => match self.active_field {
                    AccountField::TzSearch => {
                        if let Some(pos) = self
                            .filtered_tzs
                            .iter()
                            .position(|&i| self.tz_ordered[i].0 == self.selected_tz)
                        {
                            if pos > 0 {
                                let idx = self.filtered_tzs[pos - 1];
                                self.selected_tz = self.tz_ordered[idx].0.clone();
                                if pos - 1 < self.tz_scroll {
                                    self.tz_scroll = pos - 1;
                                }
                            }
                        } else if let Some(&idx) = self.filtered_tzs.first() {
                            self.selected_tz = self.tz_ordered[idx].0.clone();
                        }
                    }
                    AccountField::KmSearch => {
                        if let Some(pos) = self
                            .filtered_kms
                            .iter()
                            .position(|&i| self.km_ordered[i].0.xkb == self.selected_km_xkb)
                        {
                            if pos > 0 {
                                let idx = self.filtered_kms[pos - 1];
                                self.selected_km_xkb = self.km_ordered[idx].0.xkb.clone();
                                if pos - 1 < self.km_scroll {
                                    self.km_scroll = pos - 1;
                                }
                            }
                        } else if let Some(&idx) = self.filtered_kms.first() {
                            self.selected_km_xkb = self.km_ordered[idx].0.xkb.clone();
                        }
                    }
                    _ => self.active_field = self.active_field.prev(),
                },
                KeyCode::Down => match self.active_field {
                    AccountField::TzSearch => {
                        if let Some(pos) = self
                            .filtered_tzs
                            .iter()
                            .position(|&i| self.tz_ordered[i].0 == self.selected_tz)
                        {
                            if pos + 1 < self.filtered_tzs.len() {
                                let idx = self.filtered_tzs[pos + 1];
                                self.selected_tz = self.tz_ordered[idx].0.clone();
                                let vis = self.tz_viewport.max(1);
                                if pos + 1 >= self.tz_scroll + vis {
                                    self.tz_scroll = (pos + 2).saturating_sub(vis);
                                }
                            }
                        } else if let Some(&idx) = self.filtered_tzs.first() {
                            self.selected_tz = self.tz_ordered[idx].0.clone();
                        }
                    }
                    AccountField::KmSearch => {
                        if let Some(pos) = self
                            .filtered_kms
                            .iter()
                            .position(|&i| self.km_ordered[i].0.xkb == self.selected_km_xkb)
                        {
                            if pos + 1 < self.filtered_kms.len() {
                                let idx = self.filtered_kms[pos + 1];
                                self.selected_km_xkb = self.km_ordered[idx].0.xkb.clone();
                                let vis = self.km_viewport.max(1);
                                if pos + 1 >= self.km_scroll + vis {
                                    self.km_scroll = (pos + 2).saturating_sub(vis);
                                }
                            }
                        } else if let Some(&idx) = self.filtered_kms.first() {
                            self.selected_km_xkb = self.km_ordered[idx].0.xkb.clone();
                        }
                    }
                    _ => self.active_field = self.active_field.next(),
                },
                KeyCode::Enter => match self.active_field {
                    AccountField::Hostname => self.handle_action(HitAction::Next),
                    AccountField::TzSearch => {
                        if let Some(&idx) = self.filtered_tzs.first() {
                            self.selected_tz = self.tz_ordered[idx].0.clone();
                        }
                    }
                    AccountField::KmSearch => {
                        if let Some(&idx) = self.filtered_kms.first() {
                            self.selected_km_xkb = self.km_ordered[idx].0.xkb.clone();
                        }
                    }
                    _ => self.active_field = self.active_field.next(),
                },
                KeyCode::Backspace => {
                    match self.active_field {
                        AccountField::FullName => {
                            self.full_name.pop();
                            if !self.username_edited {
                                self.username = sanitize_username(&self.full_name);
                            }
                        }
                        AccountField::Username => {
                            self.username_edited = true;
                            self.username.pop();
                        }
                        AccountField::Password => {
                            self.password.pop();
                        }
                        AccountField::PasswordConfirm => {
                            self.password_confirm.pop();
                        }
                        AccountField::Hostname => {
                            self.hostname.pop();
                        }
                        AccountField::TzSearch => {
                            self.tz_search.pop();
                            self.tz_scroll = 0;
                            self.update_filtered_tzs();
                        }
                        AccountField::KmSearch => {
                            self.km_search.pop();
                            self.km_scroll = 0;
                            self.update_filtered_kms();
                        }
                    }
                    self.form_error = None;
                }
                KeyCode::Char(c) => {
                    match self.active_field {
                        AccountField::FullName => {
                            if self.full_name.chars().count() < 40 {
                                self.full_name.push(c);
                                if !self.username_edited {
                                    self.username = sanitize_username(&self.full_name);
                                }
                            }
                        }
                        AccountField::Username => {
                            self.username_edited = true;
                            if self.username.chars().count() < 24 {
                                self.username.push(c.to_ascii_lowercase());
                            }
                        }
                        AccountField::Password => {
                            if self.password.chars().count() < 64 {
                                self.password.push(c);
                            }
                        }
                        AccountField::PasswordConfirm => {
                            if self.password_confirm.chars().count() < 64 {
                                self.password_confirm.push(c);
                            }
                        }
                        AccountField::Hostname => {
                            if self.hostname.chars().count() < 32 {
                                self.hostname.push(c.to_ascii_lowercase());
                            }
                        }
                        AccountField::TzSearch => {
                            if self.tz_search.chars().count() < 40 {
                                self.tz_search.push(c);
                                self.tz_scroll = 0;
                                self.update_filtered_tzs();
                            }
                        }
                        AccountField::KmSearch => {
                            if self.km_search.chars().count() < 40 {
                                self.km_search.push(c);
                                self.km_scroll = 0;
                                self.update_filtered_kms();
                            }
                        }
                    }
                    self.form_error = None;
                }
                _ => {}
            },
            Screen::Confirm => match code {
                KeyCode::Esc => self.handle_action(HitAction::Back),
                KeyCode::Enter => self.handle_action(HitAction::StartInstall),
                _ => {}
            },
            Screen::Installing => {}
            Screen::Done => match code {
                KeyCode::Enter => self.handle_action(HitAction::Reboot),
                KeyCode::Esc | KeyCode::Char('q') => self.handle_action(HitAction::Quit),
                _ => {}
            },
            Screen::Error => match code {
                KeyCode::Esc | KeyCode::Enter => self.handle_action(HitAction::Back),
                KeyCode::Char('q') => self.handle_action(HitAction::Quit),
                _ => {}
            },
        }
    }

    pub fn handle_click(&mut self, col: u16, row: u16) {
        let hit = self
            .hitboxes
            .iter()
            .rev()
            .find(|(r, _)| col >= r.x && col < r.x + r.width && row >= r.y && row < r.y + r.height)
            .map(|(_, a)| a.clone());
        if let Some(action) = hit {
            self.handle_action(action);
        }
    }

    pub fn handle_scroll(&mut self, col: u16, row: u16, down: bool) {
        let zone = self
            .scroll_zones
            .iter()
            .rev()
            .find(|(r, _)| col >= r.x && col < r.x + r.width && row >= r.y && row < r.y + r.height)
            .map(|(_, z)| *z);
        if let Some(z) = zone {
            match z {
                ScrollZone::Lang => {
                    let max_off = self
                        .filtered_langs
                        .len()
                        .saturating_sub(self.lang_viewport.max(1));
                    if down {
                        self.lang_scroll = (self.lang_scroll + 2).min(max_off);
                    } else {
                        self.lang_scroll = self.lang_scroll.saturating_sub(2);
                    }
                }
                ScrollZone::Tz => {
                    let max_off = self
                        .filtered_tzs
                        .len()
                        .saturating_sub(self.tz_viewport.max(1));
                    if down {
                        self.tz_scroll = (self.tz_scroll + 3).min(max_off);
                    } else {
                        self.tz_scroll = self.tz_scroll.saturating_sub(3);
                    }
                }
                ScrollZone::Km => {
                    let max_off = self
                        .filtered_kms
                        .len()
                        .saturating_sub(self.km_viewport.max(1));
                    if down {
                        self.km_scroll = (self.km_scroll + 2).min(max_off);
                    } else {
                        self.km_scroll = self.km_scroll.saturating_sub(2);
                    }
                }
            }
        }
    }
}

fn sanitize_username(full: &str) -> String {
    full.split_whitespace()
        .next()
        .unwrap_or("")
        .chars()
        .filter(|c| c.is_ascii_alphanumeric())
        .map(|c| c.to_ascii_lowercase())
        .take(20)
        .collect()
}
