use serde::{Deserialize, Serialize};
use std::ffi::{OsStr, OsString};
use std::fmt;
use std::fs::{self, DirBuilder, File, OpenOptions};
use std::io::{self, Read, Write};
use std::os::unix::ffi::OsStringExt;
use std::os::unix::fs::{DirBuilderExt, OpenOptionsExt, PermissionsExt};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::mpsc::Sender;
use std::time::Instant;

const LIVE_MEDIA_DIRS: &[&str] = &[
    "/Data/.lirio-live",
    "/run/lirio-live",
    "/mnt/live",
    "/mnt/iso",
];

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct DiskInfo {
    pub path: String,
    pub name: String,
    pub size_bytes: u64,
    pub model: String,
    pub tran: String,
    pub removable: bool,
}

impl DiskInfo {
    pub fn size_human(&self) -> String {
        let gib = self.size_bytes as f64 / (1024.0 * 1024.0 * 1024.0);
        if gib >= 1000.0 {
            format!("{:.1} TiB", gib / 1024.0)
        } else {
            format!("{:.1} GiB", gib)
        }
    }
}

#[derive(Debug, Deserialize)]
struct LsblkOutput {
    blockdevices: Vec<LsblkDevice>,
}

#[derive(Debug, Deserialize)]
struct LsblkDevice {
    name: String,
    #[serde(default)]
    size: Option<u64>,
    #[serde(default)]
    model: Option<String>,
    #[serde(default)]
    tran: Option<String>,
    #[serde(default)]
    rm: Option<bool>,
    #[serde(rename = "type", default)]
    dev_type: Option<String>,
}

#[derive(Clone)]
pub struct InstallConfig {
    pub disk: DiskInfo,
    pub locale: String,
    pub full_name: String,
    pub username: String,
    pub password: String,
    pub hostname: String,
    pub timezone: String,
    pub keymap: String,
    pub xkb_layout: String,
}

impl fmt::Debug for InstallConfig {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("InstallConfig")
            .field("disk", &self.disk)
            .field("locale", &self.locale)
            .field("full_name", &self.full_name)
            .field("username", &self.username)
            .field("password", &"[REDACTED]")
            .field("hostname", &self.hostname)
            .field("timezone", &self.timezone)
            .field("keymap", &self.keymap)
            .field("xkb_layout", &self.xkb_layout)
            .finish()
    }
}

#[derive(Debug, Clone)]
pub enum InstallEvent {
    Step { index: usize, progress: u16 },
    Progress { progress: u16, detail: String },
    Log(String),
    Done,
    Error(String),
}

struct MountGuard {
    base: PathBuf,
    mounts: Vec<PathBuf>,
}

impl MountGuard {
    fn new() -> Result<Self, String> {
        let pid = std::process::id();
        let mut rnd_bytes = [0u8; 8];
        if let Ok(mut urand) = File::open("/dev/urandom") {
            let _ = urand.read_exact(&mut rnd_bytes);
        }
        let rand_val = u64::from_ne_bytes(rnd_bytes);
        let base = PathBuf::from(format!("/run/lirio-install-{}-{:016x}", pid, rand_val));
        DirBuilder::new()
            .mode(0o700)
            .create(&base)
            .map_err(|e| {
                format!(
                    "Falha ao criar diretório de montagem privado {}: {}",
                    base.display(),
                    e
                )
            })?;
        Ok(Self {
            base,
            mounts: Vec::new(),
        })
    }

    fn create_mountpoint(&self, name: &str) -> Result<PathBuf, String> {
        let p = self.base.join(name);
        fs::create_dir(&p)
            .map_err(|e| format!("Falha ao criar ponto de montagem {}: {}", p.display(), e))?;
        Ok(p)
    }

    fn mount<S: AsRef<OsStr>>(
        &mut self,
        tx: &Sender<InstallEvent>,
        args: &[S],
        target: PathBuf,
    ) -> Result<(), String> {
        run_cmd(tx, "mount", args)?;
        self.mounts.push(target);
        Ok(())
    }

    fn unmount(&mut self, tx: &Sender<InstallEvent>, target: &Path) -> Result<(), String> {
        let res = run_cmd(tx, "umount", &[target]);
        if res.is_ok() {
            if let Some(pos) = self.mounts.iter().rposition(|p| p == target) {
                self.mounts.remove(pos);
            }
        }
        res
    }
}

impl Drop for MountGuard {
    fn drop(&mut self) {
        for mp in self.mounts.drain(..).rev() {
            let ok = Command::new("umount")
                .arg(&mp)
                .output()
                .map(|o| o.status.success())
                .unwrap_or(false);
            if !ok {
                let _ = Command::new("umount")
                    .args([OsStr::new("-l"), mp.as_os_str()])
                    .output();
            }
            let _ = fs::remove_dir(&mp);
        }
        if let Ok(rd) = fs::read_dir(&self.base) {
            for entry in rd.flatten() {
                let _ = fs::remove_dir(entry.path());
            }
        }
        let _ = fs::remove_dir(&self.base);
    }
}

