#!/bin/sh
set -eu

if [ "$(id -u)" -ne 0 ]; then
	echo "Run this command with sudo." >&2
	exit 1
fi

CONFIG=${1:-/usr/share/ofapp-home-assistant/dashboard.example.json}
if [ ! -r "$CONFIG" ]; then
	echo "Cannot read dashboard configuration: $CONFIG" >&2
	exit 1
fi

export LD_LIBRARY_PATH="/opt/sprite/lib:/opt/sprite/lib/i386-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
/usr/lib/ofapp-home-assistant/openframe-ha-panel --check --config "$CONFIG"

echo "Create a long-lived Home Assistant access token in your HA profile first."
printf 'Token: '
if [ -t 0 ]; then
	stty -echo
	trap 'stty echo' EXIT INT TERM
fi
IFS= read -r TOKEN
if [ -t 0 ]; then
	stty echo
	trap - EXIT INT TERM
	echo
fi
if [ -z "$TOKEN" ]; then
	echo "Token is required." >&2
	exit 1
fi

STATE_UNIT=openframe-ha-panel-setup-$$
write_private_file() {
	name=$1
	systemd-run --quiet --wait --pipe --collect \
		--unit="$STATE_UNIT-$name" \
		-p DynamicUser=yes \
		-p Group=sprite-apps \
		-p StateDirectory=sprite-apps/home-assistant \
		-p StateDirectoryMode=0700 \
		-p ProtectSystem=strict \
		-p ProtectHome=yes \
		-p PrivateTmp=yes \
		-p NoNewPrivileges=yes \
		--setenv=HOME=/var/lib/sprite-apps/home-assistant \
		/bin/sh -c "umask 077; cat > \"\$HOME/$name\""
}

cat "$CONFIG" | write_private_file config.json
printf '%s\n' "$TOKEN" | write_private_file token
unset TOKEN

echo "Configuration installed in the private Sprite app state directory."
echo "Open or restart Home Assistant from the Sprite home screen."
