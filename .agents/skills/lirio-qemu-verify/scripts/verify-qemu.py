#!/usr/bin/env python3
"""Fast headless QEMU smoke-tester for Lírio Linux (Live ISO or installed disk)."""
import argparse
import select
import subprocess
import sys
import time


def main() -> int:
    ap = argparse.ArgumentParser(description="Run a command inside Lírio Linux via headless QEMU.")
    ap.add_argument("command", help="Shell command to run as guest inside Lírio")
    ap.add_argument("--iso", default="out/lirio-live.iso", help="Live ISO path (default: out/lirio-live.iso)")
    ap.add_argument("--disk", default=None, help="Boot installed disk image instead of Live ISO")
    ap.add_argument("--extra-disk", default=None, help="Attach an extra raw disk (e.g. for lsblk/installer tests)")
    ap.add_argument("--mem", default="2G", help="RAM size (default: 2G)")
    ap.add_argument("--timeout", type=int, default=25, help="Timeout in seconds (default: 25)")
    args = ap.parse_args()

    if args.disk:
        append = "root=PARTLABEL=SYSTEM_A console=ttyS0 selinux=0 systemd.gpt_auto=0 systemd.unit=multi-user.target"
        drives = ["-drive", f"file={args.disk},format=raw,if=virtio"]
    else:
        append = "lirio.live=1 console=ttyS0 selinux=0 systemd.gpt_auto=0 systemd.unit=multi-user.target"
        drives = ["-drive", f"file={args.iso},media=cdrom,readonly=on,if=virtio"]
        if args.extra_disk:
            drives += ["-drive", f"file={args.extra_disk},format=raw,if=virtio"]

    cmd = [
        "qemu-system-x86_64",
        "-enable-kvm", "-cpu", "host", "-smp", "4", "-m", args.mem,
        "-nographic", "-no-reboot",
        "-kernel", "out/bzImage",
        "-initrd", "out/initramfs.cpio.gz",
        "-append", append,
        *drives,
    ]

    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0)
    buf = b""
    t0 = time.time()
    stage = 0
    marker = "___LIRIO_VERIFY_DONE___"

    while time.time() - t0 < args.timeout:
        r, _, _ = select.select([p.stdout], [], [], 0.2)
        if not r:
            continue
        chunk = p.stdout.read(4096)
        if not chunk:
            break
        buf += chunk
        tail = buf[-500:]
        if stage == 0 and b"login:" in tail:
            stage = 1
            p.stdin.write(b"guest\n")
            p.stdin.flush()
        elif stage == 1 and b"> " in tail:
            stage = 2
            payload = f"{args.command}; echo {marker}\n".encode()
            p.stdin.write(payload)
            p.stdin.flush()
        elif stage == 2 and f"\r\n{marker}\r\n".encode() in buf:
            break

    p.terminate()
    try:
        p.wait(timeout=3)
    except subprocess.TimeoutExpired:
        p.kill()

    text = buf.decode("utf-8", errors="replace")
    end_idx = text.rfind(marker)
    if end_idx == -1:
        print(text[-2000:])
        return 1
    # Trim echoed command header and print clean output
    start_idx = text.rfind(f"echo {marker}", 0, end_idx)
    if start_idx != -1:
        nl = text.find("\n", start_idx)
        out = text[nl + 1 : end_idx] if nl != -1 else text[start_idx:end_idx]
    else:
        out = text[max(0, end_idx - 2000) : end_idx]
    print(out.strip())
    return 0


if __name__ == "__main__":
    sys.exit(main())