/// Maps a block device path (partition or whole disk) to its parent disk name.
fn parent_disk_of(dev_path: &str) -> Option<String> {
    let dev = dev_path.strip_prefix("/dev/")?;
    let dev = dev.split('[').next()?; // btrfs sources look like /dev/sda1[/subvol]
    if dev.is_empty() {
        return None;
    }
    let out = Command::new("lsblk")
        .args(["-no", "PKNAME", &format!("/dev/{}", dev)])
        .output()
        .ok()?;
    if !out.status.success() {
        return None;
    }
    let pk = String::from_utf8_lossy(&out.stdout)
        .lines()
        .next()
        .unwrap_or("")
        .trim()
        .to_string();
    Some(if pk.is_empty() { dev.to_string() } else { pk })
}

fn unescape_proc_mount(s: &str) -> OsString {
    let bytes = s.as_bytes();
    let mut out = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'\\' && i + 3 < bytes.len() {
            let oct = &bytes[i + 1..i + 4];
            if oct.iter().all(|&b| (b'0'..=b'7').contains(&b)) {
                if let Some(val) = std::str::from_utf8(oct)
                    .ok()
                    .and_then(|st| u8::from_str_radix(st, 8).ok())
                {
                    out.push(val);
                    i += 4;
                    continue;
                }
            }
        }
        out.push(bytes[i]);
        i += 1;
    }
    OsString::from_vec(out)
}

/// Disks that hold the Live media, so they are never offered as install targets.
/// Covers the Live ISO written straight to a USB stick/CD *and* Ventoy, where the
/// ISO is loop-mounted from a file living on the Ventoy data partition.
fn detect_live_backing_disks() -> Vec<String> {
    let mut disks = Vec::new();

    // 1) Mount-based: follow live media mounts (and initramfs leftovers) to the real disk.
    if let Ok(mounts) = fs::read_to_string("/proc/mounts") {
        for line in mounts.lines() {
            let parts: Vec<&str> = line.split_whitespace().collect();
            if parts.len() < 2 {
                continue;
            }
            let mp = unescape_proc_mount(parts[1]);
            let mp_str = mp.to_string_lossy();
            if !LIVE_MEDIA_DIRS.iter().any(|&dir| mp_str == dir) {
                continue;
            }
            let Some(dev) = parts[0].strip_prefix("/dev/") else {
                continue;
            };
            if dev.starts_with("loop") {
                // Ventoy: resolve the ISO file behind the loop device, then the disk holding that file.
                let backing = fs::read_to_string(format!("/sys/block/{}/loop/backing_file", dev))
                    .unwrap_or_default();
                let backing = backing.trim();
                if backing.is_empty() {
                    continue;
                }
                if let Ok(out) = Command::new("findmnt")
                    .args(["-n", "-o", "SOURCE", "--target", backing])
                    .output()
                {
                    let src = String::from_utf8_lossy(&out.stdout).trim().to_string();
                    if let Some(d) = parent_disk_of(&src) {
                        disks.push(d);
                    }
                }
            } else if let Some(d) = parent_disk_of(parts[0]) {
                disks.push(d);
            }
        }
    }

    // 2) Label-based safety net: any disk carrying Ventoy / Lírio Live partitions is off limits.
    if let Ok(out) = Command::new("lsblk")
        .args(["-nr", "-o", "NAME,PKNAME,LABEL"])
        .output()
    {
        for line in String::from_utf8_lossy(&out.stdout).lines() {
            let mut it = line.splitn(3, ' ');
            let (name, pk, label) = (
                it.next().unwrap_or(""),
                it.next().unwrap_or(""),
                it.next().unwrap_or(""),
            );
            if matches!(label, "Ventoy" | "VTOYEFI" | "LIRIO_LIVE" | "LIRIO_EFI") {
                let disk = if pk.is_empty() { name } else { pk };
                if !disk.is_empty() {
                    disks.push(disk.to_string());
                }
            }
        }
    }

    disks.sort();
    disks.dedup();
    disks
}

pub fn list_disks() -> Vec<DiskInfo> {
    let live_disks = detect_live_backing_disks();
    let out = match Command::new("lsblk")
        .args(["-dJbo", "NAME,SIZE,MODEL,TRAN,RM,TYPE"])
        .output()
    {
        Ok(o) if o.status.success() => o.stdout,
        _ => return vec![],
    };

    let parsed: LsblkOutput = match serde_json::from_slice(&out) {
        Ok(p) => p,
        Err(_) => return vec![],
    };

    parsed
        .blockdevices
        .into_iter()
        .filter(|d| d.dev_type.as_deref() == Some("disk"))
        .filter(|d| {
            !d.name.starts_with("loop")
                && !d.name.starts_with("ram")
                && !d.name.starts_with("zram")
                && !d.name.starts_with("sr")
        })
        .filter(|d| !live_disks.iter().any(|l| l == &d.name))
        .filter(|d| d.size.unwrap_or(0) >= 8u64 * 1024 * 1024 * 1024) // at least 8 GiB
        .map(|d| DiskInfo {
            path: format!("/dev/{}", d.name),
            name: d.name,
            size_bytes: d.size.unwrap_or(0),
            model: d
                .model
                .unwrap_or_else(|| "Disco Genérico".to_string())
                .trim()
                .to_string(),
            tran: d
                .tran
                .unwrap_or_else(|| "virtio".to_string())
                .to_uppercase(),
            removable: d.rm.unwrap_or(false),
        })
        .collect()
}

