#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
TMP=${TMPDIR:-/tmp}/openframe-kiosk-test-$$
trap 'rm -rf "$TMP"' EXIT HUP INT TERM
mkdir -p "$TMP/bin"

sh -n "$ROOT/scripts/install-kiosk.sh"
sh -n "$ROOT/kiosk/launcher.sh"

DESTDIR="$TMP/stage" "$ROOT/scripts/install-kiosk.sh" \
	--url https://example.test/display

STAGE="$TMP/stage"
test -x "$STAGE/usr/local/bin/openframe-kiosk"
test -r "$STAGE/usr/local/share/openframe-kiosk/rc.lua"
test "$(cat "$STAGE/etc/openframe-kiosk/url")" = https://example.test/display
grep -qx 'name=Web Kiosk' "$STAGE/usr/share/sprite/apps/openframe-kiosk.app"
grep -qx 'display=x11' "$STAGE/usr/share/sprite/apps/openframe-kiosk.app"
grep -qx 'allow=network' "$STAGE/usr/share/sprite/apps/openframe-kiosk.app"
! grep -Eqi 'home[ -]assistant' \
	"$STAGE/usr/share/sprite/apps/openframe-kiosk.app" \
	"$STAGE/usr/local/share/openframe-kiosk/rc.lua"

# Rerunning without --url must retain the existing URL.
DESTDIR="$TMP/stage" "$ROOT/scripts/install-kiosk.sh"
test "$(cat "$STAGE/etc/openframe-kiosk/url")" = https://example.test/display

# Invalid updates must fail without replacing the current configuration.
if DESTDIR="$TMP/stage" "$ROOT/scripts/install-kiosk.sh" \
	--url 'file:///tmp/not-http' >/dev/null 2>&1; then
	echo "invalid URL was accepted" >&2
	exit 1
fi
if DESTDIR="$TMP/stage" "$ROOT/scripts/install-kiosk.sh" \
	--url 'https://' >/dev/null 2>&1; then
	echo "hostless URL was accepted" >&2
	exit 1
fi
if DESTDIR="$TMP/stage" "$ROOT/scripts/install-kiosk.sh" \
	--url 'https://example.test/
unexpected' >/dev/null 2>&1; then
	echo "multiline URL was accepted" >&2
	exit 1
fi
test "$(cat "$STAGE/etc/openframe-kiosk/url")" = https://example.test/display

cat > "$TMP/bin/luakit" <<'EOF'
#!/bin/sh
printf '%s\n' "$@" > "$CAPTURE_ARGS"
printf '%s\n' "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$XDG_CACHE_HOME" \
	> "$CAPTURE_PATHS"
EOF
chmod +x "$TMP/bin/luakit"
mkdir -p "$STAGE/var/lib/sprite-apps/openframe-kiosk"
HOME="$STAGE/var/lib/sprite-apps/openframe-kiosk" \
PATH="$TMP/bin:$PATH" \
CAPTURE_ARGS="$TMP/args" \
CAPTURE_PATHS="$TMP/paths" \
OPENFRAME_KIOSK_URL_FILE="$STAGE/etc/openframe-kiosk/url" \
OPENFRAME_KIOSK_RC="$STAGE/usr/local/share/openframe-kiosk/rc.lua" \
	"$STAGE/usr/local/bin/openframe-kiosk"

grep -qx -- '-U' "$TMP/args"
grep -qx -- 'https://example.test/display' "$TMP/args"
grep -qx "$STAGE/var/lib/sprite-apps/openframe-kiosk/.config" "$TMP/paths"
grep -qx "$STAGE/var/lib/sprite-apps/openframe-kiosk/.local/share" "$TMP/paths"

DESTDIR="$TMP/stage" "$ROOT/scripts/install-kiosk.sh" --uninstall
test ! -e "$STAGE/usr/share/sprite/apps/openframe-kiosk.app"
test -d "$STAGE/var/lib/sprite-apps/openframe-kiosk"

DESTDIR="$TMP/stage" "$ROOT/scripts/install-kiosk.sh" --uninstall --purge
test ! -e "$STAGE/var/lib/sprite-apps/openframe-kiosk"

echo "Kiosk installer checks passed"
