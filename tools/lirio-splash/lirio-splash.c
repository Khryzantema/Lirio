/*
 * lirio-splash — Native DRM/KMS + fbdev boot & shutdown splash daemon for Lírio Linux.
 *
 * Designed as a minimal, static, zero-dependency replacement for Plymouth:
 *  - Pure Linux DRM UAPI ioctls (no libdrm, no GLib, no Pango, no udev seat races)
 *  - Instant startup on simpledrm (even inside initramfs), seamless hotplug upgrade
 *    via inotify + ENODEV recovery when nvidia-drm / amdgpu / i915 / xe probes
 *  - /dev/fb0 fallback if no DRM KMS device is available yet
 *  - Embedded RLE premultiplied Lírio logo + anti-aliased SDF rounded pill bar
 *  - Survives switch_root and systemd-shutdown via argv[0][0] = '@'
 *  - Synchronous DRM master handoff on `quit --retain-splash` for cutefish-dm
 *  - Press Esc during boot to dismiss splash and inspect kernel/systemd logs
 */

#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <drm/drm.h>
#include <drm/drm_mode.h>

#include "logo_data.h"

#define LIRIO_SPLASH_VERSION "1.0.1"
#define DEFAULT_SOCK_PATH    "/run/lirio-splash.sock"
#define MAX_OUTPUTS          8
#define BOOT_TIMEOUT_SEC     90.0

static const char *g_sock_path = DEFAULT_SOCK_PATH;

/* ------------------------------------------------------------------------- */
/* Time & math helpers                                                       */
/* ------------------------------------------------------------------------- */

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static int drm_ioctl(int fd, unsigned long req, void *arg) {
    int ret;
    do {
        ret = ioctl(fd, req, arg);
    } while (ret == -1 && (errno == EINTR || errno == EAGAIN));
    return ret;
}

/* ------------------------------------------------------------------------- */
/* Embedded premultiplied RGBA logo decoding & bilinear scaling              */
/* ------------------------------------------------------------------------- */

static uint8_t *g_logo_src = NULL; /* LOGO_SRC_W * LOGO_SRC_H * 4 (premul RGBA) */

static bool decode_logo_src(void) {
    size_t total_px = (size_t)LOGO_SRC_W * (size_t)LOGO_SRC_H;
    g_logo_src = calloc(total_px, 4);
    if (!g_logo_src)
        return false;

    size_t px_out = 0;
    size_t pos = 0;
    while (pos + 5 <= LOGO_RLE_SIZE && px_out < total_px) {
        uint8_t run = LOGO_RLE_DATA[pos];
        uint8_t r = LOGO_RLE_DATA[pos + 1];
        uint8_t g = LOGO_RLE_DATA[pos + 2];
        uint8_t b = LOGO_RLE_DATA[pos + 3];
        uint8_t a = LOGO_RLE_DATA[pos + 4];
        pos += 5;
        for (uint8_t k = 0; k < run && px_out < total_px; k++) {
            uint8_t *dst = g_logo_src + px_out * 4;
            dst[0] = r;
            dst[1] = g;
            dst[2] = b;
            dst[3] = a;
            px_out++;
        }
    }
    return true;
}

static uint8_t *scale_logo(float scale, int *out_w, int *out_h) {
    if (!g_logo_src)
        return NULL;

    /* Avoid resampling blur when very close to native 1:1. */
    if (fabsf(scale - 1.0f) < 0.03f) {
        *out_w = LOGO_SRC_W;
        *out_h = LOGO_SRC_H;
        size_t sz = (size_t)LOGO_SRC_W * (size_t)LOGO_SRC_H * 4;
        uint8_t *copy = malloc(sz);
        if (copy)
            memcpy(copy, g_logo_src, sz);
        return copy;
    }

    int dw = (int)lroundf((float)LOGO_SRC_W * scale);
    int dh = (int)lroundf((float)LOGO_SRC_H * scale);
    if (dw < 16) dw = 16;
    if (dh < 16) dh = 16;
    *out_w = dw;
    *out_h = dh;

    uint8_t *dst = calloc((size_t)dw * (size_t)dh, 4);
    if (!dst)
        return NULL;

    float sx_ratio = (float)LOGO_SRC_W / (float)dw;
    float sy_ratio = (float)LOGO_SRC_H / (float)dh;

    for (int y = 0; y < dh; y++) {
        float sy = ((float)y + 0.5f) * sy_ratio - 0.5f;
        int y0 = (int)floorf(sy);
        float fy = sy - (float)y0;
        int y1 = y0 + 1;
        if (y0 < 0) y0 = 0;
        if (y1 >= LOGO_SRC_H) y1 = LOGO_SRC_H - 1;
        if (y0 >= LOGO_SRC_H) y0 = LOGO_SRC_H - 1;

        for (int x = 0; x < dw; x++) {
            float sx = ((float)x + 0.5f) * sx_ratio - 0.5f;
            int x0 = (int)floorf(sx);
            float fx = sx - (float)x0;
            int x1 = x0 + 1;
            if (x0 < 0) x0 = 0;
            if (x1 >= LOGO_SRC_W) x1 = LOGO_SRC_W - 1;
            if (x0 >= LOGO_SRC_W) x0 = LOGO_SRC_W - 1;

            const uint8_t *p00 = g_logo_src + ((size_t)y0 * LOGO_SRC_W + x0) * 4;
            const uint8_t *p10 = g_logo_src + ((size_t)y0 * LOGO_SRC_W + x1) * 4;
            const uint8_t *p01 = g_logo_src + ((size_t)y1 * LOGO_SRC_W + x0) * 4;
            const uint8_t *p11 = g_logo_src + ((size_t)y1 * LOGO_SRC_W + x1) * 4;

            float w00 = (1.0f - fx) * (1.0f - fy);
            float w10 = fx * (1.0f - fy);
            float w01 = (1.0f - fx) * fy;
            float w11 = fx * fy;

            uint8_t *o = dst + ((size_t)y * (size_t)dw + (size_t)x) * 4;
            for (int c = 0; c < 4; c++) {
                float v = p00[c] * w00 + p10[c] * w10 + p01[c] * w01 + p11[c] * w11;
                int iv = (int)(v + 0.5f);
                o[c] = (uint8_t)(iv < 0 ? 0 : (iv > 255 ? 255 : iv));
            }
        }
    }
    return dst;
}

/* ------------------------------------------------------------------------- */
/* Display backend structures (DRM KMS + fbdev fallback)                     */
/* ------------------------------------------------------------------------- */

struct dumb_buf {
    uint32_t handle;
    uint32_t fb_id;
    uint32_t pitch;
    uint64_t size;
    uint8_t *map;
    int      logo_fade_q8; /* cached fade_q8 already drawn into this buffer */
};

struct drm_output {
    uint32_t                connector_id;
    uint32_t                crtc_id;
    struct drm_mode_modeinfo mode;
    int                     width;
    int                     height;
    struct dumb_buf         bufs[2];
    int                     front;
    bool                    crtc_set;

    /* Pre-scaled logo & layout metrics for this output */
    uint8_t *logo_px;
    int      logo_w, logo_h;
    int      logo_x, logo_y;
    int      bar_x, bar_y, bar_w, bar_h;
};

struct drm_state {
    int               fd;
    char              card_path[64];
    char              driver_name[64];
    bool              is_placeholder;
    int               num_outputs;
    struct drm_output outputs[MAX_OUTPUTS];
};

