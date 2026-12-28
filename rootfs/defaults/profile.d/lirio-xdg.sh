export XDG_CONFIG_HOME="/AppData/$USER/config"
export XDG_DATA_HOME="/AppData/$USER/local/share"
export XDG_STATE_HOME="/AppData/$USER/local/state"
export XDG_CACHE_HOME="/AppData/$USER/cache"
export XDG_DATA_DIRS="/AppData/$USER/local/share/flatpak/exports/share:/Apps/flatpak/exports/share:/Apps/appimage/exports/share:/System/Resources:/usr/share"
export RAVEN_PREFIX="/Apps/Raven/default"
export __GL_SHADER_DISK_CACHE=1
export __GL_SHADER_DISK_CACHE_SIZE=32212254720
export MESA_SHADER_CACHE_MAX_SIZE=30G

if [ -d /AppData ] && [ -n "$USER" ]; then
    mkdir -p "/AppData/$USER/config" "/AppData/$USER/local/share" "/AppData/$USER/local/state" "/AppData/$USER/cache"
    chmod 700 "/AppData/$USER" 2>/dev/null || true

    if [ -n "$HOME" ] && [ -d "$HOME" ]; then
        [ ! -e "$HOME/.config" ] && ln -s "/AppData/$USER/config" "$HOME/.config"
        [ ! -e "$HOME/.local" ]  && ln -s "/AppData/$USER/local"  "$HOME/.local"
        [ ! -e "$HOME/.cache" ]  && ln -s "/AppData/$USER/cache"  "$HOME/.cache"
    fi
fi
