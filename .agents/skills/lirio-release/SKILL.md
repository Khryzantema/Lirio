---
name: lirio-release
description: >-
  Release checklist for bumping version, rebuilding artifacts/Live ISO, verifying in QEMU, updating README.md, and pushing annotated git tags for Lírio Linux.
  Use when the user asks to release or tag a new version (e.g. v0.5.0).
---

# Lírio Linux Release Procedure

1. **Bump version strings** (always use `just bump <version>` / `./scripts/bump-version.sh <version>` so `os-release`, `Containerfile.in`, `Containerfile`, and `Cargo.toml` stay 100% in sync; keep `Lirio` ASCII in `systemd-boot` titles, `Lírio` with accent in `os-release`):
   ```bash
   just bump X.Y.Z
   ```
   Then update `README.md` (mark completed roadmap items and update version range).
2. **Rebuild artifacts & Live ISO** (always rebuild *after* `just bump` so `/etc/os-release` inside `system.erofs` matches `manifest.env`):
   > **Note:** Always give the user the command to run long builds (`just push-cache`, `docker build`, etc.) directly in their own terminal so they can watch logs live. Only run long builds in the background if the user explicitly asks (e.g. *"roda aí"*).
   ```bash
   DOCKER_BUILDKIT=1 docker build --progress=plain -f Containerfile --target export --output type=local,dest=./out . && \
   DOCKER_BUILDKIT=1 docker build --progress=plain -f Containerfile --target export-iso --output type=local,dest=./out .
   ```
3. **Smoke-test in headless QEMU** (using `lirio-qemu-verify`):
   ```bash
   python3 .agents/skills/lirio-qemu-verify/scripts/verify-qemu.py "cat /etc/os-release; systemctl --failed --no-pager; fastfetch --logo none | grep Packages"
   ```
4. **Commit, create annotated tag, and push** (English commit & tag message):
   ```bash
   git add Containerfile.in Containerfile README.md
   git commit -m "Release vX.Y.Z: <concise summary>"
   git tag -a vX.Y.Z -m "Lírio Linux X.Y.Z — <highlights>"
   git push origin main vX.Y.Z
   ```