struct fb_state {
    int      fd;
    uint8_t *map;
    size_t   size;
    int      width;
    int      height;
    int      stride;
    int      bpp;
    int      r_off, g_off, b_off;
    int      logo_fade_q8;

    uint8_t *logo_px;
    int      logo_w, logo_h;
    int      logo_x, logo_y;
    int      bar_x, bar_y, bar_w, bar_h;
};

static struct drm_state g_drm = { .fd = -1 };
static struct fb_state  g_fb  = { .fd = -1 };

/* ------------------------------------------------------------------------- */
/* Anti-aliased SDF rounded pill + fast XRGB8888 / fbdev renderer            */
/* ------------------------------------------------------------------------- */

static inline float pill_coverage(float px, float py, float x0, float y0, float w, float h) {
    float r = h * 0.5f;
    if (w < h) w = h;
    float cx = px;
    if (cx < x0 + r) cx = x0 + r;
    else if (cx > x0 + w - r) cx = x0 + w - r;
    float cy = y0 + r;
    float dx = px - cx;
    float dy = py - cy;
    float d = sqrtf(dx * dx + dy * dy) - r;
    float cov = 0.5f - d;
    return cov <= 0.0f ? 0.0f : (cov >= 1.0f ? 1.0f : cov);
}

static void setup_layout(int w, int h, uint8_t **logo_px, int *lw, int *lh,
                         int *lx, int *ly, int *bx, int *by, int *bw, int *bh) {
    float scale = clampf((float)h / 1080.0f, 0.60f, 2.0f);
    *logo_px = scale_logo(scale, lw, lh);
    *lx = (w - *lw) / 2;
    *ly = (int)lroundf((float)h * 0.44f - (float)(*lh) * 0.5f);
    if (*ly < 8) *ly = 8;

    *bw = (int)lroundf(220.0f * scale);
    *bh = (int)lroundf(5.0f * scale);
    if (*bh < 4) *bh = 4;
    if (*bw > w - 40) *bw = w - 40;
    *bx = (w - *bw) / 2;
    *by = (int)lroundf((float)h * 0.68f);
    if (*by + *bh + 8 > h) *by = h - *bh - 8;
}

static void render_xrgb8888(uint8_t *buf, uint32_t pitch, int w, int h,
                            const uint8_t *logo_px, int lw, int lh, int lx, int ly,
                            int bx, int by, int bw, int bh,
                            int *cached_logo_fade_q8,
                            float fade, float progress, float fill_pulse) {
    int fade_q8 = (int)lroundf(clampf(fade, 0.0f, 1.0f) * 255.0f);

    /* 1. Blit premultiplied logo only if fade changed since this buffer's last draw */
    if (logo_px && *cached_logo_fade_q8 != fade_q8) {
        int y0 = ly < 0 ? 0 : ly;
        int y1 = ly + lh > h ? h : ly + lh;
        int x0 = lx < 0 ? 0 : lx;
        int x1 = lx + lw > w ? w : lx + lw;
        for (int y = y0; y < y1; y++) {
            uint32_t *row = (uint32_t *)(buf + (size_t)y * pitch);
            const uint8_t *src_row = logo_px + (size_t)(y - ly) * (size_t)lw * 4;
            for (int x = x0; x < x1; x++) {
                const uint8_t *s = src_row + (size_t)(x - lx) * 4;
                if (s[3] == 0) {
                    row[x] = 0;
                    continue;
                }
                uint32_t r = ((uint32_t)s[0] * (uint32_t)fade_q8 + 127u) / 255u;
                uint32_t g = ((uint32_t)s[1] * (uint32_t)fade_q8 + 127u) / 255u;
                uint32_t b = ((uint32_t)s[2] * (uint32_t)fade_q8 + 127u) / 255u;
                row[x] = (r << 16) | (g << 8) | b;
            }
        }
        *cached_logo_fade_q8 = fade_q8;
    }

    /* 2. Draw anti-aliased rounded pill progress bar */
    float p = clampf(progress, 0.02f, 1.0f);
    float fill_w = (float)bw * p;
    if (fill_w < (float)bh) fill_w = (float)bh;

    float fill_alpha = clampf(fade * fill_pulse, 0.0f, 1.0f);
    int ry0 = by - 1 < 0 ? 0 : by - 1;
    int ry1 = by + bh + 1 > h ? h : by + bh + 1;
    int rx0 = bx - 1 < 0 ? 0 : bx - 1;
    int rx1 = bx + bw + 1 > w ? w : bx + bw + 1;

    for (int y = ry0; y < ry1; y++) {
        uint32_t *row = (uint32_t *)(buf + (size_t)y * pitch);
        float py = (float)y + 0.5f;
        for (int x = rx0; x < rx1; x++) {
            float px = (float)x + 0.5f;
            float tcov = pill_coverage(px, py, (float)bx, (float)by, (float)bw, (float)bh);
            if (tcov <= 0.0f) {
                row[x] = 0;
                continue;
            }
            float fcov = pill_coverage(px, py, (float)bx, (float)by, fill_w, (float)bh);

            /* Track color: subtle dark gray #2E2E32 */
            float tr = 46.0f * fade * tcov;
            float tg = 46.0f * fade * tcov;
            float tb = 50.0f * fade * tcov;

            /* Fill color: crisp soft white #F5F5F8 over track */
            float fa = fill_alpha * fcov;
            float r = tr * (1.0f - fa) + 245.0f * fa;
            float g = tg * (1.0f - fa) + 245.0f * fa;
            float b = tb * (1.0f - fa) + 248.0f * fa;

            uint32_t ir = (uint32_t)(r + 0.5f);
            uint32_t ig = (uint32_t)(g + 0.5f);
            uint32_t ib = (uint32_t)(b + 0.5f);
            if (ir > 255) ir = 255;
            if (ig > 255) ig = 255;
            if (ib > 255) ib = 255;
            row[x] = (ir << 16) | (ig << 8) | ib;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* DRM/KMS management (pure kernel ioctls, multi-output, hotplug-safe)       */
/* ------------------------------------------------------------------------- */

static bool drm_get_driver_name(int fd, char *out, size_t out_sz) {
    struct drm_version ver;
    memset(&ver, 0, sizeof(ver));
    if (drm_ioctl(fd, DRM_IOCTL_VERSION, &ver) != 0)
        return false;
    size_t n = ver.name_len;
    if (n >= out_sz) n = out_sz - 1;
    memset(&ver, 0, sizeof(ver));
    ver.name_len = n;
    ver.name = out;
    if (drm_ioctl(fd, DRM_IOCTL_VERSION, &ver) != 0)
        return false;
    out[n] = '\0';
    return true;
}

static bool is_placeholder_driver(const char *drv) {
    return strcmp(drv, "simpledrm") == 0 ||
           strcmp(drv, "efifb") == 0 ||
           strcmp(drv, "vesafb") == 0 ||
           strcmp(drv, "ofdrm") == 0;
}

static void drm_destroy_output(int fd, struct drm_output *o, bool retain_fb) {
    for (int i = 0; i < 2; i++) {
        if (o->bufs[i].map && o->bufs[i].map != MAP_FAILED) {
            munmap(o->bufs[i].map, o->bufs[i].size);
            o->bufs[i].map = NULL;
        }
        if (!retain_fb && fd >= 0) {
            if (o->bufs[i].fb_id) {
                uint32_t fbid = o->bufs[i].fb_id;
                drm_ioctl(fd, DRM_IOCTL_MODE_RMFB, &fbid);
            }
            if (o->bufs[i].handle) {
                struct drm_mode_destroy_dumb dd = { .handle = o->bufs[i].handle };
                drm_ioctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &dd);
            }
        }
        o->bufs[i].fb_id = 0;
        o->bufs[i].handle = 0;
    }
    free(o->logo_px);
    o->logo_px = NULL;
}

static void drm_close_all(bool retain_fb) {
    if (g_drm.fd < 0)
        return;
    for (int i = 0; i < g_drm.num_outputs; i++)
        drm_destroy_output(g_drm.fd, &g_drm.outputs[i], retain_fb);
    g_drm.num_outputs = 0;
    drm_ioctl(g_drm.fd, DRM_IOCTL_DROP_MASTER, NULL);
    close(g_drm.fd);
    g_drm.fd = -1;
    g_drm.card_path[0] = '\0';
    g_drm.driver_name[0] = '\0';
    g_drm.is_placeholder = false;
}

static bool drm_create_dumb(int fd, int w, int h, struct dumb_buf *b) {
    memset(b, 0, sizeof(*b));
    b->logo_fade_q8 = -1;

    struct drm_mode_create_dumb creq;
    memset(&creq, 0, sizeof(creq));
    creq.width = (uint32_t)w;
    creq.height = (uint32_t)h;
    creq.bpp = 32;
    if (drm_ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &creq) != 0)
        return false;

    b->handle = creq.handle;
    b->pitch = creq.pitch;
    b->size = creq.size;

    struct drm_mode_fb_cmd fbreq;
    memset(&fbreq, 0, sizeof(fbreq));
    fbreq.width = (uint32_t)w;
    fbreq.height = (uint32_t)h;
    fbreq.pitch = b->pitch;
    fbreq.bpp = 32;
    fbreq.depth = 24;
    fbreq.handle = b->handle;
    if (drm_ioctl(fd, DRM_IOCTL_MODE_ADDFB, &fbreq) != 0) {
        struct drm_mode_destroy_dumb dd = { .handle = b->handle };
        drm_ioctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &dd);
        b->handle = 0;
        return false;
    }
    b->fb_id = fbreq.fb_id;

    struct drm_mode_map_dumb mreq;
    memset(&mreq, 0, sizeof(mreq));
    mreq.handle = b->handle;
    if (drm_ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &mreq) != 0)
        goto fail;

    b->map = mmap(NULL, b->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)mreq.offset);
    if (b->map == MAP_FAILED) {
        b->map = NULL;
        goto fail;
    }
    memset(b->map, 0, b->size);
    return true;

