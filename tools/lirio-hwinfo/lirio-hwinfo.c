/*
 * lirio-hwinfo — Fast SMBIOS (Type 17 RAM speed/channels) + GPU probe.
 * Writes /run/lirio-hwinfo.env (mode 0644) at boot so unprivileged apps
 * (such as Settings -> About) can display GPU model, RAM speed and channels.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void trim(char *s)
{
    if (!s) return;
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
}

static int read_first_line(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    if (!fgets(buf, (int)cap, f)) {
        fclose(f);
        return 0;
    }
    fclose(f);
    trim(buf);
    return buf[0] != '\0';
}

static const char *smbios_string(const uint8_t *strtab, size_t max_len, uint8_t idx)
{
    if (idx == 0) return "";
    size_t pos = 0;
    uint8_t cur = 1;
    while (pos < max_len) {
        if (strtab[pos] == 0) break;
        const char *s = (const char *)(strtab + pos);
        size_t slen = strnlen(s, max_len - pos);
        if (cur == idx) return s;
        pos += slen + 1;
        cur++;
    }
    return "";
}

static const char *ram_type_name(uint8_t code)
{
    switch (code) {
    case 0x12: return "DDR";
    case 0x13: return "DDR2";
    case 0x18: return "DDR3";
    case 0x1A: return "DDR4";
    case 0x1D: return "LPDDR3";
    case 0x1E: return "LPDDR4";
    case 0x22: return "DDR5";
    case 0x23: return "LPDDR5";
    default:   return "";
    }
}

static const char *channel_label(int ch)
{
    switch (ch) {
    case 1: return "Single-Channel";
    case 2: return "Dual-Channel";
    case 3: return "Triple-Channel";
    case 4: return "Quad-Channel";
    case 6: return "Hexa-Channel";
    case 8: return "Octa-Channel";
    default: return "";
    }
}

/* Extract a canonical channel token from SMBIOS Bank/Device Locator strings
 * (e.g. "ChannelA-DIMM0", "NODE 1", "P1-DIMMA1", "BANK 0"). Returns 1 if found. */
static int extract_channel(const char *bank, const char *dev, char *out, size_t cap)
{
    const char *candidates[2] = { dev, bank };
    for (int c = 0; c < 2; c++) {
        const char *s = candidates[c];
        if (!s || !s[0]) continue;
        /* Look for "ChannelX" / "CH_X" / "CH X" */
        for (const char *p = s; *p; p++) {
            if (strncasecmp(p, "channel", 7) == 0) {
                const char *q = p + 7;
                while (*q == ' ' || *q == '_' || *q == '-') q++;
                if (isalnum((unsigned char)*q)) {
                    snprintf(out, cap, "CH_%c", toupper((unsigned char)*q));
                    return 1;
                }
            }
            if (strncasecmp(p, "dimm", 4) == 0) {
                const char *q = p + 4;
                while (*q == ' ' || *q == '_' || *q == '-') q++;
                if (isalpha((unsigned char)*q)) {
                    snprintf(out, cap, "CH_%c", toupper((unsigned char)*q));
                    return 1;
                }
            }
        }
    }
    return 0;
}

