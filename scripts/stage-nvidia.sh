#!/usr/bin/env bash
# Lays out the lean NVIDIA userspace (from an extracted .run) under $OUT in Lírio's tree.
# Usage: stage-nvidia.sh <extracted-run-dir> <out-dir> <version>
set -euo pipefail
SRC="${1:?extracted dir}"; OUT="${2:?out dir}"; VER="${3:?version}"

mkdir -p "$OUT/Binaries" "$OUT/Libraries/gbm" "$OUT/Libraries/firmware/nvidia/$VER" \
         "$OUT/Libraries/systemd/system" "$OUT/Resources/glvnd/egl_vendor.d" \
         "$OUT/Resources/egl/egl_external_platform.d" "$OUT/Resources/vulkan/icd.d" \
         "$OUT/Resources/vulkan/implicit_layer.d"

# every GSP firmware/ucode (Turing, Ampere, Ada, Blackwell)
cp -a "$SRC/firmware/." "$OUT/Libraries/firmware/nvidia/$VER/"

# inst_lib <file> [soname-symlink]
inst_lib() {
    if [ -f "$SRC/$1" ]; then
        install -m755 "$SRC/$1" "$OUT/Libraries/$1"
        if [ -n "${2:-}" ]; then ln -sfn "$1" "$OUT/Libraries/$2"; fi
    else
        echo "aviso: $1 ausente no .run" >&2
    fi
    return 0
}

# GL / EGL / Vulkan / Wayland / GBM + Vulkan Ray Tracing (rtcore)
inst_lib "libEGL_nvidia.so.$VER" libEGL_nvidia.so.0
inst_lib "libGLESv1_CM_nvidia.so.$VER" libGLESv1_CM_nvidia.so.1
inst_lib "libGLESv2_nvidia.so.$VER" libGLESv2_nvidia.so.2
inst_lib "libGLX_nvidia.so.$VER" libGLX_nvidia.so.0
ln -sfn libGLX_nvidia.so.0 "$OUT/Libraries/libGLX_indirect.so.0"
for l in glcore eglcore gpucomp glsi tls glvkspirv rtcore wayland-client; do
    inst_lib "libnvidia-$l.so.$VER"
done
inst_lib "libnvidia-allocator.so.$VER" libnvidia-allocator.so.1
ln -sfn ../libnvidia-allocator.so.1 "$OUT/Libraries/gbm/nvidia-drm_gbm.so"
inst_lib "libnvidia-present.so.$VER" libnvidia-present.so.1
inst_lib "libnvidia-cfg.so.$VER" libnvidia-cfg.so.1
inst_lib "libnvidia-fbc.so.$VER" libnvidia-fbc.so.1

# EGL external platforms (version differs from the driver version)
for base in libnvidia-egl-wayland libnvidia-egl-wayland2 libnvidia-egl-gbm; do
    for f in "$SRC/$base".so.*.*; do
        [ -f "$f" ] || continue
        bn="$(basename "$f")"
        install -m755 "$f" "$OUT/Libraries/$bn"
        ln -sfn "$bn" "$OUT/Libraries/$base.so.1"
        break
    done
done

# NVENC / NVDEC + basic host CUDA (Docker / Distrobox --nvidia)
inst_lib "libnvidia-encode.so.$VER" libnvidia-encode.so.1
inst_lib "libnvcuvid.so.$VER" libnvcuvid.so.1
inst_lib "libcuda.so.$VER" libcuda.so.1
ln -sfn libcuda.so.1 "$OUT/Libraries/libcuda.so"
inst_lib "libnvidia-ptxjitcompiler.so.$VER" libnvidia-ptxjitcompiler.so.1
inst_lib "libnvidia-ml.so.$VER" libnvidia-ml.so.1

# tools + suspend/resume
install -m755 "$SRC/nvidia-smi" "$OUT/Binaries/nvidia-smi"
install -m4755 "$SRC/nvidia-modprobe" "$OUT/Binaries/nvidia-modprobe"
install -m755 "$SRC/systemd/nvidia-sleep.sh" "$OUT/Binaries/nvidia-sleep.sh"
for svc in nvidia-suspend nvidia-resume nvidia-hibernate; do
    install -m644 "$SRC/systemd/system/$svc.service" "$OUT/Libraries/systemd/system/$svc.service"
done

# ICD / GLVND / EGL external platform / Vulkan layer manifests
install -m644 "$SRC/10_nvidia.json" "$OUT/Resources/glvnd/egl_vendor.d/10_nvidia.json"
install -m644 "$SRC/nvidia_icd.json" "$OUT/Resources/vulkan/icd.d/nvidia_icd.json"
install -m644 "$SRC/nvidia_layers.json" "$OUT/Resources/vulkan/implicit_layer.d/nvidia_layers.json"
for j in 09_nvidia_wayland2 10_nvidia_wayland 15_nvidia_gbm; do
    install -m644 "$SRC/$j.json" "$OUT/Resources/egl/egl_external_platform.d/$j.json"
done
printf '%s\n' "$VER" > "$OUT/Resources/nvidia-version"
