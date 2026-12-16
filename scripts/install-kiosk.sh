#!/bin/sh
set -eu

PROGRAM=${0##*/}
DESTDIR=${DESTDIR:-}
URL=
MODE=install
PURGE=0
INSTALL_DEPS=1

die() {
	echo "$PROGRAM: $*" >&2
	exit 1
}

usage() {
	cat <<EOF
Usage:
  sudo $PROGRAM [--url http(s)://host/path] [--no-deps]
  sudo $PROGRAM --uninstall [--purge]

Options:
  --url URL   Set the kiosk URL without prompting.
  --no-deps   Do not install Debian packages (useful after package provisioning).
  --uninstall Remove the Sprite app while retaining its browser profile.
  --purge     With --uninstall, also remove cookies, logins, and local storage.
  -h, --help  Show this help.

Set DESTDIR to stage files instead of modifying the host. Staging skips target
platform checks and package installation.
EOF
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		--url)
			[ "$#" -ge 2 ] || die "--url requires a value"
			URL=$2
			shift 2
			;;
		--url=*)
			URL=${1#*=}
			shift
			;;
		--no-deps)
			INSTALL_DEPS=0
			shift
			;;
		--uninstall)
			MODE=uninstall
			shift
			;;
		--purge)
			PURGE=1
			shift
			;;
		-h|--help)
			usage
			exit 0
			;;
		*)
			die "unknown option: $1"
			;;
	esac
done

if [ "$PURGE" -eq 1 ] && [ "$MODE" != uninstall ]; then
	die "--purge is only valid with --uninstall"
fi
if [ -n "$DESTDIR" ]; then
	case "$DESTDIR" in
		/*) ;;
		*) die "DESTDIR must be an absolute path" ;;
	esac
fi
if [ -z "$DESTDIR" ] && [ "$(id -u)" -ne 0 ]; then
	die "run as root (for example, with sudo)"
fi

path() {
	printf '%s%s' "$DESTDIR" "$1"
}

install_file() {
	FILE_MODE=$1
	SOURCE_FILE=$2
	DESTINATION_FILE=$3
	mkdir -p "$(dirname "$DESTINATION_FILE")"
	cp "$SOURCE_FILE" "$DESTINATION_FILE"
	chmod "$FILE_MODE" "$DESTINATION_FILE"
}

uninstall() {
	STATE_DIR=$(path /var/lib/sprite-apps/openframe-kiosk)
	SERVICE=sprite-app-openframe-kiosk.service

	if [ -z "$DESTDIR" ] && command -v systemctl >/dev/null 2>&1 &&
		systemctl is-active --quiet "$SERVICE"; then
		systemctl stop "$SERVICE"
	fi

	rm -f \
		"$(path /usr/local/bin/openframe-kiosk)" \
		"$(path /usr/local/share/openframe-kiosk/rc.lua)" \
		"$(path /usr/share/sprite/apps/openframe-kiosk.app)" \
		"$(path /etc/openframe-kiosk/url)"
	rmdir "$(path /usr/local/share/openframe-kiosk)" 2>/dev/null || :
	rmdir "$(path /etc/openframe-kiosk)" 2>/dev/null || :

	if [ "$PURGE" -eq 1 ] && [ -d "$STATE_DIR" ]; then
		rm -rf "$STATE_DIR"
		echo "Removed the Web Kiosk app and its persistent browser data."
	else
		echo "Removed the Web Kiosk app; existing browser data was retained."
		echo "Run with --uninstall --purge to remove that data."
	fi
}

if [ "$MODE" = uninstall ]; then
	uninstall
	exit 0
fi

ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
LAUNCHER="$ROOT/kiosk/launcher.sh"
LUA_CONFIG="$ROOT/kiosk/rc.lua"
MANIFEST="$ROOT/sprite/openframe-kiosk.app"

[ -r "$LAUNCHER" ] || die "missing launcher: $LAUNCHER"
[ -r "$LUA_CONFIG" ] || die "missing Luakit configuration: $LUA_CONFIG"
[ -r "$MANIFEST" ] || die "missing Sprite manifest: $MANIFEST"

if [ -z "$DESTDIR" ]; then
	[ "$(dpkg --print-architecture 2>/dev/null || :)" = i386 ] ||
		die "this installer targets Debian Trixie/i386"
	[ -r /etc/os-release ] || die "cannot identify the operating system"
	# This file is maintained by the Debian base system.
	. /etc/os-release
	[ "${VERSION_CODENAME:-}" = trixie ] ||
		die "this installer targets Debian Trixie, not ${VERSION_CODENAME:-unknown}"
	dpkg-query -W -f='${db:Status-Status}\n' openframe-sprite 2>/dev/null |
		grep -qx installed ||
		die "openframe-sprite is required"
	[ -d /usr/share/sprite/apps ] ||
		die "Sprite app directory is missing: /usr/share/sprite/apps"

	if [ "$INSTALL_DEPS" -eq 1 ]; then
		DEBIAN_FRONTEND=noninteractive apt-get update
		DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
			luakit ca-certificates fonts-dejavu-core dbus-x11
	fi

	command -v luakit >/dev/null 2>&1 ||
		die "luakit is unavailable (rerun without --no-deps)"
fi

URL_FILE=$(path /etc/openframe-kiosk/url)
CURRENT_URL=
if [ -r "$URL_FILE" ]; then
	CURRENT_URL=$(cat "$URL_FILE")
fi
if [ -z "$URL" ] && [ -n "$CURRENT_URL" ]; then
	URL=$CURRENT_URL
fi
if [ -z "$URL" ] && [ -t 0 ]; then
	printf 'Kiosk URL (http:// or https://): '
	IFS= read -r URL || die "no URL entered"
fi
[ -n "$URL" ] || die "--url is required when no URL is already configured"
case "$URL" in
	*'
'*) die "URL must not contain a newline" ;;
esac
if printf '%s\n' "$URL" | grep -q '[[:space:]]'; then
	die "URL must not contain whitespace"
fi
if ! printf '%s\n' "$URL" |
	grep -Eq '^https?://[^[:space:]/?#]+([/?#].*)?$'; then
	die "URL must be a complete HTTP or HTTPS URL"
fi

install_file 0755 "$LAUNCHER" "$(path /usr/local/bin/openframe-kiosk)"
install_file 0644 "$LUA_CONFIG" "$(path /usr/local/share/openframe-kiosk/rc.lua)"
install_file 0644 "$MANIFEST" "$(path /usr/share/sprite/apps/openframe-kiosk.app)"
mkdir -p "$(path /etc/openframe-kiosk)"
chmod 0755 "$(path /etc/openframe-kiosk)"
URL_TMP=$URL_FILE.tmp.$$
trap 'rm -f "$URL_TMP"' EXIT HUP INT TERM
umask 022
printf '%s\n' "$URL" > "$URL_TMP"
chmod 0644 "$URL_TMP"
mv "$URL_TMP" "$URL_FILE"
trap - EXIT HUP INT TERM

if [ -z "$DESTDIR" ] && command -v systemctl >/dev/null 2>&1 &&
	systemctl is-active --quiet sprite-app-openframe-kiosk.service; then
	systemctl restart sprite-app-openframe-kiosk.service
fi

echo "Web Kiosk is installed and configured for $URL"
echo "Open Web Kiosk from the Sprite home screen. Its browser profile is persistent."