fail:
    if (b->fb_id) {
        uint32_t fbid = b->fb_id;
        drm_ioctl(fd, DRM_IOCTL_MODE_RMFB, &fbid);
        b->fb_id = 0;
    }
    if (b->handle) {
        struct drm_mode_destroy_dumb dd = { .handle = b->handle };
        drm_ioctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &dd);
        b->handle = 0;
    }
    return false;
}

/* Lightweight check (without disturbing current card) whether a real GPU card
 * has at least one connected output with modes ready. */
static bool drm_probe_real_ready(char *ready_path, size_t path_sz) {
    for (int idx = 0; idx < 8; idx++) {
        char path[64];
        snprintf(path, sizeof(path), "/dev/dri/card%d", idx);
        if (g_drm.fd >= 0 && strcmp(g_drm.card_path, path) == 0)
            continue;

        int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;

        char drv[64] = {0};
        if (!drm_get_driver_name(fd, drv, sizeof(drv)) || is_placeholder_driver(drv)) {
            close(fd);
            continue;
        }

        struct drm_mode_card_res res;
        memset(&res, 0, sizeof(res));
        if (drm_ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0 ||
            res.count_connectors == 0 || res.count_crtcs == 0) {
            close(fd);
            continue;
        }

        uint32_t *conns = calloc(res.count_connectors, sizeof(uint32_t));
        uint32_t *crtcs = calloc(res.count_crtcs, sizeof(uint32_t));
        uint32_t *encs  = calloc(res.count_encoders ? res.count_encoders : 1, sizeof(uint32_t));
        uint32_t *fbs   = calloc(res.count_fbs ? res.count_fbs : 1, sizeof(uint32_t));
        bool found = false;

        if (conns && crtcs && encs && fbs) {
            res.connector_id_ptr = (uint64_t)(uintptr_t)conns;
            res.crtc_id_ptr      = (uint64_t)(uintptr_t)crtcs;
            res.encoder_id_ptr   = (uint64_t)(uintptr_t)encs;
            res.fb_id_ptr        = (uint64_t)(uintptr_t)fbs;
            if (drm_ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) == 0) {
                for (uint32_t i = 0; i < res.count_connectors && !found; i++) {
                    struct drm_mode_get_connector c;
                    memset(&c, 0, sizeof(c));
                    c.connector_id = conns[i];
                    if (drm_ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) == 0 &&
                        c.connection == 1 /* DRM_MODE_CONNECTED */ &&
                        c.count_modes > 0) {
                        found = true;
                    }
                }
            }
        }
        free(conns);
        free(crtcs);
        free(encs);
        free(fbs);
        close(fd);

        if (found) {
            snprintf(ready_path, path_sz, "%s", path);
            return true;
        }
    }
    return false;
}