static void probe_ram(char *type_out, size_t type_cap,
                      unsigned *speed_out, int *dimms_out, int *channels_out)
{
    type_out[0] = '\0';
    *speed_out = 0;
    *dimms_out = 0;
    *channels_out = 0;

    FILE *f = fopen("/sys/firmware/dmi/tables/DMI", "rb");
    if (!f) return;

    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    if (fsz <= 0 || fsz > 1024 * 1024) {
        fclose(f);
        return;
    }
    rewind(f);
    uint8_t *buf = malloc((size_t)fsz);
    if (!buf) {
        fclose(f);
        return;
    }
    size_t nread = fread(buf, 1, (size_t)fsz, f);
    fclose(f);

    char seen_ch[16][16];
    int seen_count = 0;

    size_t off = 0;
    while (off + 4 <= nread) {
        uint8_t type = buf[off];
        uint8_t len  = buf[off + 1];
        if (len < 4 || off + len > nread) break;

        size_t str_start = off + len;
        size_t next = str_start;
        while (next + 1 < nread && !(buf[next] == 0 && buf[next + 1] == 0))
            next++;
        next += 2;
        if (next > nread) next = nread;

        if (type == 17 && len >= 0x17) {
            uint16_t raw_size = (uint16_t)(buf[off + 0x0C] | (buf[off + 0x0D] << 8));
            int populated = (raw_size != 0 && raw_size != 0xFFFF);
            if (raw_size == 0x7FFF && len >= 0x20) {
                uint32_t ext = (uint32_t)buf[off + 0x1C] | ((uint32_t)buf[off + 0x1D] << 8)
                             | ((uint32_t)buf[off + 0x1E] << 16) | ((uint32_t)buf[off + 0x1F] << 24);
                populated = (ext > 0);
            }
            if (populated) {
                (*dimms_out)++;
                if (!type_out[0] && len > 0x12) {
                    const char *tn = ram_type_name(buf[off + 0x12]);
                    if (tn[0]) snprintf(type_out, type_cap, "%s", tn);
                }
                uint32_t spd = (uint16_t)(buf[off + 0x15] | (buf[off + 0x16] << 8));
                uint32_t cfg_spd = 0;
                if (len >= 0x22)
                    cfg_spd = (uint16_t)(buf[off + 0x20] | (buf[off + 0x21] << 8));
                /* SMBIOS 3.3+ Extended Speed / Extended Configured Memory Speed */
                if (spd == 0xFFFF && len >= 0x58) {
                    spd = (uint32_t)buf[off + 0x54] | ((uint32_t)buf[off + 0x55] << 8)
                        | ((uint32_t)buf[off + 0x56] << 16) | ((uint32_t)buf[off + 0x57] << 24);
                }
                if (cfg_spd == 0xFFFF && len >= 0x5C) {
                    cfg_spd = (uint32_t)buf[off + 0x58] | ((uint32_t)buf[off + 0x59] << 8)
                            | ((uint32_t)buf[off + 0x5A] << 16) | ((uint32_t)buf[off + 0x5B] << 24);
                }
                unsigned best = (cfg_spd > 0 && cfg_spd < 0xFFFF) ? cfg_spd
                              : (spd > 0 && spd < 0xFFFF) ? spd
                              : (cfg_spd > 0xFFFF) ? cfg_spd
                              : (spd > 0xFFFF) ? spd : 0;
                if (best > 0 && (*speed_out == 0 || best < *speed_out))
                    *speed_out = best;

                const char *dev = smbios_string(buf + str_start, next - str_start, buf[off + 0x10]);
                const char *bank = smbios_string(buf + str_start, next - str_start, buf[off + 0x11]);
                char ch_tok[16];
                if (extract_channel(bank, dev, ch_tok, sizeof(ch_tok))) {
                    int dup = 0;
                    for (int i = 0; i < seen_count; i++) {
                        if (strcmp(seen_ch[i], ch_tok) == 0) { dup = 1; break; }
                    }
                    if (!dup && seen_count < 16) {
                        snprintf(seen_ch[seen_count++], sizeof(seen_ch[0]), "%s", ch_tok);
                    }
                }
            }
        }
        if (type == 127) break;
        off = next;
    }

    free(buf);
    if (seen_count > 0)
        *channels_out = seen_count;
    else if (*dimms_out == 1 || *dimms_out == 2 || *dimms_out == 3 || *dimms_out == 4
          || *dimms_out == 6 || *dimms_out == 8)
        *channels_out = *dimms_out;
}

static int lookup_pci_name(const char *ven_hex, const char *dev_hex, char *out, size_t cap)
{
    static const char * const paths[] = {
        "/System/Resources/hwdata/pci.ids",
        "/usr/share/hwdata/pci.ids",
        "/usr/share/misc/pci.ids",
    };
    FILE *f = NULL;
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        f = fopen(paths[i], "r");
        if (f) break;
    }
    if (!f) return 0;

    char line[512];
    char ven_name[512] = "";
    int in_ven = 0;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        if (line[0] != '\t') {
            if (in_ven) break;
            if (strncasecmp(line, ven_hex, 4) == 0 && isspace((unsigned char)line[4])) {
                snprintf(ven_name, sizeof(ven_name), "%s", line + 4);
                trim(ven_name);
                in_ven = 1;
            }
        } else if (in_ven && line[1] != '\t') {
            if (strncasecmp(line + 1, dev_hex, 4) == 0 && isspace((unsigned char)line[5])) {
                char dev_name[512];
                snprintf(dev_name, sizeof(dev_name), "%s", line + 5);
                trim(dev_name);
                /* Prefer bracketed marketing name like "TU117 [GeForce GTX 1650]" */
                char *lb = strchr(dev_name, '[');
                char *rb = lb ? strchr(lb + 1, ']') : NULL;
                if (lb && rb && rb > lb + 1) {
                    *rb = '\0';
                    snprintf(out, cap, "%s %s",
                             strncasecmp(ven_name, "Advanced Micro", 14) == 0 ? "AMD"
                           : strncasecmp(ven_name, "NVIDIA", 6) == 0 ? "NVIDIA"
                           : strncasecmp(ven_name, "Intel", 5) == 0 ? "Intel" : ven_name,
                             lb + 1);
                } else {
                    snprintf(out, cap, "%.120s %.120s", ven_name, dev_name);
                }
                fclose(f);
                return 1;
            }
        }
    }
    fclose(f);
    return 0;
}

