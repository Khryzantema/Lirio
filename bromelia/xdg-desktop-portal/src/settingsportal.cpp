#include "settingsportal.h"

#include "base/logging.h"
#include "base/paths.h"
#include "base/settings.h"
#include "base/strings.h"

#include <systemd/sd-bus.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <sstream>
#include <tuple>
#include <vector>

using namespace cutefish;
using base::dbus::MethodCall;
using base::dbus::Variant;
using base::dbus::VariantMap;

static const std::string AppearanceService = "org.cutefish.Services";
static const std::string AppearancePath = "/org/cutefish/Services/Appearance";
static const std::string AppearanceInterface = "org.cutefish.Services.Appearance";
static const std::string AppearanceNamespace = "org.freedesktop.appearance";
static const std::string ColorSchemeKey = "color-scheme";
static const std::string AccentColorKey = "accent-color";
static const std::string GnomeInterfaceNamespace = "org.gnome.desktop.interface";
static const std::string GnomeWmNamespace = "org.gnome.desktop.wm.preferences";
static const std::string ButtonLayoutKey = "button-layout";
static const std::string GtkThemeKey = "gtk-theme";
static const std::string IconThemeKey = "icon-theme";
static const std::string FontNameKey = "font-name";
static const std::string FontAntialiasingKey = "font-antialiasing";
static const std::string FontHintingKey = "font-hinting";
static const std::string FontRgbaOrderKey = "font-rgba-order";
static const std::string KdeGeneralNamespace = "org.kde.kdeglobals.General";
static const std::string KdeIconsNamespace = "org.kde.kdeglobals.Icons";
static const std::string KdeColorSchemeKey = "ColorScheme";
static const std::string KdeIconThemeKey = "Theme";

static std::tuple<double, double, double> accentColorTuple(int32_t index)
{
    switch (index) {
    case 1: return {255.0 / 255.0, 92.0 / 255.0, 109.0 / 255.0};
    case 2: return {53.0 / 255.0, 191.0 / 255.0, 86.0 / 255.0};
    case 3: return {130.0 / 255.0, 102.0 / 255.0, 255.0 / 255.0};
    case 4: return {202.0 / 255.0, 100.0 / 255.0, 172.0 / 255.0};
    case 5: return {254.0 / 255.0, 160.0 / 255.0, 66.0 / 255.0};
    case 6: return {79.0 / 255.0, 89.0 / 255.0, 107.0 / 255.0};
    case 7: return {142.0 / 255.0, 142.0 / 255.0, 147.0 / 255.0};
    default: return {26.0 / 255.0, 118.0 / 255.0, 255.0 / 255.0};
    }
}

static std::string accentRgbForIndex(int32_t index)
{
    switch (index) {
    case 1: return "255,92,109";
    case 2: return "53,191,86";
    case 3: return "130,102,255";
    case 4: return "202,100,172";
    case 5: return "254,160,66";
    case 6: return "79,89,107";
    case 7: return "142,142,147";
    default: return "26,118,255";
    }
}

static bool matchesPattern(const std::string &ns, const std::string &pattern)
{
    return pattern.empty() || pattern == "*" || pattern == ns
            || (base::strings::endsWith(pattern, ".*")
                && base::strings::startsWith(ns, pattern.substr(0, pattern.size() - 1)));
}

static bool matchesAny(const std::string &ns, const std::vector<std::string> &patterns)
{
    return patterns.empty()
            || std::any_of(patterns.cbegin(), patterns.cend(),
                           [&ns](const std::string &p) { return matchesPattern(ns, p); });
}

