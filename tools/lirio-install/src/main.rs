mod app;
mod i18n;
mod install;
mod tr;
mod ui;

use app::App;
use crossterm::{
    cursor::Show,
    event::{
        self, DisableMouseCapture, EnableMouseCapture, Event, KeyEventKind, MouseButton,
        MouseEventKind,
    },
    execute,
    terminal::{disable_raw_mode, enable_raw_mode, EnterAlternateScreen, LeaveAlternateScreen},
};
use ratatui::{backend::CrosstermBackend, Terminal};
use serde::{Deserialize, Serialize};
use std::collections::HashSet;
use std::fs;
use std::io::{self, Read, Write};
use std::panic;
use std::sync::mpsc;
use std::thread;
use std::time::Duration;

#[derive(Deserialize)]
struct JsonInstallRequest {
    disk_path: String,
    locale: String,
    full_name: String,
    username: String,
    password: String,
    hostname: String,
    timezone: String,
    keymap: String,
    xkb_layout: String,
}

#[derive(Serialize)]
#[serde(tag = "type", rename_all = "snake_case")]
enum JsonInstallEvent {
    Step { index: usize, progress: u16 },
    Progress { progress: u16, detail: String },
    Log { message: String },
    Done,
    Error { message: String },
}

#[derive(Serialize)]
struct JsonLanguage {
    locale: &'static str,
    native_name: &'static str,
    english_name: &'static str,
    suggested_timezones: &'static [&'static str],
    suggested_keymaps: &'static [&'static str],
}

#[derive(Serialize)]
struct JsonMetadata {
    languages: Vec<JsonLanguage>,
    timezones: Vec<String>,
    keymaps: Vec<i18n::KeymapDef>,
    system_names: Vec<String>,
    catalogs: std::collections::HashMap<String, std::collections::HashMap<String, String>>,
}

fn run_list_disks() -> Result<(), Box<dyn std::error::Error>> {
    let disks = install::list_disks();
    println!("{}", serde_json::to_string(&disks)?);
    Ok(())
}

fn run_metadata() -> Result<(), Box<dyn std::error::Error>> {
    let languages = i18n::CUTEFISH_LANGUAGES
        .iter()
        .map(|l| JsonLanguage {
            locale: l.locale,
            native_name: l.native_name,
            english_name: l.english_name,
            suggested_timezones: l.suggested_timezones,
            suggested_keymaps: l.suggested_keymaps,
        })
        .collect();
    let timezones = i18n::load_all_timezones();
    let keymaps = i18n::KNOWN_KEYMAPS
        .iter()
        .map(|(xkb, vconsole, label)| i18n::KeymapDef {
            xkb: (*xkb).to_string(),
            vconsole: (*vconsole).to_string(),
            label: (*label).to_string(),
        })
        .collect();
    let mut sys_set = HashSet::new();
    for path in [
        "/System/Defaults/Config/passwd",
        "/System/Defaults/Config/group",
    ] {
        if let Ok(content) = fs::read_to_string(path) {
            for line in content.lines() {
                let name = line.split(':').next().unwrap_or("").trim();
                if !name.is_empty() && name != "guest" {
                    sys_set.insert(name.to_string());
                }
            }
        }
    }
    let mut system_names: Vec<String> = sys_set.into_iter().collect();
    system_names.sort();
    let meta = JsonMetadata {
        languages,
        timezones,
        keymaps,
        system_names,
        catalogs: tr::all_catalogs(),
    };
    println!("{}", serde_json::to_string(&meta)?);
    Ok(())
}