static bool drm_try_open_card(const char *path, bool allow_placeholder) {
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0)
        return false;

    char drv[64] = {0};
    if (!drm_get_driver_name(fd, drv, sizeof(drv))) {
        close(fd);
        return false;
    }
    bool placeholder = is_placeholder_driver(drv);
    if (placeholder && !allow_placeholder) {
        close(fd);
        return false;
    }

    if (drm_ioctl(fd, DRM_IOCTL_SET_MASTER, NULL) != 0) {
        close(fd);
        return false;
    }

    struct drm_mode_card_res res;
    memset(&res, 0, sizeof(res));
    if (drm_ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0 ||
        res.count_connectors == 0 || res.count_crtcs == 0) {
        drm_ioctl(fd, DRM_IOCTL_DROP_MASTER, NULL);
        close(fd);
        return false;
    }

    uint32_t *conns = calloc(res.count_connectors, sizeof(uint32_t));
    uint32_t *crtcs = calloc(res.count_crtcs, sizeof(uint32_t));
    uint32_t *encs  = calloc(res.count_encoders ? res.count_encoders : 1, sizeof(uint32_t));
    uint32_t *fbs   = calloc(res.count_fbs ? res.count_fbs : 1, sizeof(uint32_t));
    if (!conns || !crtcs || !encs || !fbs) {
        free(conns); free(crtcs); free(encs); free(fbs);
        drm_ioctl(fd, DRM_IOCTL_DROP_MASTER, NULL);
        close(fd);
        return false;
    }

    res.connector_id_ptr = (uint64_t)(uintptr_t)conns;
    res.crtc_id_ptr      = (uint64_t)(uintptr_t)crtcs;
    res.encoder_id_ptr   = (uint64_t)(uintptr_t)encs;
    res.fb_id_ptr        = (uint64_t)(uintptr_t)fbs;

    if (drm_ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0) {
        free(conns); free(crtcs); free(encs); free(fbs);
        drm_ioctl(fd, DRM_IOCTL_DROP_MASTER, NULL);
        close(fd);
        return false;
    }

    uint32_t used_crtc_mask = 0;
    int num_out = 0;
    struct drm_output outputs[MAX_OUTPUTS];
    memset(outputs, 0, sizeof(outputs));

    for (uint32_t i = 0; i < res.count_connectors && num_out < MAX_OUTPUTS; i++) {
        struct drm_mode_get_connector c;
        memset(&c, 0, sizeof(c));
        c.connector_id = conns[i];
        if (drm_ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) != 0)
            continue;
        if (c.connection != 1 /* DRM_MODE_CONNECTED */ || c.count_modes == 0)
            continue;

        struct drm_mode_modeinfo *modes = calloc(c.count_modes, sizeof(*modes));
        uint32_t *c_encs = calloc(c.count_encoders ? c.count_encoders : 1, sizeof(uint32_t));
        uint32_t *props = calloc(c.count_props ? c.count_props : 1, sizeof(uint32_t));
        uint64_t *prop_vals = calloc(c.count_props ? c.count_props : 1, sizeof(uint64_t));
        if (!modes || !c_encs || !props || !prop_vals) {
            free(modes); free(c_encs); free(props); free(prop_vals);
            continue;
        }
        c.modes_ptr = (uint64_t)(uintptr_t)modes;
        c.encoders_ptr = (uint64_t)(uintptr_t)c_encs;
        c.props_ptr = (uint64_t)(uintptr_t)props;
        c.prop_values_ptr = (uint64_t)(uintptr_t)prop_vals;
        if (drm_ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) != 0 || c.count_modes == 0) {
            free(modes); free(c_encs); free(props); free(prop_vals);
            continue;
        }

        uint32_t chosen_crtc = 0;
        int chosen_crtc_bit = -1;
        struct drm_mode_modeinfo chosen_mode;
        bool have_mode = false;

        /* Prefer existing active CRTC + mode to avoid modeset flicker. */
        if (c.encoder_id) {
            struct drm_mode_get_encoder enc;
            memset(&enc, 0, sizeof(enc));
            enc.encoder_id = c.encoder_id;
            if (drm_ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) == 0 && enc.crtc_id) {
                for (uint32_t ci = 0; ci < res.count_crtcs; ci++) {
                    if (crtcs[ci] == enc.crtc_id && !(used_crtc_mask & (1u << ci))) {
                        chosen_crtc = enc.crtc_id;
                        chosen_crtc_bit = (int)ci;
                        struct drm_mode_crtc crtc;
                        memset(&crtc, 0, sizeof(crtc));
                        crtc.crtc_id = chosen_crtc;
                        if (drm_ioctl(fd, DRM_IOCTL_MODE_GETCRTC, &crtc) == 0 &&
                            crtc.mode_valid && crtc.mode.hdisplay > 0 && crtc.mode.vdisplay > 0) {
                            chosen_mode = crtc.mode;
                            have_mode = true;
                        }
                        break;
                    }
                }
            }
        }

        /* Otherwise pick any available CRTC compatible with connector's encoders. */
        if (!chosen_crtc) {
            for (uint32_t ei = 0; ei < c.count_encoders && !chosen_crtc; ei++) {
                struct drm_mode_get_encoder enc;
                memset(&enc, 0, sizeof(enc));
                enc.encoder_id = c_encs[ei];
                if (drm_ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) != 0)
                    continue;
                for (uint32_t ci = 0; ci < res.count_crtcs; ci++) {
                    if ((enc.possible_crtcs & (1u << ci)) && !(used_crtc_mask & (1u << ci))) {
                        chosen_crtc = crtcs[ci];
                        chosen_crtc_bit = (int)ci;
                        break;
                    }
                }
            }
        }

        if (!have_mode) {
            chosen_mode = modes[0];
            for (uint32_t mi = 0; mi < c.count_modes; mi++) {
                if (modes[mi].type & DRM_MODE_TYPE_PREFERRED) {
                    chosen_mode = modes[mi];
                    break;
                }
            }
        }

        free(modes);
        free(c_encs);
        free(props);
        free(prop_vals);

        if (!chosen_crtc || chosen_mode.hdisplay == 0 || chosen_mode.vdisplay == 0)
            continue;

        struct drm_output *o = &outputs[num_out];
        o->connector_id = c.connector_id;
        o->crtc_id = chosen_crtc;
        o->mode = chosen_mode;
        o->width = chosen_mode.hdisplay;
        o->height = chosen_mode.vdisplay;

        if (!drm_create_dumb(fd, o->width, o->height, &o->bufs[0]) ||
            !drm_create_dumb(fd, o->width, o->height, &o->bufs[1])) {
            drm_destroy_output(fd, o, false);
            continue;
        }

        setup_layout(o->width, o->height, &o->logo_px, &o->logo_w, &o->logo_h,
                     &o->logo_x, &o->logo_y, &o->bar_x, &o->bar_y, &o->bar_w, &o->bar_h);

        used_crtc_mask |= (1u << chosen_crtc_bit);
        num_out++;
    }

    free(conns);
    free(crtcs);
    free(encs);
    free(fbs);

    if (num_out == 0) {
        drm_ioctl(fd, DRM_IOCTL_DROP_MASTER, NULL);
        close(fd);
        return false;
    }

    g_drm.fd = fd;
    snprintf(g_drm.card_path, sizeof(g_drm.card_path), "%s", path);
    snprintf(g_drm.driver_name, sizeof(g_drm.driver_name), "%s", drv);
    g_drm.is_placeholder = placeholder;
    g_drm.num_outputs = num_out;
    memcpy(g_drm.outputs, outputs, sizeof(outputs));
    return true;
}

static bool drm_open_best(void) {
    /* First pass: prefer real GPU drivers (nvidia-drm, amdgpu, i915, xe, virtio_gpu, etc.) */
    for (int i = 0; i < 8; i++) {
        char path[64];
        snprintf(path, sizeof(path), "/dev/dri/card%d", i);
        if (drm_try_open_card(path, false))
            return true;
    }
    /* Second pass: immediately draw on simpledrm so splash appears in <50ms! */
    for (int i = 0; i < 8; i++) {
        char path[64];
        snprintf(path, sizeof(path), "/dev/dri/card%d", i);
        if (drm_try_open_card(path, true))
            return true;
    }
    return false;
}

