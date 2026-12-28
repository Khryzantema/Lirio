set -gx PATH /System/bin /System/sbin $PATH
set -gx XDG_DATA_DIRS "/AppData/$USER/local/share/flatpak/exports/share:/Apps/flatpak/exports/share:/Apps/appimage/exports/share:/System/Resources:/usr/share"
set -gx RAVEN_PREFIX "/Apps/Raven/default"
set -gx __GL_SHADER_DISK_CACHE 1
set -gx __GL_SHADER_DISK_CACHE_SIZE 32212254720
set -gx MESA_SHADER_CACHE_MAX_SIZE 30G

function fish_greeting
    if command -q fastfetch
        fastfetch
    end
end
