#!/bin/sh
set -eu

URL_FILE=${OPENFRAME_KIOSK_URL_FILE:-/etc/openframe-kiosk/url}
RC_FILE=${OPENFRAME_KIOSK_RC:-/usr/local/share/openframe-kiosk/rc.lua}

if [ ! -r "$URL_FILE" ]; then
	echo "Kiosk URL is not configured: $URL_FILE" >&2
	exit 1
fi
if [ ! -r "$RC_FILE" ]; then
	echo "Kiosk configuration is missing: $RC_FILE" >&2
	exit 1
fi
if ! command -v luakit >/dev/null 2>&1; then
	echo "Luakit is not installed." >&2
	exit 1
fi

URL=$(cat "$URL_FILE")
case "$URL" in
	*'
'*) echo "Kiosk URL must not contain a newline." >&2; exit 1 ;;
esac
if printf '%s\n' "$URL" | grep -q '[[:space:]]'; then
	echo "Kiosk URL must not contain whitespace." >&2
	exit 1
fi
if ! printf '%s\n' "$URL" |
	grep -Eq '^https?://[^[:space:]/?#]+([/?#].*)?$'; then
	echo "Kiosk URL must be a complete HTTP or HTTPS URL." >&2
	exit 1
fi
if [ -z "${HOME:-}" ]; then
	echo "HOME is not set; run this through the Sprite app launcher." >&2
	exit 1
fi

umask 077
export XDG_CONFIG_HOME="$HOME/.config"
export XDG_DATA_HOME="$HOME/.local/share"
export XDG_CACHE_HOME="$HOME/.cache"
mkdir -p "$XDG_CONFIG_HOME/luakit" "$XDG_DATA_HOME/luakit" "$XDG_CACHE_HOME/luakit"

# WebKit compositing is unreliable on the Joggler's software-rendered display.
export WEBKIT_DISABLE_COMPOSITING_MODE=1

exec luakit -U -c "$RC_FILE" -u "$URL"