/* Returns false if the DRM device was hot-unplugged (ENODEV / EIO). */
static bool drm_render_frame(float fade, float progress, float fill_pulse) {
    if (g_drm.fd < 0 || g_drm.num_outputs == 0)
        return false;

    for (int i = 0; i < g_drm.num_outputs; i++) {
        struct drm_output *o = &g_drm.outputs[i];
        int back = o->crtc_set ? (1 - o->front) : 0;
        struct dumb_buf *b = &o->bufs[back];

        render_xrgb8888(b->map, b->pitch, o->width, o->height,
                        o->logo_px, o->logo_w, o->logo_h, o->logo_x, o->logo_y,
                        o->bar_x, o->bar_y, o->bar_w, o->bar_h,
                        &b->logo_fade_q8, fade, progress, fill_pulse);

        struct drm_mode_crtc crtc;
        memset(&crtc, 0, sizeof(crtc));
        crtc.crtc_id = o->crtc_id;
        crtc.fb_id = b->fb_id;
        crtc.set_connectors_ptr = (uint64_t)(uintptr_t)&o->connector_id;
        crtc.count_connectors = 1;
        crtc.mode = o->mode;
        crtc.mode_valid = 1;

        if (drm_ioctl(g_drm.fd, DRM_IOCTL_MODE_SETCRTC, &crtc) != 0) {
            if (errno == ENODEV || errno == EIO || errno == EBADF)
                return false;
            continue;
        }

        /* Flush damage for virtio-gpu / simpledrm / qxl drivers */
        struct drm_mode_fb_dirty_cmd dirty;
        memset(&dirty, 0, sizeof(dirty));
        dirty.fb_id = b->fb_id;
        drm_ioctl(g_drm.fd, DRM_IOCTL_MODE_DIRTYFB, &dirty);

        o->front = back;
        o->crtc_set = true;
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* /dev/fb0 fallback (when no DRM device exists yet)                         */
/* ------------------------------------------------------------------------- */

static void fb_close(void) {
    if (g_fb.map && g_fb.map != MAP_FAILED) {
        munmap(g_fb.map, g_fb.size);
        g_fb.map = NULL;
    }
    if (g_fb.fd >= 0) {
        close(g_fb.fd);
        g_fb.fd = -1;
    }
    free(g_fb.logo_px);
    g_fb.logo_px = NULL;
}

static bool fb_open(void) {
    int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fd < 0)
        return false;

    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) != 0 ||
        ioctl(fd, FBIOGET_FSCREENINFO, &finfo) != 0 ||
        vinfo.bits_per_pixel != 32 || vinfo.xres == 0 || vinfo.yres == 0) {
        close(fd);
        return false;
    }

    size_t sz = (size_t)finfo.line_length * (size_t)vinfo.yres;
    uint8_t *map = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        close(fd);
        return false;
    }
    memset(map, 0, sz);

    g_fb.fd = fd;
    g_fb.map = map;
    g_fb.size = sz;
    g_fb.width = (int)vinfo.xres;
    g_fb.height = (int)vinfo.yres;
    g_fb.stride = (int)finfo.line_length;
    g_fb.bpp = (int)vinfo.bits_per_pixel;
    g_fb.r_off = (int)vinfo.red.offset;
    g_fb.g_off = (int)vinfo.green.offset;
    g_fb.b_off = (int)vinfo.blue.offset;
    g_fb.logo_fade_q8 = -1;

    setup_layout(g_fb.width, g_fb.height, &g_fb.logo_px, &g_fb.logo_w, &g_fb.logo_h,
                 &g_fb.logo_x, &g_fb.logo_y, &g_fb.bar_x, &g_fb.bar_y, &g_fb.bar_w, &g_fb.bar_h);
    return true;
}

static void fb_render_frame(float fade, float progress, float fill_pulse) {
    if (g_fb.fd < 0 || !g_fb.map)
        return;
    render_xrgb8888(g_fb.map, (uint32_t)g_fb.stride, g_fb.width, g_fb.height,
                    g_fb.logo_px, g_fb.logo_w, g_fb.logo_h, g_fb.logo_x, g_fb.logo_y,
                    g_fb.bar_x, g_fb.bar_y, g_fb.bar_w, g_fb.bar_h,
                    &g_fb.logo_fade_q8, fade, progress, fill_pulse);
}

/* ------------------------------------------------------------------------- */
/* VT graphics mode & Esc escape hatch                                       */
/* ------------------------------------------------------------------------- */

static int            g_tty_fd = -1;
static struct termios g_saved_termios;
static bool           g_have_termios = false;
static bool           g_kd_graphics = false;

static void vt_clear_screen(int fd) {
    /* Hide cursor and clear VT1 screen + scrollback so even if KD_TEXT is
     * briefly restored during a VT1->VT2 autologin switch, fbcon paints pure black. */
    static const char seq[] = "\033[?25l\033[2J\033[3J\033[H";
    (void)write(fd, seq, sizeof(seq) - 1);
}

static void vt_enter_graphics(void) {
    if (g_tty_fd >= 0)
        return;

    int fd = open("/dev/tty1", O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return;
    g_tty_fd = fd;

    /* Switch to VT1 if needed */
    ioctl(g_tty_fd, VT_ACTIVATE, 1);
    vt_clear_screen(g_tty_fd);

    if (tcgetattr(g_tty_fd, &g_saved_termios) == 0) {
        g_have_termios = true;
        struct termios raw = g_saved_termios;
        raw.c_lflag &= (tcflag_t)~(ICANON | ECHO | ECHOE | ECHOK | ECHONL | ISIG);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        tcsetattr(g_tty_fd, TCSANOW, &raw);
    }

    if (ioctl(g_tty_fd, KDSETMODE, KD_GRAPHICS) == 0)
        g_kd_graphics = true;
}

static void vt_leave_graphics(bool retain_splash) {
    if (g_tty_fd < 0)
        return;
    if (retain_splash) {
        /* Wipe anything systemd wrote to /dev/console (e.g. [FAILED] lines)
         * while keeping KD_GRAPHICS intact for cutefish-dm. */
        vt_clear_screen(g_tty_fd);
    }
    if (g_have_termios) {
        tcsetattr(g_tty_fd, TCSANOW, &g_saved_termios);
        g_have_termios = false;
    }
    if (!retain_splash) {
        static const char show_cur[] = "\033[?25h";
        (void)write(g_tty_fd, show_cur, sizeof(show_cur) - 1);
        if (g_kd_graphics) {
            ioctl(g_tty_fd, KDSETMODE, KD_TEXT);
            g_kd_graphics = false;
        }
    }
    close(g_tty_fd);
    g_tty_fd = -1;
}

static bool vt_check_escape_key(void) {
    if (g_tty_fd < 0)
        return false;
    uint8_t buf[16];
    ssize_t n = read(g_tty_fd, buf, sizeof(buf));
    if (n == 1 && buf[0] == 0x1b) {
        /* Distinguish bare Esc from arrow/function escape sequences (ESC [ ...). */
        struct pollfd p = { .fd = g_tty_fd, .events = POLLIN };
        if (poll(&p, 1, 10) == 0)
            return true;
        (void)read(g_tty_fd, buf, sizeof(buf));
    }
    return false;
}

/* ------------------------------------------------------------------------- */
/* Kernel command line checks                                                */
/* ------------------------------------------------------------------------- */

static bool cmdline_has_token(const char *cmdline, const char *tok) {
    size_t tlen = strlen(tok);
    const char *p = cmdline;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        const char *start = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if ((size_t)(p - start) == tlen && memcmp(start, tok, tlen) == 0)
            return true;
    }
    return false;
}

static bool should_run_splash(bool is_shutdown) {
    int fd = open("/proc/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return true;
    char buf[4096];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return true;
    buf[n] = '\0';

    if (cmdline_has_token(buf, "nosplash") ||
        cmdline_has_token(buf, "lirio.splash=0") ||
        cmdline_has_token(buf, "plymouth.enable=0"))
        return false;

    if (is_shutdown)
        return true;

    return cmdline_has_token(buf, "splash");
}

/* ------------------------------------------------------------------------- */
/* Unix IPC client & server (/run/lirio-splash.sock)                         */
/* ------------------------------------------------------------------------- */

static int ipc_send_cmd(const char *cmd, char *reply, size_t reply_sz, int timeout_ms) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", g_sock_path);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }

    size_t len = strlen(cmd);
    if (write(fd, cmd, len) != (ssize_t)len) {
        close(fd);
        return -1;
    }

    struct pollfd pfd = { .fd = fd, .events = POLLIN };
    if (poll(&pfd, 1, timeout_ms) <= 0) {
        close(fd);
        return -1;
    }

    char tmp[128];
    ssize_t n = read(fd, tmp, sizeof(tmp) - 1);
    close(fd);
    if (n <= 0)
        return -1;
    tmp[n] = '\0';
    if (reply && reply_sz > 0) {
        size_t copy_len = (size_t)n < reply_sz - 1 ? (size_t)n : reply_sz - 1;
        memcpy(reply, tmp, copy_len);
        reply[copy_len] = '\0';
    }
    return 0;
}