SettingsPortal::SettingsPortal(base::dbus::Connection *bus, const std::string &servicesConfig,
                               bool syncKdeGlobals)
    : m_bus(bus)
    , m_servicesConfig(servicesConfig)
    , m_syncKdeGlobals(syncKdeGlobals)
    , m_object(bus, "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Settings")
    , m_kglobal(bus, "/KGlobalSettings", "org.kde.KGlobalSettings")
    , m_kconfigNotify(bus, "/kdeglobals", "org.kde.kconfig.notify")
    , m_appearance(bus, AppearanceService, AppearancePath, AppearanceInterface)
{
    {
        const base::Settings settings(servicesConfig);
        m_colorScheme = settings.boolValue("Appearance/DarkMode", false) ? 1u : 2u;
        m_accentColor = int32_t(settings.intValue("Appearance/AccentColor", 0));
    }

    m_object.addProperty("version", [this] { return version(); });
    m_object.addMethod("ReadAll", "as", "a{sa{sv}}", [this](MethodCall &call) { readAll(call); },
                       {{"namespaces"}, {"value"}});
    m_object.addMethod("Read", "ss", "v", [this](MethodCall &call) { read(call); }, {{"nameSpace", "key"}, {"value"}});
    m_object.addSignal("SettingChanged", "ssv", {"nameSpace", "key", "value"});

    m_kglobal.addSignal("notifyChange", "ii", {"changeType", "arg"});
    m_kconfigNotify.addSignal("ConfigChanged", "a{saay}", {"changes"});
    m_kglobal.addMethod("triggerChange", "ii", "", [this](MethodCall &call) {
        int32_t changeType = 0;
        int32_t arg = 0;
        if (call.read(changeType, arg))
            m_kglobal.emitSignal("notifyChange", changeType, arg);
        call.reply();
    }, {{"changeType", "arg"}, {}});

    m_darkModeChanged = m_appearance.onSignal("darkModeChanged", [this](const base::dbus::Message &message) {
        bool darkMode = false;
        if (message.read(darkMode))
            setDarkMode(darkMode);
    });

    m_accentColorChanged = m_appearance.onSignal("accentColorChanged", [this](const base::dbus::Message &message) {
        int32_t accent = 0;
        if (message.read(accent))
            setAccentColor(accent);
    });

    // Called back at once with the current owner, then on every change.
    m_appearanceOwner = m_bus->watchName(AppearanceService, [this](const std::string &owner) {
        if (!owner.empty())
            refreshAppearance();
    });
}

bool SettingsPortal::publish()
{
    if (!m_object.publish())
        return false;
    writeKdeGlobalsFiles();
    // Own org.kde.KGlobalSettings and org.kde.kconfig.notify so sandboxed
    // Flatpak and host Qt/KDE6/Breeze apps receive live palette & KConfigWatcher signals.
    if (m_kglobal.publish())
        (void)m_bus->requestName("org.kde.KGlobalSettings");
    if (m_kconfigNotify.publish())
        (void)m_bus->requestName("org.kde.kconfig.notify");
    return true;
}