pub fn find_live_media_dir() -> Option<PathBuf> {
    for candidate in LIVE_MEDIA_DIRS {
        let p = Path::new(candidate);
        if p.join("system.erofs").exists() && p.join("vmlinuz").exists() {
            return Some(p.to_path_buf());
        }
    }
    None
}

fn part_path(disk: &str, num: u8) -> String {
    if disk.ends_with(|c: char| c.is_ascii_digit()) {
        format!("{}p{}", disk, num)
    } else {
        format!("{}{}", disk, num)
    }
}

fn run_cmd(
    tx: &Sender<InstallEvent>,
    prog: &str,
    args: &[impl AsRef<OsStr>],
) -> Result<(), String> {
    let args_str: Vec<_> = args
        .iter()
        .map(|a| a.as_ref().to_string_lossy())
        .collect();
    let _ = tx.send(InstallEvent::Log(format!(
        "$ {} {}",
        prog,
        args_str.join(" ")
    )));
    let out = Command::new(prog)
        .args(args)
        .output()
        .map_err(|e| format!("Falha ao executar '{}': {}", prog, e))?;
    if !out.status.success() {
        let stderr = String::from_utf8_lossy(&out.stderr);
        let stdout = String::from_utf8_lossy(&out.stdout);
        return Err(format!(
            "Comando '{}' falhou (código {:?}):\n{}\n{}",
            prog,
            out.status.code(),
            stdout.trim(),
            stderr.trim()
        ));
    }
    Ok(())
}

fn hash_password_sha512(password: &str) -> Result<String, String> {
    let mut child = Command::new("openssl")
        .args(["passwd", "-6", "-stdin"])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("Falha ao iniciar openssl passwd: {}", e))?;

    if let Some(mut stdin) = child.stdin.take() {
        stdin
            .write_all(format!("{}\n", password).as_bytes())
            .map_err(|e| format!("Erro ao enviar senha ao openssl: {}", e))?;
    }
    let out = child
        .wait_with_output()
        .map_err(|e| format!("Erro ao aguardar openssl: {}", e))?;
    if !out.status.success() {
        return Err(format!(
            "openssl passwd falhou: {}",
            String::from_utf8_lossy(&out.stderr)
        ));
    }
    let pw_hash = String::from_utf8_lossy(&out.stdout).trim().to_string();
    if !pw_hash.starts_with("$6$") || pw_hash.contains(':') || pw_hash.contains('\n') {
        return Err("Hash de senha inválido gerado pelo openssl.".to_string());
    }
    Ok(pw_hash)
}

/// Restricts the Flatpak installation to the chosen language (plus English),
/// so later updates only download that locale instead of all 22 Cutefish ones.
fn set_flatpak_languages(install_dir: &Path, locale: &str) -> Result<(), String> {
    let config = install_dir.join("repo/config");
    let content = fs::read_to_string(&config)
        .map_err(|e| format!("Erro ao ler config do Flatpak: {}", e))?;
    let lang = locale
        .split(|c| c == '.' || c == '_')
        .next()
        .unwrap_or(locale);
    let value = if lang == "en" {
        "en".to_string()
    } else {
        format!("{};en", lang)
    };

    let mut out = String::new();
    let mut inserted = false;
    for line in content.lines() {
        let trimmed = line.trim();
        if trimmed == "[core]" {
            out.push_str(line);
            out.push('\n');
            out.push_str(&format!("xa.languages={}\n", value));
            inserted = true;
            continue;
        }
        if trimmed.starts_with("xa.languages=") {
            continue;
        }
        out.push_str(line);
        out.push('\n');
    }
    if !inserted {
        out = format!("[core]\nxa.languages={}\n{}", value, out);
    }
    fs::write(&config, out).map_err(|e| format!("Erro ao escrever config do Flatpak: {}", e))
}

