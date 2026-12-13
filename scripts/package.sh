#!/bin/sh
set -eu

VERSION=${1:-1.0.0}
case "$VERSION" in
	1.[0-9]*.[0-9]*) ;;
	*) echo "VERSION must look like 1.2.3" >&2; exit 1 ;;
esac

if [ "$(dpkg --print-architecture)" != i386 ]; then
	echo "Build this package in an i386 Debian Trixie environment (OpenFrame is 32-bit)." >&2
	exit 1
fi

ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
make -C "$ROOT" clean all
STAGE="$ROOT/dist/ofapp-home-assistant-$VERSION"
rm -rf "$STAGE"
mkdir -p "$STAGE/DEBIAN" "$ROOT/dist"
make -C "$ROOT" install DESTDIR="$STAGE"

BINARY="$STAGE/usr/lib/ofapp-home-assistant/openframe-ha-panel"
strip --strip-unneeded "$BINARY"
META="$ROOT/dist/dpkg-shlibdeps"
rm -rf "$META"
mkdir -p "$META/debian"
cat > "$META/debian/control" <<EOF
Source: openframe-ha-panel
Section: misc
Priority: optional
Maintainer: denieuwevorst
Standards-Version: 4.7.2

Package: ofapp-home-assistant
Architecture: i386
EOF
DEPENDS_LINE=$(cd "$META" && dpkg-shlibdeps -O "$BINARY")
DEPS=$(
	printf '%s\n' "$DEPENDS_LINE" |
		sed 's/^shlibs:Depends=//' |
		awk -F, '{
			for (i = 1; i <= NF; i++) {
				gsub(/^[[:space:]]+|[[:space:]]+$/, "", $i)
				if ($i !~ /^libsdl2-([[:space:](]|$)/) {
					if (out != "") out = out ", "
					out = out $i
				}
			}
		}
		END { print out }'
)
rm -rf "$META"
DEPS="openframe-sprite, ca-certificates${DEPS:+, $DEPS}"
SIZE=$(du -sk "$STAGE" | awk '{print $1}')
cat > "$STAGE/DEBIAN/control" <<EOF
Package: ofapp-home-assistant
Version: $VERSION
Architecture: i386
Section: misc
Priority: optional
Maintainer: denieuwevorst
Installed-Size: $SIZE
Depends: $DEPS
Description: Native Home Assistant dashboard for OpenFrame
 A lightweight, fixed-size Home Assistant WebSocket dashboard for the
 OpenFrame Sprite interface. SDL2 is supplied by openframe-sprite without Mesa.
X-Sprite-Name: Home Assistant
X-Sprite-Kind: app
X-Sprite-Icon: HA
X-Sprite-Color: 03a9f4
X-Sprite-Allow: network
EOF
chmod 0644 "$STAGE/DEBIAN/control"
find "$STAGE/usr" -type f -exec chmod go-w {} +
dpkg-deb --root-owner-group --build "$STAGE" "$ROOT/dist/ofapp-home-assistant_${VERSION}_i386.deb"
echo "Built $ROOT/dist/ofapp-home-assistant_${VERSION}_i386.deb"