SettingsPortal::KdeGroups SettingsPortal::buildKdeGlobals() const
{
    const bool dark = (m_colorScheme == 1u);
    const std::string accent = accentRgbForIndex(m_accentColor);
    const std::string schemeName = dark ? "LirioDark" : "LirioLight";
    const std::string lnfPkg = dark ? "org.kde.breezedark.desktop" : "org.kde.breeze.desktop";
    const std::string iconTheme = "Cutefish";

    const std::string winBg = dark ? "28,28,29" : "245,246,250";
    const std::string winAlt = dark ? "44,44,45" : "232,235,239";
    const std::string winFg = dark ? "255,255,255" : "50,50,56";
    const std::string viewBg = dark ? "44,44,45" : "255,255,255";
    const std::string viewAlt = dark ? "60,60,61" : "242,244,245";
    const std::string btnBg = dark ? "60,60,61" : "232,235,239";
    const std::string btnAlt = dark ? "72,72,74" : "221,225,231";
    const std::string hdrBg = dark ? "36,36,38" : "238,240,245";
    const std::string inactiveFg = dark ? "136,136,136" : "100,100,110";
    const std::string visitedFg = dark ? "155,89,182" : "127,140,141";
    const std::string negativeFg = "255,69,58";
    const std::string neutralFg = "254,160,66";
    const std::string positiveFg = "53,191,86";

    std::string fontFamily = "Inter";
    std::string fixedFamily = "Noto Mono";
    int fontSize = 9;
    {
        const base::Settings settings(m_servicesConfig);
        const std::string configuredFont = settings.stringValue("Appearance/Font", "");
        if (!configuredFont.empty())
            fontFamily = configuredFont;
        const std::string configuredFixed = settings.stringValue("Appearance/FixedFont", "");
        if (!configuredFixed.empty())
            fixedFamily = configuredFixed;
        const int64_t configuredSize = settings.intValue("Appearance/FontSize", 9);
        if (configuredSize > 4 && configuredSize < 48)
            fontSize = int(configuredSize);
    }
    const int smallSize = fontSize > 6 ? fontSize - 1 : fontSize;
    const std::string qtFont = fontFamily + "," + std::to_string(fontSize) + ",-1,5,400,0,0,0,0,0,0,0,0,0,0,1";
    const std::string qtSmallFont = fontFamily + "," + std::to_string(smallSize) + ",-1,5,400,0,0,0,0,0,0,0,0,0,0,1";
    const std::string qtFixedFont = fixedFamily + "," + std::to_string(fontSize) + ",-1,5,400,0,0,0,0,0,0,0,0,0,0,1";

    auto makeColors = [&](const std::string &bg, const std::string &alt, const std::string &fg,
                          const std::string &inact) -> VariantMap {
        return {
            {"BackgroundAlternate", Variant(alt)},
            {"BackgroundNormal", Variant(bg)},
            {"DecorationFocus", Variant(accent)},
            {"DecorationHover", Variant(accent)},
            {"ForegroundActive", Variant(accent)},
            {"ForegroundInactive", Variant(inact)},
            {"ForegroundLink", Variant(accent)},
            {"ForegroundNegative", Variant(negativeFg)},
            {"ForegroundNeutral", Variant(neutralFg)},
            {"ForegroundNormal", Variant(fg)},
            {"ForegroundPositive", Variant(positiveFg)},
            {"ForegroundVisited", Variant(visitedFg)},
        };
    };

    KdeGroups groups;
    groups["org.kde.kdeglobals.General"] = {
        {"ColorScheme", Variant(schemeName)},
        {"Name", Variant(schemeName)},
        {"accentColor", Variant(accent)},
        {"font", Variant(qtFont)},
        {"fixed", Variant(qtFixedFont)},
        {"menuFont", Variant(qtFont)},
        {"smallestReadableFont", Variant(qtSmallFont)},
        {"toolBarFont", Variant(qtFont)},
    };
    groups["org.kde.kdeglobals.KDE"] = {
        {"LookAndFeelPackage", Variant(lnfPkg)},
        {"widgetStyle", Variant(std::string("Breeze"))},
        {"contrast", Variant(std::string("4"))},
    };
    groups["org.kde.kdeglobals.Icons"] = {
        {"Theme", Variant(iconTheme)},
    };
    groups["org.kde.kdeglobals.Colors:Window"] = makeColors(winBg, winAlt, winFg, inactiveFg);
    groups["org.kde.kdeglobals.Colors:View"] = makeColors(viewBg, viewAlt, winFg, inactiveFg);
    groups["org.kde.kdeglobals.Colors:Button"] = makeColors(btnBg, btnAlt, winFg, inactiveFg);
    groups["org.kde.kdeglobals.Colors:Selection"] = {
        {"BackgroundAlternate", Variant(accent)},
        {"BackgroundNormal", Variant(accent)},
        {"DecorationFocus", Variant(accent)},
        {"DecorationHover", Variant(accent)},
        {"ForegroundActive", Variant(std::string("255,255,255"))},
        {"ForegroundInactive", Variant(std::string("220,220,225"))},
        {"ForegroundLink", Variant(std::string("255,255,255"))},
        {"ForegroundNegative", Variant(negativeFg)},
        {"ForegroundNeutral", Variant(neutralFg)},
        {"ForegroundNormal", Variant(std::string("255,255,255"))},
        {"ForegroundPositive", Variant(positiveFg)},
        {"ForegroundVisited", Variant(visitedFg)},
    };
    groups["org.kde.kdeglobals.Colors:Tooltip"] = makeColors(viewBg, viewAlt, winFg, inactiveFg);
    groups["org.kde.kdeglobals.Colors:Header"] = makeColors(hdrBg, hdrBg, winFg, inactiveFg);
    groups["org.kde.kdeglobals.Colors:Complementary"] = makeColors(hdrBg, winAlt, winFg, inactiveFg);
    groups["org.kde.kdeglobals.ColorEffects:Disabled"] = {
        {"Color", Variant(winBg)},
        {"ColorAmount", Variant(std::string("0"))},
        {"ColorEffect", Variant(std::string("0"))},
        {"ContrastAmount", Variant(std::string("0.65"))},
        {"ContrastEffect", Variant(std::string("1"))},
        {"IntensityAmount", Variant(std::string("0.1"))},
        {"IntensityEffect", Variant(std::string("2"))},
    };
    groups["org.kde.kdeglobals.ColorEffects:Inactive"] = {
        {"ChangeSelectionColor", Variant(std::string("true"))},
        {"Color", Variant(winBg)},
        {"ColorAmount", Variant(std::string("0.025"))},
        {"ColorEffect", Variant(std::string("2"))},
        {"ContrastAmount", Variant(std::string("0.1"))},
        {"ContrastEffect", Variant(std::string("2"))},
        {"Enable", Variant(std::string("false"))},
        {"IntensityAmount", Variant(std::string("0"))},
        {"IntensityEffect", Variant(std::string("0"))},
    };
    groups["org.kde.kdeglobals.WM"] = {
        {"activeBackground", Variant(hdrBg)},
        {"activeBlend", Variant(winFg)},
        {"activeForeground", Variant(winFg)},
        {"inactiveBackground", Variant(winBg)},
        {"inactiveBlend", Variant(inactiveFg)},
        {"inactiveForeground", Variant(inactiveFg)},
    };
    return groups;
}