fn copy_with_progress(
    tx: &Sender<InstallEvent>,
    src_path: &Path,
    dst_path: &str,
    base_pct: u16,
    span_pct: u16,
) -> Result<(), String> {
    let meta = fs::metadata(src_path)
        .map_err(|e| format!("Não foi possível ler {}: {}", src_path.display(), e))?;
    let total = meta.len().max(1);
    let mut src = File::open(src_path)
        .map_err(|e| format!("Erro ao abrir {}: {}", src_path.display(), e))?;
    let mut dst = OpenOptions::new()
        .write(true)
        .open(dst_path)
        .map_err(|e| format!("Erro ao abrir {} para gravação: {}", dst_path, e))?;

    let mut buf = vec![0u8; 4 * 1024 * 1024]; // 4 MiB chunks
    let mut copied: u64 = 0;
    let start = Instant::now();
    let mut last_report = Instant::now();

    loop {
        let n = match src.read(&mut buf) {
            Ok(0) => break,
            Ok(n) => n,
            Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
            Err(e) => {
                return Err(format!("Erro de leitura em {}: {}", src_path.display(), e));
            }
        };
        dst.write_all(&buf[..n])
            .map_err(|e| format!("Erro de gravação em {}: {}", dst_path, e))?;
        copied += n as u64;

        if last_report.elapsed().as_millis() >= 200 || copied == total {
            let frac = (copied as f64 / total as f64).min(1.0);
            let pct = base_pct + (frac * span_pct as f64) as u16;
            let elapsed = start.elapsed().as_secs_f64().max(0.01);
            let mb_s = (copied as f64 / (1024.0 * 1024.0)) / elapsed;
            let copied_mb = copied as f64 / (1024.0 * 1024.0);
            let total_mb = total as f64 / (1024.0 * 1024.0);
            let _ = tx.send(InstallEvent::Progress {
                progress: pct,
                detail: format!("{:.0}/{:.0} MiB ({:.1} MiB/s)", copied_mb, total_mb, mb_s),
            });
            last_report = Instant::now();
        }
    }
    dst.sync_all()
        .map_err(|e| format!("Erro ao sincronizar {}: {}", dst_path, e))?;
    Ok(())
}

fn unmount_target_partitions(disk_name: &str) {
    if let Ok(mounts) = fs::read_to_string("/proc/mounts") {
        let mut to_umount: Vec<OsString> = mounts
            .lines()
            .filter_map(|line| {
                let mut parts = line.split_whitespace();
                let src = parts.next()?;
                let mp = parts.next()?;
                if parent_disk_of(src).as_deref() == Some(disk_name) {
                    Some(unescape_proc_mount(mp))
                } else {
                    None
                }
            })
            .collect();
        to_umount.sort_by(|a, b| b.len().cmp(&a.len()));
        for mp in to_umount {
            let _ = Command::new("umount")
                .args([OsStr::new("-l"), mp.as_os_str()])
                .output();
        }
    }
}

pub fn run_install(cfg: InstallConfig, tx: Sender<InstallEvent>) {
    if let Err(e) = run_install_inner(&cfg, &tx) {
        let _ = tx.send(InstallEvent::Log(format!("ERRO: {}", e)));
        let _ = tx.send(InstallEvent::Error(e));
    } else {
        let _ = tx.send(InstallEvent::Done);
    }
}