static int ipc_listen(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;

    unlink(g_sock_path);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", g_sock_path);

    umask(0077);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    chmod(g_sock_path, 0600);
    if (listen(fd, 16) != 0) {
        close(fd);
        unlink(g_sock_path);
        return -1;
    }
    return fd;
}

/* ------------------------------------------------------------------------- */
/* inotify watch on /dev and /dev/dri for GPU driver hotplug                 */
/* ------------------------------------------------------------------------- */

struct hotplug_watch {
    int fd;
    int wd_dev;
    int wd_dri;
};

static void hotplug_init(struct hotplug_watch *hw) {
    hw->fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    hw->wd_dev = -1;
    hw->wd_dri = -1;
    if (hw->fd >= 0) {
        hw->wd_dev = inotify_add_watch(hw->fd, "/dev", IN_CREATE | IN_MOVED_TO);
        hw->wd_dri = inotify_add_watch(hw->fd, "/dev/dri", IN_CREATE | IN_DELETE | IN_ATTRIB);
    }
}

static bool hotplug_drain(struct hotplug_watch *hw) {
    if (hw->fd < 0)
        return false;
    char buf[1024] __attribute__((aligned(8)));
    bool changed = false;
    for (;;) {
        ssize_t n = read(hw->fd, buf, sizeof(buf));
        if (n <= 0)
            break;
        changed = true;
    }
    if (changed && hw->wd_dri < 0)
        hw->wd_dri = inotify_add_watch(hw->fd, "/dev/dri", IN_CREATE | IN_DELETE | IN_ATTRIB);
    return changed;
}

static void hotplug_close(struct hotplug_watch *hw) {
    if (hw->fd >= 0) {
        close(hw->fd);
        hw->fd = -1;
    }
}

/* ------------------------------------------------------------------------- */
/* Daemon main loop                                                          */
/* ------------------------------------------------------------------------- */

static volatile sig_atomic_t g_sig_quit = 0;

static void on_term_signal(int sig) {
    (void)sig;
    g_sig_quit = 1;
}

static bool ensure_display(double *last_probe, bool force_probe) {
    double t = now_sec();

    /* Case 1: Already running on a real GPU DRM card -> nothing to do. */
    if (g_drm.fd >= 0 && !g_drm.is_placeholder)
        return false;

    /* Throttle probing to avoid spinning when driver firmware is loading. */
    if (!force_probe && (t - *last_probe) < 0.08)
        return false;
    *last_probe = t;

    /* Case 2: Running on simpledrm placeholder -> seamlessly upgrade as soon as
     * nvidia-drm / amdgpu / i915 / xe exposes a connected display. */
    if (g_drm.fd >= 0 && g_drm.is_placeholder) {
        char real_path[64];
        if (drm_probe_real_ready(real_path, sizeof(real_path))) {
            drm_close_all(false);
            if (!drm_try_open_card(real_path, false)) {
                /* Real card wasn't ready for master yet; fall back to whatever works. */
                drm_open_best();
            }
            return true;
        }
        return false;
    }

    /* Case 3: No DRM card open (either t=0 or simpledrm was evicted on ENODEV). */
    if (drm_open_best()) {
        fb_close();
        return true;
    }

    /* Case 4: Fallback to /dev/fb0 until DRM comes up. */
    if (g_fb.fd < 0 && fb_open())
        return true;

    return false;
}