void SettingsPortal::readAll(MethodCall &call) const
{
    std::vector<std::string> namespaces;
    call.read(namespaces);

    const bool dark = (m_colorScheme == 1u);
    std::map<std::string, VariantMap> result;
    if (matchesAny(AppearanceNamespace, namespaces)) {
        result[AppearanceNamespace] = {
            {ColorSchemeKey, Variant(m_colorScheme)},
            {AccentColorKey, Variant(accentColorTuple(m_accentColor))},
        };
    }
    if (matchesAny(GnomeWmNamespace, namespaces))
        result[GnomeWmNamespace] = {{ButtonLayoutKey, Variant(std::string("close,minimize,maximize:"))}};
    if (matchesAny(GnomeInterfaceNamespace, namespaces)) {
        result[GnomeInterfaceNamespace] = {
            {ColorSchemeKey, Variant(std::string(dark ? "prefer-dark" : "default"))},
            {GtkThemeKey, Variant(std::string(dark ? "Adwaita-dark" : "Adwaita"))},
            {IconThemeKey, Variant(std::string("Cutefish"))},
            {FontNameKey, Variant(std::string("Inter 10"))},
            {FontAntialiasingKey, Variant(std::string("rgba"))},
            {FontHintingKey, Variant(std::string("slight"))},
            {FontRgbaOrderKey, Variant(std::string("rgb"))},
        };
    }
    for (auto &[group, entries] : buildKdeGlobals()) {
        if (matchesAny(group, namespaces))
            result[group] = std::move(entries);
    }
    call.reply(result);
}

