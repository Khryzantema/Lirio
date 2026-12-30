#pragma once

#include "base/dbus.h"

#include <cstdint>
#include <map>
#include <string>

class SettingsPortal
{
public:
    // `servicesConfig` is cutefish-services' settings file, read once for
    // the dark mode until the live value arrives. When `syncKdeGlobals` is
    // true, SettingsPortal updates kdeglobals in-place before emitting
    // SettingChanged so Breeze/KColorScheme consumers inside Flatpak sandboxes
    // never read stale Colors:Header / WM entries on ApplicationPaletteChange.
    SettingsPortal(cutefish::base::dbus::Connection *bus, const std::string &servicesConfig,
                   bool syncKdeGlobals = false);

    bool publish();

    uint32_t version() const { return 2; }

private:
    using KdeGroups = std::map<std::string, cutefish::base::dbus::VariantMap>;

    void readAll(cutefish::base::dbus::MethodCall &call) const;
    void read(cutefish::base::dbus::MethodCall &call) const;
    void setDarkMode(bool darkMode);
    void setAccentColor(int32_t accentIndex);
    void emitKdePaletteChanged();
    void emitKconfigNotify(const KdeGroups &groups) const;
    void writeKdeGlobalsFiles() const;
    KdeGroups buildKdeGlobals() const;
    void refreshAppearance();

    cutefish::base::dbus::Connection *m_bus;
    std::string m_servicesConfig;
    bool m_syncKdeGlobals = false;
    cutefish::base::dbus::Object m_object;
    cutefish::base::dbus::Object m_kglobal;
    cutefish::base::dbus::Object m_kconfigNotify;
    cutefish::base::dbus::Proxy m_appearance;
    cutefish::base::dbus::Match m_darkModeChanged;
    cutefish::base::dbus::Match m_accentColorChanged;
    cutefish::base::dbus::NameWatch m_appearanceOwner;
    cutefish::base::dbus::PendingCall m_refresh;
    cutefish::base::dbus::PendingCall m_refreshAccent;
    uint32_t m_colorScheme = 2;
    int32_t m_accentColor = 0;
};