static int run_daemon(bool is_shutdown, bool no_fork, char *argv0) {
    if (!should_run_splash(is_shutdown))
        return 0;

    /* If a daemon is already alive (e.g. started in initramfs), handle idempotently. */
    char rep[64];
    if (ipc_send_cmd("PING\n", rep, sizeof(rep), 200) == 0) {
        if (is_shutdown)
            ipc_send_cmd("MODE shutdown\n", rep, sizeof(rep), 200);
        return 0;
    }

    int ready_pipe[2] = { -1, -1 };
    if (!no_fork) {
        if (pipe2(ready_pipe, O_CLOEXEC) != 0)
            return 1;
        pid_t pid = fork();
        if (pid < 0)
            return 1;
        if (pid > 0) {
            close(ready_pipe[1]);
            struct pollfd p = { .fd = ready_pipe[0], .events = POLLIN };
            if (poll(&p, 1, 500) > 0) {
                char b;
                (void)read(ready_pipe[0], &b, 1);
            }
            close(ready_pipe[0]);
            return 0;
        }
        close(ready_pipe[0]);
        setsid();
        /* Mark argv[0][0] = '@' per systemd Root Storage Daemon spec so systemd
         * keeps us alive across switch_root and during final shutdown. */
        if (argv0 && argv0[0] != '\0')
            argv0[0] = '@';
        prctl(PR_SET_NAME, "lirio-splash", 0, 0, 0);
        if (chdir("/") != 0) { /* ignore */ }
        int nullfd = open("/dev/null", O_RDWR);
        if (nullfd >= 0) {
            dup2(nullfd, STDIN_FILENO);
            dup2(nullfd, STDOUT_FILENO);
            dup2(nullfd, STDERR_FILENO);
            if (nullfd > 2) close(nullfd);
        }
    }

    signal(SIGPIPE, SIG_IGN);
    if (is_shutdown) {
        signal(SIGTERM, SIG_IGN);
        signal(SIGHUP, SIG_IGN);
        signal(SIGINT, SIG_IGN);
    } else {
        signal(SIGTERM, on_term_signal);
        signal(SIGINT, on_term_signal);
    }

    if (!decode_logo_src()) {
        if (ready_pipe[1] >= 0) close(ready_pipe[1]);
        return 1;
    }

    int sock_fd = ipc_listen();
    if (sock_fd < 0) {
        if (ready_pipe[1] >= 0) close(ready_pipe[1]);
        return 1;
    }

    struct hotplug_watch hw;
    hotplug_init(&hw);

    vt_enter_graphics();

    double start_t = now_sec();
    double last_probe = 0.0;
    ensure_display(&last_probe, true);

    float fade = 0.0f;
    float progress = is_shutdown ? 1.0f : 0.06f;
    float target_progress = progress;
    bool  has_service_progress = false;
    bool  running = true;
    bool  retain_on_exit = false;
    int   quit_client_fd = -1;

    /* Render first frame before signalling parent ready (non-blocking if display
     * is still probing — parent only waits up to 500ms). */
    if (g_drm.fd >= 0)
        drm_render_frame(0.05f, progress, 1.0f);
    else if (g_fb.fd >= 0)
        fb_render_frame(0.05f, progress, 1.0f);

    if (ready_pipe[1] >= 0) {
        char ok = 1;
        (void)write(ready_pipe[1], &ok, 1);
        close(ready_pipe[1]);
        ready_pipe[1] = -1;
    }

    double last_frame = now_sec();
    float  drawn_fade = -1.0f;
    float  drawn_progress = -1.0f;
    float  drawn_pulse = -1.0f;
    bool   needs_redraw = true;

    while (running && !g_sig_quit) {
        struct pollfd pfds[3];
        int nfds = 0;

        pfds[nfds].fd = sock_fd;
        pfds[nfds].events = POLLIN;
        int idx_sock = nfds++;

        int idx_hw = -1;
        if (hw.fd >= 0) {
            pfds[nfds].fd = hw.fd;
            pfds[nfds].events = POLLIN;
            idx_hw = nfds++;
        }

        int idx_tty = -1;
        if (!is_shutdown && g_tty_fd >= 0) {
            pfds[nfds].fd = g_tty_fd;
            pfds[nfds].events = POLLIN;
            idx_tty = nfds++;
        }

        /* Target ~60 FPS (16ms frame pacing) */
        int pr = poll(pfds, (nfds_t)nfds, 16);
        bool hotplug_event = false;

        if (pr > 0) {
            if (idx_hw >= 0 && (pfds[idx_hw].revents & POLLIN))
                hotplug_event = hotplug_drain(&hw);

            if (idx_tty >= 0 && (pfds[idx_tty].revents & POLLIN)) {
                if (vt_check_escape_key()) {
                    retain_on_exit = false;
                    running = false;
                    break;
                }
            }

            if (pfds[idx_sock].revents & POLLIN) {
                for (;;) {
                    int cfd = accept4(sock_fd, NULL, NULL, SOCK_CLOEXEC);
                    if (cfd < 0)
                        break;
                    struct pollfd cp = { .fd = cfd, .events = POLLIN };
                    char cmd[256];
                    ssize_t n = 0;
                    if (poll(&cp, 1, 100) > 0)
                        n = read(cfd, cmd, sizeof(cmd) - 1);
                    if (n > 0) {
                        cmd[n] = '\0';
                        while (n > 0 && (cmd[n - 1] == '\n' || cmd[n - 1] == '\r'))
                            cmd[--n] = '\0';

                        if (strcmp(cmd, "PING") == 0) {
                            (void)write(cfd, "PONG\n", 5);
                            close(cfd);
                        } else if (strncmp(cmd, "PROGRESS ", 9) == 0) {
                            int pct = atoi(cmd + 9);
                            if (pct < 0) pct = 0;
                            if (pct > 100) pct = 100;
                            float p = (float)pct / 100.0f;
                            has_service_progress = true;
                            if (p > target_progress)
                                target_progress = p;
                            (void)write(cfd, "OK\n", 3);
                            close(cfd);
                        } else if (strncmp(cmd, "MODE ", 5) == 0) {
                            if (strcmp(cmd + 5, "shutdown") == 0) {
                                is_shutdown = true;
                                signal(SIGTERM, SIG_IGN);
                                signal(SIGHUP, SIG_IGN);
                                progress = 1.0f;
                                target_progress = 1.0f;
                            } else {
                                is_shutdown = false;
                            }
                            (void)write(cfd, "OK\n", 3);
                            close(cfd);
                        } else if (strncmp(cmd, "NEWROOT ", 8) == 0) {
                            const char *nr = cmd + 8;
                            if (chdir(nr) == 0 && chroot(".") == 0) {
                                /* Refresh inotify watches inside the new root's /dev */
                                hotplug_close(&hw);
                                hotplug_init(&hw);
                                (void)write(cfd, "OK\n", 3);
                            } else {
                                (void)write(cfd, "ERR\n", 4);
                            }
                            close(cfd);
                        } else if (strcmp(cmd, "QUIT_RETAIN") == 0) {
                            retain_on_exit = true;
                            running = false;
                            quit_client_fd = cfd; /* reply AFTER dropping DRM master! */
                            break;
                        } else if (strcmp(cmd, "QUIT") == 0) {
                            retain_on_exit = false;
                            running = false;
                            quit_client_fd = cfd;
                            break;
                        } else {
                            (void)write(cfd, "OK\n", 3);
                            close(cfd);
                        }
                    } else {
                        close(cfd);
                    }
                }
            }
        }

        if (!running)
            break;

        double t = now_sec();
        double elapsed = t - start_t;

        /* Safety timeout in boot mode so a broken DM never traps the user. */
        if (!is_shutdown && elapsed > BOOT_TIMEOUT_SEC) {
            retain_on_exit = false;
            break;
        }

        if (ensure_display(&last_probe, hotplug_event))
            needs_redraw = true;

        double dt = t - last_frame;
        if (dt < 0.014)
            continue;
        last_frame = t;

        /* Ease-out cubic fade-in over ~0.35s */
        float fade_dur = is_shutdown ? 0.25f : 0.35f;
        float ft = clampf((float)(elapsed / fade_dur), 0.0f, 1.0f);
        float inv = 1.0f - ft;
        fade = 1.0f - inv * inv * inv;

        float fill_pulse = 1.0f;
        if (is_shutdown) {
            progress = 1.0f;
            fill_pulse = 0.45f + 0.45f * (0.5f + 0.5f * sinf((float)elapsed * 3.2f));
        } else {
            if (!has_service_progress) {
                /* Gentle asymptotic pacing up to 24% before systemd reports NJobs */
                float paced = 0.06f + 0.18f * ((float)elapsed / ((float)elapsed + 2.5f));
                if (paced > target_progress)
                    target_progress = paced;
            }
            if (progress < target_progress) {
                float step = (target_progress - progress) * clampf((float)dt * 11.0f, 0.08f, 0.5f);
                progress += step;
                if (target_progress - progress < 0.002f)
                    progress = target_progress;
            }
        }

        if (!needs_redraw &&
            fabsf(fade - drawn_fade) < 0.002f &&
            fabsf(progress - drawn_progress) < 0.0005f &&
            fabsf(fill_pulse - drawn_pulse) < 0.002f) {
            continue;
        }

        if (g_drm.fd >= 0) {
            if (!drm_render_frame(fade, progress, fill_pulse)) {
                /* DRM card was hot-unplugged (e.g. simpledrm evicted by nvidia-drm).
                 * Drop dead fd and immediately probe for the new real GPU card! */
                drm_close_all(false);
                needs_redraw = true;
                ensure_display(&last_probe, true);
            } else {
                drawn_fade = fade;
                drawn_progress = progress;
                drawn_pulse = fill_pulse;
                needs_redraw = false;
            }
        } else if (g_fb.fd >= 0) {
            fb_render_frame(fade, progress, fill_pulse);
            drawn_fade = fade;
            drawn_progress = progress;
            drawn_pulse = fill_pulse;
            needs_redraw = false;
        }
    }

    /* Final 100% frame before releasing display on --retain-splash */
    bool linger_drm = false;
    if (retain_on_exit) {
        if (g_drm.fd >= 0 && g_drm.num_outputs > 0) {
            drm_render_frame(1.0f, 1.0f, 1.0f);
            /* Drop DRM master so cutefish-compositor acquires master immediately
             * with zero EBUSY, while keeping g_drm.fd open (non-master) so the
             * kernel does NOT run drm_fb_release() and blank the CRTC before the
             * compositor flips its very first frame onto the display! */
            drm_ioctl(g_drm.fd, DRM_IOCTL_DROP_MASTER, NULL);
            for (int i = 0; i < g_drm.num_outputs; i++) {
                struct drm_output *o = &g_drm.outputs[i];
                for (int j = 0; j < 2; j++) {
                    if (o->bufs[j].map && o->bufs[j].map != MAP_FAILED) {
                        munmap(o->bufs[j].map, o->bufs[j].size);
                        o->bufs[j].map = NULL;
                    }
                }
                free(o->logo_px);
                o->logo_px = NULL;
            }
            linger_drm = true;
        } else if (g_fb.fd >= 0) {
            fb_render_frame(1.0f, 1.0f, 1.0f);
        }
    }

    if (!linger_drm)
        drm_close_all(false);
    fb_close();
    vt_leave_graphics(retain_on_exit);
    hotplug_close(&hw);

    if (sock_fd >= 0)
        close(sock_fd);
    unlink(g_sock_path);
    free(g_logo_src);
    g_logo_src = NULL;

    /* Synchronous ack to caller AFTER DRM master is 100% released. */
    if (quit_client_fd >= 0) {
        (void)write(quit_client_fd, "OK\n", 3);
        close(quit_client_fd);
    }

    /* Hold the non-master DRM fd open so our 100% splash FB stays scanned out
     * on the CRTC until cutefish-compositor flips its own framebuffer (6s max). */
    if (linger_drm && g_drm.fd >= 0) {
        double deadline = now_sec() + 6.0;
        while (!g_sig_quit && now_sec() < deadline) {
            bool replaced = false;
            for (int i = 0; i < g_drm.num_outputs; i++) {
                struct drm_output *o = &g_drm.outputs[i];
                uint32_t our_fb = o->bufs[o->front].fb_id;
                struct drm_mode_crtc crtc;
                memset(&crtc, 0, sizeof(crtc));
                crtc.crtc_id = o->crtc_id;
                if (drm_ioctl(g_drm.fd, DRM_IOCTL_MODE_GETCRTC, &crtc) != 0) {
                    if (errno == ENODEV || errno == EIO)
                        replaced = true;
                    continue;
                }
                if (crtc.fb_id != 0 && crtc.fb_id != our_fb) {
                    replaced = true;
                    break;
                }
            }
            if (replaced) {
                usleep(150000);
                break;
            }
            usleep(50000);
        }
        close(g_drm.fd);
        g_drm.fd = -1;
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* CLI entry point (native + Plymouth-compatible subcommands)                */
/* ------------------------------------------------------------------------- */

static void usage(void) {
    printf("lirio-splash %s — Native DRM/KMS boot splash for Lírio Linux\n"
           "Usage:\n"
           "  lirio-splash --daemon [--mode=boot|shutdown|reboot|halt] [--no-fork]\n"
           "  lirio-splash --ping\n"
           "  lirio-splash update --status=progress:<0..100>\n"
           "  lirio-splash quit [--retain-splash]\n"
           "  lirio-splash change-mode --shutdown|--reboot|--boot-up\n",
           LIRIO_SPLASH_VERSION);
}

int main(int argc, char **argv) {
    bool daemon_mode = false;
    bool is_shutdown = false;
    bool no_fork = false;

    const char *prog = strrchr(argv[0], '/');
    prog = prog ? prog + 1 : argv[0];
    if (strcmp(prog, "lirio-splashd") == 0)
        daemon_mode = true;

    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--sock=", 7) == 0) {
            g_sock_path = argv[i] + 7;
        } else if (strcmp(argv[i], "--daemon") == 0 || strcmp(argv[i], "daemon") == 0) {
            daemon_mode = true;
        } else if (strcmp(argv[i], "--no-fork") == 0) {
            no_fork = true;
        } else if (strcmp(argv[i], "--mode=shutdown") == 0 ||
                   strcmp(argv[i], "--mode=reboot") == 0 ||
                   strcmp(argv[i], "--mode=halt") == 0 ||
                   strcmp(argv[i], "--shutdown") == 0 ||
                   strcmp(argv[i], "--reboot") == 0) {
            is_shutdown = true;
        } else if (strcmp(argv[i], "--mode=boot") == 0 ||
                   strcmp(argv[i], "--mode=boot-up") == 0) {
            is_shutdown = false;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage();
            return 0;
        } else if (strcmp(argv[i], "--version") == 0) {
            printf("lirio-splash %s\n", LIRIO_SPLASH_VERSION);
            return 0;
        }
    }

    if (daemon_mode)
        return run_daemon(is_shutdown, no_fork, argv[0]);

    char reply[64];
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ping") == 0 || strcmp(argv[i], "ping") == 0) {
            return ipc_send_cmd("PING\n", reply, sizeof(reply), 500) == 0 ? 0 : 1;
        }
        if (strcmp(argv[i], "quit") == 0 || strcmp(argv[i], "--quit") == 0) {
            bool retain = false;
            for (int j = i + 1; j < argc; j++) {
                if (strcmp(argv[j], "--retain-splash") == 0 || strcmp(argv[j], "--retain") == 0)
                    retain = true;
            }
            ipc_send_cmd(retain ? "QUIT_RETAIN\n" : "QUIT\n", reply, sizeof(reply), 2000);
            return 0;
        }
        if (strcmp(argv[i], "hide-splash") == 0 || strcmp(argv[i], "hide") == 0) {
            ipc_send_cmd("QUIT\n", reply, sizeof(reply), 2000);
            return 0;
        }
        if (strcmp(argv[i], "show-splash") == 0 || strcmp(argv[i], "show") == 0) {
            return ipc_send_cmd("PING\n", reply, sizeof(reply), 500) == 0 ? 0 : 1;
        }
        if (strcmp(argv[i], "change-mode") == 0) {
            bool sd = false;
            for (int j = i + 1; j < argc; j++) {
                if (strcmp(argv[j], "--shutdown") == 0 || strcmp(argv[j], "--reboot") == 0)
                    sd = true;
            }
            ipc_send_cmd(sd ? "MODE shutdown\n" : "MODE boot\n", reply, sizeof(reply), 500);
            return 0;
        }
        if (strcmp(argv[i], "newroot") == 0 && i + 1 < argc) {
            char msg[256];
            snprintf(msg, sizeof(msg), "NEWROOT %s\n", argv[i + 1]);
            return ipc_send_cmd(msg, reply, sizeof(reply), 2000) == 0 &&
                   strncmp(reply, "OK", 2) == 0 ? 0 : 1;
        }
        if (strcmp(argv[i], "update") == 0 || strncmp(argv[i], "--status=", 9) == 0 ||
            strcmp(argv[i], "progress") == 0) {
            int pct = -1;
            for (int j = i; j < argc; j++) {
                if (strncmp(argv[j], "--status=progress:", 18) == 0) {
                    pct = atoi(argv[j] + 18);
                } else if (strncmp(argv[j], "--progress=", 11) == 0) {
                    pct = atoi(argv[j] + 11);
                } else if (strcmp(argv[j], "progress") == 0 && j + 1 < argc) {
                    pct = atoi(argv[j + 1]);
                }
            }
            if (pct >= 0) {
                char msg[64];
                snprintf(msg, sizeof(msg), "PROGRESS %d\n", pct);
                ipc_send_cmd(msg, reply, sizeof(reply), 500);
            }
            return 0;
        }
    }

    usage();
    return 1;
}