void SettingsPortal::read(MethodCall &call) const
{
    std::string nameSpace;
    std::string key;
    call.read(nameSpace, key);

    const bool dark = (m_colorScheme == 1u);
    if (nameSpace == AppearanceNamespace && key == ColorSchemeKey) {
        call.reply(Variant(m_colorScheme));
        return;
    }
    if (nameSpace == AppearanceNamespace && key == AccentColorKey) {
        call.reply(Variant(accentColorTuple(m_accentColor)));
        return;
    }
    if (nameSpace == GnomeWmNamespace && key == ButtonLayoutKey) {
        call.reply(Variant(std::string("close,minimize,maximize:")));
        return;
    }
    if (nameSpace == GnomeInterfaceNamespace) {
        if (key == ColorSchemeKey) {
            call.reply(Variant(std::string(dark ? "prefer-dark" : "default")));
            return;
        }
        if (key == GtkThemeKey) {
            call.reply(Variant(std::string(dark ? "Adwaita-dark" : "Adwaita")));
            return;
        }
        if (key == IconThemeKey) {
            call.reply(Variant(std::string("Cutefish")));
            return;
        }
        if (key == FontNameKey) {
            call.reply(Variant(std::string("Inter 10")));
            return;
        }
        if (key == FontAntialiasingKey) {
            call.reply(Variant(std::string("rgba")));
            return;
        }
        if (key == FontHintingKey) {
            call.reply(Variant(std::string("slight")));
            return;
        }
        if (key == FontRgbaOrderKey) {
            call.reply(Variant(std::string("rgb")));
            return;
        }
    }
    const KdeGroups kde = buildKdeGlobals();
    if (const auto groupIt = kde.find(nameSpace); groupIt != kde.end()) {
        if (const auto keyIt = groupIt->second.find(key); keyIt != groupIt->second.end()) {
            call.reply(keyIt->second);
            return;
        }
    }
    call.replyError("org.freedesktop.portal.Error.NotFound", "Unknown setting: " + nameSpace + "/" + key);
}

static void writeFileInPlace(const std::string &path, const std::string &content)
{
    std::error_code ec;
    const std::filesystem::path target(path);
    if (target.has_parent_path())
        std::filesystem::create_directories(target.parent_path(), ec);

    struct stat st = {};
    const bool existingRegular = (lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode));
    if (existingRegular && size_t(st.st_size) == content.size()) {
        const int rfd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (rfd >= 0) {
            std::string current(content.size(), '\0');
            size_t total = 0;
            while (total < current.size()) {
                const ssize_t n = read(rfd, current.data() + total, current.size() - total);
                if (n <= 0)
                    break;
                total += size_t(n);
            }
            close(rfd);
            if (total == content.size() && current == content)
                return;
        }
    }

    // Preserve the inode on existing regular files so Flatpak single-file bind
    // mounts (--filesystem=xdg-config/kdeglobals:ro) see the new colors live,
    // and truncate only after writing so concurrent readers never observe an
    // empty file.
    const int fd = existingRegular
            ? open(path.c_str(), O_RDWR | O_CLOEXEC)
            : open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        return;

    size_t written = 0;
    while (written < content.size()) {
        const ssize_t n = write(fd, content.data() + written, content.size() - written);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            close(fd);
            return;
        }
        written += size_t(n);
    }
    if (existingRegular)
        (void)ftruncate(fd, off_t(content.size()));
    close(fd);
}