static void probe_gpu(char *out, size_t cap)
{
    out[0] = '\0';

    /* 1. NVIDIA proprietary/open driver procfs gives exact marketing name */
    DIR *nd = opendir("/proc/driver/nvidia/gpus");
    if (nd) {
        struct dirent *de;
        while ((de = readdir(nd)) != NULL) {
            if (de->d_name[0] == '.') continue;
            char path[512];
            snprintf(path, sizeof(path), "/proc/driver/nvidia/gpus/%s/information", de->d_name);
            FILE *f = fopen(path, "r");
            if (!f) continue;
            char line[256];
            while (fgets(line, sizeof(line), f)) {
                if (strncmp(line, "Model:", 6) == 0) {
                    char *val = line + 6;
                    trim(val);
                    if (val[0]) {
                        snprintf(out, cap, "%s", val);
                        fclose(f);
                        closedir(nd);
                        return;
                    }
                }
            }
            fclose(f);
        }
        closedir(nd);
    }

    /* 2. Scan /sys/class/drm/card* for PCI vendor/device */
    DIR *dd = opendir("/sys/class/drm");
    if (!dd) return;
    struct dirent *de;
    while ((de = readdir(dd)) != NULL) {
        if (strncmp(de->d_name, "card", 4) != 0 || strchr(de->d_name, '-') != NULL)
            continue;
        char vpath[512], dpath[512], ven[32], dev[32];
        snprintf(vpath, sizeof(vpath), "/sys/class/drm/%s/device/vendor", de->d_name);
        snprintf(dpath, sizeof(dpath), "/sys/class/drm/%s/device/device", de->d_name);
        if (!read_first_line(vpath, ven, sizeof(ven)) || !read_first_line(dpath, dev, sizeof(dev)))
            continue;
        const char *vh = (strncmp(ven, "0x", 2) == 0) ? ven + 2 : ven;
        const char *dh = (strncmp(dev, "0x", 2) == 0) ? dev + 2 : dev;
        if (lookup_pci_name(vh, dh, out, cap)) {
            closedir(dd);
            return;
        }
        if (strcasecmp(vh, "1002") == 0) {
            snprintf(out, cap, "AMD Radeon Graphics (0x%s)", dh);
            closedir(dd);
            return;
        }
        if (strcasecmp(vh, "8086") == 0) {
            snprintf(out, cap, "Intel Graphics (0x%s)", dh);
            closedir(dd);
            return;
        }
        if (strcasecmp(vh, "10de") == 0) {
            snprintf(out, cap, "NVIDIA Graphics (0x%s)", dh);
            closedir(dd);
            return;
        }
        if (strcasecmp(vh, "1af4") == 0) {
            snprintf(out, cap, "VirtIO GPU");
            closedir(dd);
            return;
        }
        if (strcasecmp(vh, "1234") == 0) {
            snprintf(out, cap, "QEMU Virtual GPU");
            closedir(dd);
            return;
        }
    }
    closedir(dd);
}

int main(void)
{
    char gpu[256] = "";
    char ram_type[32] = "";
    unsigned ram_speed = 0;
    int ram_dimms = 0;
    int ram_channels = 0;

    probe_gpu(gpu, sizeof(gpu));
    probe_ram(ram_type, sizeof(ram_type), &ram_speed, &ram_dimms, &ram_channels);

    FILE *f = fopen("/run/lirio-hwinfo.env", "w");
    if (!f) {
        /* If run as non-root for testing, print to stdout */
        f = stdout;
    }
    if (gpu[0]) fprintf(f, "GPU=%s\n", gpu);
    if (ram_type[0]) fprintf(f, "RAM_TYPE=%s\n", ram_type);
    if (ram_speed > 0) fprintf(f, "RAM_SPEED=%u MT/s\n", ram_speed);
    const char *ch = channel_label(ram_channels);
    if (ch[0]) fprintf(f, "RAM_CHANNELS=%s\n", ch);
    if (ram_dimms > 0) fprintf(f, "RAM_DIMMS=%d\n", ram_dimms);

    if (f != stdout) {
        fclose(f);
        chmod("/run/lirio-hwinfo.env", 0644);
    }
    return 0;
}