fn run_install_inner(cfg: &InstallConfig, tx: &Sender<InstallEvent>) -> Result<(), String> {
    let media = find_live_media_dir().ok_or_else(|| {
        "Mídia Live (/Data/.lirio-live/system.erofs) não encontrada. Execute o instalador a partir da ISO Live do Lírio.".to_string()
    })?;
    let _ = tx.send(InstallEvent::Log(format!(
        "Mídia Live detectada em {}",
        media.display()
    )));

    // Step 0: Partition disk
    let _ = tx.send(InstallEvent::Step {
        index: 0,
        progress: 5,
    });
    unmount_target_partitions(&cfg.disk.name);

    let _ = Command::new("wipefs")
        .args(["-a", "-f", &cfg.disk.path])
        .output();

    let sfdisk_script = "\
label: gpt
size=512M, type=C12A7328-F81F-11D2-BA4B-00A0C93EC93B, name=\"EFI\"
size=2048M, type=0FC63DAF-8483-4772-8E79-3D69D8477DE4, name=\"SYSTEM_A\"
size=2048M, type=0FC63DAF-8483-4772-8E79-3D69D8477DE4, name=\"SYSTEM_B\"
size=2048M, type=0FC63DAF-8483-4772-8E79-3D69D8477DE4, name=\"SYSTEM_C\"
type=0FC63DAF-8483-4772-8E79-3D69D8477DE4, name=\"PERSIST\"
";
    let _ = tx.send(InstallEvent::Log(format!(
        "Aplicando tabela GPT em {} via sfdisk...",
        cfg.disk.path
    )));
    let mut sfdisk = Command::new("sfdisk")
        .args(["--wipe", "always", "--wipe-partitions", "always", &cfg.disk.path])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("Falha ao iniciar sfdisk: {}", e))?;
    if let Some(mut stdin) = sfdisk.stdin.take() {
        stdin
            .write_all(sfdisk_script.as_bytes())
            .map_err(|e| format!("Falha ao enviar layout ao sfdisk: {}", e))?;
    }
    let sf_out = sfdisk
        .wait_with_output()
        .map_err(|e| format!("Erro ao aguardar sfdisk: {}", e))?;
    if !sf_out.status.success() {
        return Err(format!(
            "sfdisk falhou:\n{}",
            String::from_utf8_lossy(&sf_out.stderr)
        ));
    }

    let _ = Command::new("udevadm").args(["settle"]).output();
    std::thread::sleep(std::time::Duration::from_millis(800));

    let p_efi = part_path(&cfg.disk.path, 1);
    let p_sys_a = part_path(&cfg.disk.path, 2);
    let p_persist = part_path(&cfg.disk.path, 5);

    for p in [&p_efi, &p_sys_a, &p_persist] {
        if !Path::new(p).exists() {
            return Err(format!("Partição {} não apareceu após particionamento.", p));
        }
    }

    // Step 1: Format EFI & PERSIST
    let _ = tx.send(InstallEvent::Step {
        index: 1,
        progress: 15,
    });
    run_cmd(tx, "mkfs.vfat", &["-F", "32", "-n", "EFI", &p_efi])?;
    run_cmd(tx, "mkfs.btrfs", &["-f", "-L", "PERSIST", &p_persist])?;

    let mut guard = MountGuard::new()?;
    let mnt_efi = guard.create_mountpoint("efi")?;
    let mnt_persist = guard.create_mountpoint("persist")?;

    guard.mount(
        tx,
        &[OsStr::new(&p_persist), mnt_persist.as_os_str()],
        mnt_persist.clone(),
    )?;
    for sv in ["@config", "@apps", "@users", "@data", "@docker", "@appdata"] {
        let sv_path = mnt_persist.join(sv);
        run_cmd(
            tx,
            "btrfs",
            &[OsStr::new("subvolume"), OsStr::new("create"), sv_path.as_os_str()],
        )?;
    }

    // Step 2: Copy system.erofs to SYSTEM_A
    let _ = tx.send(InstallEvent::Step {
        index: 2,
        progress: 22,
    });
    copy_with_progress(tx, &media.join("system.erofs"), &p_sys_a, 22, 53)?;

    // Step 3: Install systemd-boot, kernel, initramfs
    let _ = tx.send(InstallEvent::Step {
        index: 3,
        progress: 76,
    });
    guard.mount(
        tx,
        &[OsStr::new(&p_efi), mnt_efi.as_os_str()],
        mnt_efi.clone(),
    )?;
    fs::create_dir_all(mnt_efi.join("EFI/BOOT")).map_err(|e| e.to_string())?;
    fs::create_dir_all(mnt_efi.join("EFI/systemd")).map_err(|e| e.to_string())?;
    fs::create_dir_all(mnt_efi.join("loader/entries")).map_err(|e| e.to_string())?;

    let boot_efi_src = media.join("EFI/BOOT/BOOTX64.EFI");
    fs::copy(&boot_efi_src, mnt_efi.join("EFI/BOOT/BOOTX64.EFI"))
        .map_err(|e| format!("Falha ao copiar BOOTX64.EFI: {}", e))?;
    fs::copy(&boot_efi_src, mnt_efi.join("EFI/systemd/systemd-bootx64.efi"))
        .map_err(|e| format!("Falha ao copiar systemd-bootx64.efi: {}", e))?;
    fs::write(mnt_efi.join("startup.nsh"), "\\EFI\\BOOT\\BOOTX64.EFI\n")
        .map_err(|e| e.to_string())?;

    let _ = tx.send(InstallEvent::Log("Copiando vmlinuz-a e initramfs-a.img...".into()));
    fs::copy(media.join("vmlinuz"), mnt_efi.join("vmlinuz-a"))
        .map_err(|e| format!("Falha ao copiar vmlinuz: {}", e))?;
    fs::copy(media.join("initramfs.img"), mnt_efi.join("initramfs-a.img"))
        .map_err(|e| format!("Falha ao copiar initramfs.img: {}", e))?;

    let os_version = fs::read_to_string("/etc/os-release")
        .ok()
        .and_then(|content| {
            content.lines().find_map(|line| {
                let rest = line.strip_prefix("VERSION_ID=")?;
                let trimmed = rest.trim().trim_matches('"');
                (!trimmed.is_empty()).then(|| trimmed.to_string())
            })
        })
        .unwrap_or_else(|| env!("CARGO_PKG_VERSION").to_string());

    fs::write(
        mnt_efi.join("loader/loader.conf"),
        "default slot-a*.conf\ntimeout 0\nconsole-mode auto\n",
    )
    .map_err(|e| e.to_string())?;

    fs::write(
        mnt_efi.join("loader/entries/slot-a.conf"),
        format!(
            "title   Lirio Linux {ver} (Slot A)\n\
             version {ver}\n\
             linux   /vmlinuz-a\n\
             initrd  /initramfs-a.img\n\
             options root=PARTLABEL=SYSTEM_A console=tty0 quiet loglevel=3 splash plymouth.use-simpledrm vt.global_cursor_default=0 nvidia-drm.modeset=1 nvidia-drm.fbdev=1 nouveau.atomic=1 nouveau.config=NvGspRm=1 selinux=0 systemd.gpt_auto=0\n",
            ver = os_version
        ),
    )
    .map_err(|e| e.to_string())?;

    fs::write(
        mnt_efi.join("loader/entries/slot-a-safe.conf"),
        format!(
            "title   Lirio Linux {ver} (Slot A - Safe/Software)\n\
             version {ver}\n\
             linux   /vmlinuz-a\n\
             initrd  /initramfs-a.img\n\
             options root=PARTLABEL=SYSTEM_A console=tty0 modprobe.blacklist=nouveau,nvidia,nvidia_drm,nvidia_modeset,nvidia_uvm selinux=0 systemd.gpt_auto=0\n",
            ver = os_version
        ),
    )
    .map_err(|e| e.to_string())?;

    // Step 4: Configure system in @config/upper and user home in @users/<username>
    let _ = tx.send(InstallEvent::Step {
        index: 4,
        progress: 86,
    });
    let cfg_upper = mnt_persist.join("@config/upper");
    let cfg_work = mnt_persist.join("@config/work");
    fs::create_dir_all(&cfg_upper).map_err(|e| e.to_string())?;
    fs::create_dir_all(&cfg_work).map_err(|e| e.to_string())?;

    // Hostname & hosts
    fs::write(cfg_upper.join("hostname"), format!("{}\n", cfg.hostname))
        .map_err(|e| e.to_string())?;
    fs::write(
        cfg_upper.join("hosts"),
        format!(
            "127.0.0.1 localhost\n::1       localhost\n127.0.1.1 {}\n",
            cfg.hostname
        ),
    )
    .map_err(|e| e.to_string())?;

    // Keymap, locale & environment
    fs::write(
        cfg_upper.join("locale.conf"),
        format!("LANG={}\n", cfg.locale),
    )
    .map_err(|e| e.to_string())?;
    fs::write(
        cfg_upper.join("vconsole.conf"),
        format!("KEYMAP={}\nXKBLAYOUT={}\n", cfg.keymap, cfg.xkb_layout),
    )
    .map_err(|e| e.to_string())?;
    let default_dir = cfg_upper.join("default");
    fs::create_dir_all(&default_dir).map_err(|e| e.to_string())?;
    fs::write(
        default_dir.join("keyboard"),
        format!("XKBLAYOUT=\"{}\"\n", cfg.xkb_layout),
    )
    .map_err(|e| e.to_string())?;

    let env_default = fs::read_to_string("/System/Defaults/Config/environment").unwrap_or_default();
    let mut new_env = String::new();
    let mut replaced_lang = false;
    let mut replaced_xkb = false;
    for line in env_default.lines() {
        if line.starts_with("LANG=") {
            new_env.push_str(&format!("LANG={}\n", cfg.locale));
            replaced_lang = true;
        } else if line.starts_with("XKB_DEFAULT_LAYOUT=") {
            new_env.push_str(&format!("XKB_DEFAULT_LAYOUT={}\n", cfg.xkb_layout));
            replaced_xkb = true;
        } else {
            new_env.push_str(line);
            new_env.push('\n');
        }
    }
    if !replaced_lang {
        new_env.push_str(&format!("LANG={}\n", cfg.locale));
    }
    if !replaced_xkb {
        new_env.push_str(&format!("XKB_DEFAULT_LAYOUT={}\n", cfg.xkb_layout));
    }
    fs::write(cfg_upper.join("environment"), new_env).map_err(|e| e.to_string())?;

    // Timezone symlink
    let tz_target = format!("/usr/share/zoneinfo/{}", cfg.timezone);
    let _ = fs::remove_file(cfg_upper.join("localtime"));
    std::os::unix::fs::symlink(&tz_target, cfg_upper.join("localtime"))
        .map_err(|e| format!("Falha ao configurar fuso horário: {}", e))?;

    // User account (replace default guest UID 1000 with the chosen user)
    let pw_hash = hash_password_sha512(&cfg.password)?;

    let def_passwd = fs::read_to_string("/System/Defaults/Config/passwd")
        .map_err(|e| format!("Erro ao ler passwd padrão: {}", e))?;
    let mut new_passwd = String::new();
    for line in def_passwd.lines() {
        if line.starts_with("guest:") {
            continue;
        }
        new_passwd.push_str(line);
        new_passwd.push('\n');
    }
    // GECOS must not contain ':' or control characters, otherwise /etc/passwd gets corrupted
    // (or a crafted name could inject extra fields such as a different UID).
    let gecos: String = cfg
        .full_name
        .chars()
        .filter(|c| !c.is_control() && *c != ':')
        .collect();
    new_passwd.push_str(&format!(
        "{}:x:1000:1000:{}:/Users/{}:/System/Binaries/fish\n",
        cfg.username, gecos, cfg.username
    ));
    fs::write(cfg_upper.join("passwd"), new_passwd).map_err(|e| e.to_string())?;

    let def_shadow = fs::read_to_string("/System/Defaults/Config/shadow")
        .map_err(|e| format!("Erro ao ler shadow padrão: {}", e))?;
    let mut new_shadow = String::new();
    for line in def_shadow.lines() {
        if line.starts_with("guest:") {
            continue;
        }
        if line.starts_with("root:") {
            new_shadow.push_str("root:!:19700:0:99999:7:::\n");
            continue;
        }
        new_shadow.push_str(line);
        new_shadow.push('\n');
    }
    new_shadow.push_str(&format!("{}:{}:20000:0:99999:7:::\n", cfg.username, pw_hash));
    let shadow_path = cfg_upper.join("shadow");
    let mut shadow_file = OpenOptions::new()
        .write(true)
        .create(true)
        .truncate(true)
        .mode(0o600)
        .open(&shadow_path)
        .map_err(|e| e.to_string())?;
    shadow_file
        .write_all(new_shadow.as_bytes())
        .map_err(|e| e.to_string())?;

    let def_group = fs::read_to_string("/System/Defaults/Config/group")
        .map_err(|e| format!("Erro ao ler group padrão: {}", e))?;
    let extra_groups = [
        "wheel", "video", "render", "audio", "input", "disk", "kvm", "netdev", "plugdev", "docker",
        "systemd-journal",
    ];
    let mut new_group = String::new();
    for line in def_group.lines() {
        if line.starts_with("guest:") {
            continue;
        }
        let parts: Vec<&str> = line.split(':').collect();
        if parts.len() == 4 && extra_groups.contains(&parts[0]) {
            let mut members: Vec<&str> = parts[3]
                .split(',')
                .filter(|m| !m.is_empty() && *m != "guest")
                .collect();
            members.push(&cfg.username);
            new_group.push_str(&format!(
                "{}:{}:{}:{}\n",
                parts[0],
                parts[1],
                parts[2],
                members.join(",")
            ));
        } else {
            new_group.push_str(line);
            new_group.push('\n');
        }
    }
    new_group.push_str(&format!("{}:x:1000:\n", cfg.username));
    fs::write(cfg_upper.join("group"), new_group).map_err(|e| e.to_string())?;

    // User home directory in @users/<username>
    let user_home = mnt_persist.join("@users").join(&cfg.username);
    for sub in [
        "Desktop",
        "Downloads",
        "Documents",
        "Pictures",
        "Music",
        "Videos",
        ".config",
        ".local/share/applications",
        ".cache",
    ] {
        fs::create_dir_all(user_home.join(sub)).map_err(|e| e.to_string())?;
    }
    fs::write(
        user_home.join(".local/share/applications/lirio-install.desktop"),
        "[Desktop Entry]\nType=Application\nName=Instalar o Lírio Linux\nHidden=true\nNoDisplay=true\n",
    )
    .map_err(|e| e.to_string())?;

    // Assign a random Cutefish avatar to the new user (~/.face + AccountsService)
    if let Ok(entries) = fs::read_dir("/System/Resources/cutefish/avatars") {
        let mut avatars: Vec<PathBuf> = entries
            .filter_map(|e| e.ok().map(|d| d.path()))
            .filter(|p| {
                p.is_file()
                    && matches!(
                        p.extension().and_then(|s| s.to_str()),
                        Some("jpg" | "jpeg" | "png")
                    )
            })
            .collect();
        avatars.sort();
        if !avatars.is_empty() {
            let mut rnd_bytes = [0u8; 4];
            if let Ok(mut urand) = File::open("/dev/urandom") {
                let _ = urand.read_exact(&mut rnd_bytes);
            }
            let idx = (u32::from_ne_bytes(rnd_bytes) as usize) % avatars.len();
            let chosen = &avatars[idx];
            let _ = fs::copy(chosen, user_home.join(".face"));

            let as_icons = mnt_persist.join("@data/lib/AccountsService/icons");
            let as_users = mnt_persist.join("@data/lib/AccountsService/users");
            let _ = fs::create_dir_all(&as_icons);
            let _ = fs::create_dir_all(&as_users);
            let icon_dst = as_icons.join(&cfg.username);
            if fs::copy(chosen, &icon_dst).is_ok() {
                let _ = fs::set_permissions(&icon_dst, fs::Permissions::from_mode(0o644));
                let user_cfg = as_users.join(&cfg.username);
                let _ = fs::write(
                    &user_cfg,
                    format!(
                        "[User]\nIcon=/var/lib/AccountsService/icons/{}\nSystemAccount=false\n",
                        cfg.username
                    ),
                );
                let _ = fs::set_permissions(&user_cfg, fs::Permissions::from_mode(0o644));
            }
        }
    }
    run_cmd(
        tx,
        "chown",
        &[OsStr::new("-R"), OsStr::new("1000:1000"), user_home.as_os_str()],
    )?;

    // Ensure @appdata has 1777 permissions
    fs::set_permissions(mnt_persist.join("@appdata"), fs::Permissions::from_mode(0o1777))
        .map_err(|e| e.to_string())?;

    // Copy pre-configured Flatpak seed (Flathub remote + overrides) if flatpak-seed.erofs exists
    let seed_img = media.join("flatpak-seed.erofs");
    if seed_img.exists() {
        let _ = tx.send(InstallEvent::Progress {
            progress: 90,
            detail: "Configurando Flatpak...".into(),
        });
        let _ = tx.send(InstallEvent::Log(
            "Copiando configuração pré-instalada do Flatpak (Flathub) para @apps/flatpak...".into(),
        ));
        let mnt_seed = guard.create_mountpoint("flatpak-seed")?;
        if guard
            .mount(
                tx,
                &[
                    OsStr::new("-t"),
                    OsStr::new("erofs"),
                    OsStr::new("-o"),
                    OsStr::new("ro,loop"),
                    seed_img.as_os_str(),
                    mnt_seed.as_os_str(),
                ],
                mnt_seed.clone(),
            )
            .is_ok()
        {
            let dst_fp = mnt_persist.join("@apps/flatpak");
            let _ = fs::create_dir_all(&dst_fp);

            let seed_len = fs::metadata(&seed_img).map(|m| m.len()).unwrap_or(0);
            let avail = Command::new("df")
                .args([
                    OsStr::new("-B1"),
                    OsStr::new("--output=avail"),
                    mnt_persist.as_os_str(),
                ])
                .output()
                .ok()
                .and_then(|o| {
                    String::from_utf8_lossy(&o.stdout)
                        .lines()
                        .nth(1)
                        .and_then(|l| l.trim().parse::<u64>().ok())
                })
                .unwrap_or(u64::MAX);
            if avail < seed_len.saturating_mul(3) {
                let _ = tx.send(InstallEvent::Log(format!(
                    "AVISO: espaço insuficiente em PERSIST ({} MiB livres) para o seed Flatpak; pulando.",
                    avail / (1024 * 1024)
                )));
            } else {
                let mut src_dot = mnt_seed.as_os_str().to_os_string();
                src_dot.push("/.");
                if let Err(e) = run_cmd(
                    tx,
                    "cp",
                    &[OsStr::new("-a"), src_dot.as_os_str(), dst_fp.as_os_str()],
                ) {
                    let _ = fs::remove_dir_all(&dst_fp);
                    let _ = fs::create_dir_all(&dst_fp);
                    let _ = tx.send(InstallEvent::Log(format!(
                        "AVISO: falha ao copiar o seed Flatpak, repositório limpo: {}",
                        e
                    )));
                } else if let Err(e) = set_flatpak_languages(&dst_fp, &cfg.locale) {
                    let _ = tx.send(InstallEvent::Log(e));
                }
            }
            let _ = guard.unmount(tx, &mnt_seed);
        }
    }

    // Copy pre-installed AppImages (Helium Browser) to @apps/appimage if appimage-seed.erofs exists
    let appimage_seed = media.join("appimage-seed.erofs");
    if appimage_seed.exists() {
        let _ = tx.send(InstallEvent::Progress {
            progress: 93,
            detail: "Helium Browser...".into(),
        });
        let _ = tx.send(InstallEvent::Log(
            "Copiando aplicativos AppImage pré-instalados (Helium Browser) para @apps/appimage..."
                .into(),
        ));
        let mnt_ai = guard.create_mountpoint("appimage-seed")?;
        if guard
            .mount(
                tx,
                &[
                    OsStr::new("-t"),
                    OsStr::new("erofs"),
                    OsStr::new("-o"),
                    OsStr::new("ro,loop"),
                    appimage_seed.as_os_str(),
                    mnt_ai.as_os_str(),
                ],
                mnt_ai.clone(),
            )
            .is_ok()
        {
            let dst_ai = mnt_persist.join("@apps/appimage");
            let _ = fs::create_dir_all(&dst_ai);
            let mut src_dot = mnt_ai.as_os_str().to_os_string();
            src_dot.push("/.");
            if let Err(e) = run_cmd(
                tx,
                "cp",
                &[OsStr::new("-a"), src_dot.as_os_str(), dst_ai.as_os_str()],
            ) {
                let _ = tx.send(InstallEvent::Log(format!(
                    "AVISO: falha ao copiar Helium Browser (AppImage): {}",
                    e
                )));
            }
            let _ = guard.unmount(tx, &mnt_ai);
        }
    }

    // Step 5: Sync & unmount
    let _ = tx.send(InstallEvent::Step {
        index: 5,
        progress: 96,
    });
    run_cmd(tx, "sync", &([] as [&str; 0]))?;
    let _ = guard.unmount(tx, &mnt_efi);
    let _ = guard.unmount(tx, &mnt_persist);
    let _ = tx.send(InstallEvent::Progress {
        progress: 100,
        detail: "Instalação concluída com sucesso!".into(),
    });
    Ok(())
}