fn run_install_json() -> Result<(), Box<dyn std::error::Error>> {
    if !is_root() {
        let ev = JsonInstallEvent::Error {
            message: "Installer backend must run as root.".to_string(),
        };
        println!("{}", serde_json::to_string(&ev)?);
        std::process::exit(1);
    }

    let mut raw = String::new();
    io::stdin().read_to_string(&mut raw)?;
    let req: JsonInstallRequest = serde_json::from_str(&raw)?;

    let disks = install::list_disks();
    let Some(disk) = disks.into_iter().find(|d| d.path == req.disk_path) else {
        let ev = JsonInstallEvent::Error {
            message: format!("Selected disk not found: {}", req.disk_path),
        };
        println!("{}", serde_json::to_string(&ev)?);
        std::process::exit(1);
    };

    let cfg = install::InstallConfig {
        disk,
        locale: req.locale,
        full_name: req.full_name,
        username: req.username,
        password: req.password,
        hostname: req.hostname,
        timezone: req.timezone,
        keymap: req.keymap,
        xkb_layout: req.xkb_layout,
    };

    let (tx, rx) = mpsc::channel();
    let handle = thread::spawn(move || install::run_install(cfg, tx));
    let mut stdout = io::stdout();
    let mut had_error = false;
    for ev in rx {
        let json_ev = match ev {
            install::InstallEvent::Step { index, progress } => {
                JsonInstallEvent::Step { index, progress }
            }
            install::InstallEvent::Progress { progress, detail } => {
                JsonInstallEvent::Progress { progress, detail }
            }
            install::InstallEvent::Log(message) => JsonInstallEvent::Log { message },
            install::InstallEvent::Done => JsonInstallEvent::Done,
            install::InstallEvent::Error(message) => {
                had_error = true;
                JsonInstallEvent::Error { message }
            }
        };
        writeln!(stdout, "{}", serde_json::to_string(&json_ev)?)?;
        stdout.flush()?;
    }
    let _ = handle.join();
    if had_error {
        std::process::exit(1);
    }
    Ok(())
}

fn is_root() -> bool {
    let Ok(status) = fs::read_to_string("/proc/self/status") else {
        return false;
    };
    for line in status.lines() {
        if let Some(rest) = line.strip_prefix("Uid:") {
            return rest.split_whitespace().nth(1) == Some("0");
        }
    }
    false
}

fn restore_terminal() {
    let _ = disable_raw_mode();
    let mut stdout = io::stdout();
    let _ = execute!(stdout, DisableMouseCapture, LeaveAlternateScreen, Show);
}

struct TerminalGuard;

impl TerminalGuard {
    fn new() -> io::Result<Self> {
        enable_raw_mode()?;
        let guard = Self;
        let mut stdout = io::stdout();
        execute!(stdout, EnterAlternateScreen, EnableMouseCapture)?;
        Ok(guard)
    }
}

impl Drop for TerminalGuard {
    fn drop(&mut self) {
        restore_terminal();
    }
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    if let Some(arg) = std::env::args().nth(1) {
        match arg.as_str() {
            "--list-disks" => return run_list_disks(),
            "--metadata" => return run_metadata(),
            "--install-json" => return run_install_json(),
            _ => {}
        }
    }

    if !is_root() {
        eprintln!("Error: run the installer as root (e.g. sudo lirio-install).");
        std::process::exit(1);
    }

    let prev_hook = panic::take_hook();
    panic::set_hook(Box::new(move |info| {
        restore_terminal();
        prev_hook(info);
    }));

    let _guard = TerminalGuard::new()?;
    let backend = CrosstermBackend::new(io::stdout());
    let mut terminal = Terminal::new(backend)?;

    let mut app = App::new();

    while !app.should_quit {
        app.poll_install();
        terminal.draw(|f| ui::draw_ui(f, &mut app))?;

        if event::poll(Duration::from_millis(80))? {
            match event::read()? {
                Event::Key(k) if k.kind == KeyEventKind::Press => {
                    app.handle_key(k.code, k.modifiers);
                }
                Event::Mouse(m) => match m.kind {
                    MouseEventKind::Down(MouseButton::Left) => {
                        app.handle_click(m.column, m.row);
                    }
                    MouseEventKind::ScrollDown => {
                        app.handle_scroll(m.column, m.row, true);
                    }
                    MouseEventKind::ScrollUp => {
                        app.handle_scroll(m.column, m.row, false);
                    }
                    _ => {}
                },
                _ => {}
            }
        }
    }

    Ok(())
}
