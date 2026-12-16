#!/bin/sh
set -eu

check_manifest() {
	MANIFEST=$1
	NAME=$2
	EXEC=$3
	test -r "$MANIFEST"
	grep -Fqx "name=$NAME" "$MANIFEST"
	grep -Fqx "exec=$EXEC" "$MANIFEST"
	grep -qx 'display=x11' "$MANIFEST"
	grep -qx 'allow=network' "$MANIFEST"
	! grep -Eq '[;&|<>`$]' "$MANIFEST"
}

if [ "$#" -gt 0 ]; then
	check_manifest "$1" "${2:-Home Assistant}" \
		"${3:-/usr/lib/ofapp-home-assistant/openframe-ha-panel}"
else
	check_manifest sprite/home-assistant.app "Home Assistant" \
		/usr/lib/ofapp-home-assistant/openframe-ha-panel
	check_manifest sprite/openframe-kiosk.app "Web Kiosk" \
		/usr/local/bin/openframe-kiosk
fi

echo "Sprite manifest checks passed"