void SettingsPortal::writeKdeGlobalsFiles() const
{
    if (!m_syncKdeGlobals)
        return;

    static const std::string kPrefix = "org.kde.kdeglobals.";
    const bool dark = (m_colorScheme == 1u);
    const std::string accent = accentRgbForIndex(m_accentColor);
    const std::string winBg = dark ? "28,28,29" : "245,246,250";
    const std::string winAlt = dark ? "44,44,45" : "232,235,239";
    const std::string inactiveFg = dark ? "136,136,136" : "100,100,110";
    const std::string visitedFg = dark ? "155,89,182" : "127,140,141";

    std::ostringstream out;
    bool first = true;
    for (const auto &[group, entries] : buildKdeGlobals()) {
        const std::string section = base::strings::startsWith(group, kPrefix)
                ? group.substr(kPrefix.size())
                : group;
        if (!first)
            out << '\n';
        first = false;
        out << '[' << section << "]\n";
        for (const auto &[key, value] : entries) {
            if (value.signature() == "s")
                out << key << '=' << value.value<std::string>() << '\n';
        }
        // Write [Colors:Header][Inactive] only to kdeglobals on disk (not as a
        // flat portal namespace, since KHintsSettings escapes "][" in KConfigGroup).
        if (section == "Colors:Header") {
            out << "\n[Colors:Header][Inactive]\n"
                << "BackgroundAlternate=" << winAlt << '\n'
                << "BackgroundNormal=" << winBg << '\n'
                << "DecorationFocus=" << accent << '\n'
                << "DecorationHover=" << accent << '\n'
                << "ForegroundActive=" << accent << '\n'
                << "ForegroundInactive=" << inactiveFg << '\n'
                << "ForegroundLink=" << accent << '\n'
                << "ForegroundNegative=255,69,58\n"
                << "ForegroundNeutral=254,160,66\n"
                << "ForegroundNormal=" << inactiveFg << '\n'
                << "ForegroundPositive=53,191,86\n"
                << "ForegroundVisited=" << visitedFg << '\n';
        }
    }
    const std::string content = out.str();

    std::vector<std::string> targets;
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        std::string dir(xdg);
        while (dir.size() > 1 && dir.back() == '/')
            dir.pop_back();
        targets.push_back(dir + "/kdeglobals");
    }
    const std::string fallback = base::paths::configHome() + "/kdeglobals";
    if (std::find(targets.begin(), targets.end(), fallback) == targets.end())
        targets.push_back(fallback);

    for (const std::string &path : targets)
        writeFileInPlace(path, content);
}

void SettingsPortal::emitKconfigNotify(const KdeGroups &groups) const
{
    if (!m_bus || !m_bus->bus())
        return;

    sd_bus_message *sig = nullptr;
    if (sd_bus_message_new_signal(m_bus->bus(), &sig, "/kdeglobals", "org.kde.kconfig.notify", "ConfigChanged") < 0
        || !sig)
        return;

    auto appendGroup = [&](const std::string &notifyGroup, const VariantMap &entries) -> bool {
        if (sd_bus_message_open_container(sig, 'e', "saay") < 0
            || sd_bus_message_append(sig, "s", notifyGroup.c_str()) < 0
            || sd_bus_message_open_container(sig, 'a', "ay") < 0)
            return false;
        for (const auto &[key, value] : entries) {
            (void)value;
            if (sd_bus_message_append_array(sig, 'y', key.data(), key.size()) < 0)
                return false;
        }
        return sd_bus_message_close_container(sig) >= 0 && sd_bus_message_close_container(sig) >= 0;
    };

    static const std::string kPrefix = "org.kde.kdeglobals.";
    bool ok = (sd_bus_message_open_container(sig, 'a', "{saay}") >= 0);
    for (const auto &[group, entries] : groups) {
        if (!ok)
            break;
        const std::string section = base::strings::startsWith(group, kPrefix)
                ? group.substr(kPrefix.size())
                : group;
        ok = appendGroup(section, entries);
        if (ok && section == "Colors:Header")
            ok = appendGroup(std::string("Colors:Header\x1dInactive"), entries);
    }
    if (ok && sd_bus_message_close_container(sig) >= 0)
        (void)sd_bus_send(m_bus->bus(), sig, nullptr);
    sd_bus_message_unref(sig);
}

