#!/bin/sh
set -eu

MANIFEST=${1:-sprite/home-assistant.app}
test -r "$MANIFEST"
grep -qx 'name=Home Assistant' "$MANIFEST"
grep -qx 'exec=/usr/lib/ofapp-home-assistant/openframe-ha-panel' "$MANIFEST"
grep -qx 'display=x11' "$MANIFEST"
grep -qx 'allow=network' "$MANIFEST"
! grep -Eq '[;&|<>`$]' "$MANIFEST"
echo "Sprite manifest checks passed"