void SettingsPortal::emitKdePaletteChanged()
{
    // Update kdeglobals in-place BEFORE emitting SettingChanged / ConfigChanged / notifyChange:
    // KHintsSettings::slotNotifyChange() calls mKdeGlobals->reparseConfiguration()
    // immediately on SettingChanged, and Breeze::ToolsAreaManager + Breeze::Helper
    // reload KColorScheme via KConfigWatcher on /kdeglobals ConfigChanged.
    writeKdeGlobalsFiles();

    const KdeGroups groups = buildKdeGlobals();
    const bool dark = (m_colorScheme == 1u);
    const std::string schemeName = dark ? "LirioDark" : "LirioLight";
    const std::string iconTheme = "Cutefish";

    // Notify Qt 6.6+ portal accent-color consumers (org.freedesktop.appearance v2).
    m_object.emitSignal("SettingChanged", AppearanceNamespace, AccentColorKey,
                        Variant(accentColorTuple(m_accentColor)));

    // Emit Icons/Theme before General/ColorScheme so KHintsSettings updates
    // SystemIconThemeName and then re-reads all org.kde.kdeglobals.* groups via
    // ReadAll() inside slotPortalSettingChanged() before triggering PaletteChanged.
    m_object.emitSignal("SettingChanged", KdeIconsNamespace, KdeIconThemeKey, Variant(iconTheme));
    m_object.emitSignal("SettingChanged", KdeGeneralNamespace, KdeColorSchemeKey, Variant(schemeName));

    // Notify KF6 KConfigWatcher consumers (Breeze 6, KColorScheme, Kirigami) live.
    emitKconfigNotify(groups);

    // Notify Qt5/KF5 + Breeze::Style (0=PaletteChanged, 4=IconChanged) and trigger
    // Breeze::Style::configurationChanged() directly to refresh cached brushes/icons.
    m_kglobal.emitSignal("notifyChange", int32_t(0), int32_t(0));
    m_kglobal.emitSignal("notifyChange", int32_t(4), int32_t(0));
    if (m_bus)
        (void)m_bus->emitSignal("/BreezeStyle", "org.kde.Breeze.Style", "reparseConfiguration");
}

void SettingsPortal::setDarkMode(bool darkMode)
{
    const uint32_t colorScheme = darkMode ? 1u : 2u;
    if (m_colorScheme == colorScheme)
        return;

    m_colorScheme = colorScheme;
    m_object.emitSignal("SettingChanged", AppearanceNamespace, ColorSchemeKey, Variant(m_colorScheme));
    m_object.emitSignal("SettingChanged", GnomeInterfaceNamespace, ColorSchemeKey,
                        Variant(std::string(darkMode ? "prefer-dark" : "default")));
    m_object.emitSignal("SettingChanged", GnomeInterfaceNamespace, GtkThemeKey,
                        Variant(std::string(darkMode ? "Adwaita-dark" : "Adwaita")));
    m_object.emitSignal("SettingChanged", GnomeInterfaceNamespace, IconThemeKey,
                        Variant(std::string("Cutefish")));
    emitKdePaletteChanged();
}

void SettingsPortal::setAccentColor(int32_t accentIndex)
{
    if (m_accentColor == accentIndex)
        return;

    m_accentColor = accentIndex;
    emitKdePaletteChanged();
}

void SettingsPortal::refreshAppearance()
{
    base::dbus::Message message =
            m_bus->newMethodCall(AppearanceService, AppearancePath, "org.freedesktop.DBus.Properties", "Get");
    message.append(AppearanceInterface, std::string("isDarkMode"));
    sd_bus_message_set_auto_start(message.get(), 0);

    // The live property can be newer than the settings file when a change is pending on disk.
    m_refresh = m_bus->callAsync(
            message,
            [this](const base::dbus::Reply &reply) {
                const std::optional<Variant> value = reply.value<Variant>();
                if (value && value->signature() == "b")
                    setDarkMode(value->value<bool>());
            },
            std::chrono::milliseconds(1000));

    base::dbus::Message accentMsg =
            m_bus->newMethodCall(AppearanceService, AppearancePath, "org.freedesktop.DBus.Properties", "Get");
    accentMsg.append(AppearanceInterface, std::string("accentColor"));
    sd_bus_message_set_auto_start(accentMsg.get(), 0);

    m_refreshAccent = m_bus->callAsync(
            accentMsg,
            [this](const base::dbus::Reply &reply) {
                const std::optional<Variant> value = reply.value<Variant>();
                if (value && value->signature() == "i")
                    setAccentColor(value->value<int32_t>());
            },
            std::chrono::milliseconds(1000));
}
