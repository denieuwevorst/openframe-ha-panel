# OpenFrame display apps

Two independent Sprite add-ons for the O2 Joggler/OpenFrame 800x480 touchscreen
are included:

- **Web Kiosk**: a generic Luakit/WebKitGTK browser for any HTTP or HTTPS URL.
  It starts fullscreen, retains site cookies and local data, and is the installer
  described in [Install the generic Web Kiosk](#install-the-generic-web-kiosk).
- **Native Home Assistant panel**: a separate, optional C application that connects
  directly to the Home Assistant WebSocket API without a browser runtime.

Neither application is required by the other.

The native panel uses Sprite's Mesa-free SDL2 stack through Xwayland. It does not
use Chromium, Electron, WebKit, a browser kiosk, ESPHome, or an ESPHome device
emulator.

Version 1 displays JSON-selected weather, light, information, and media-player
entities. It subscribes to Home Assistant `state_changed` events, fetches initial
states, toggles lights, starts/pauses media, and changes media volume. It reconnects
automatically and shows connection, authentication, and command errors on screen.

## Native dashboard architecture

```text
Home Assistant <==WSS==> libwebsockets --> protocol/model state --> SDL software UI
                                   ^             |
                                   |             +--> call_service commands
                      Sprite app sandbox (192 MiB cap)
                      HOME: /var/lib/sprite-apps/home-assistant
```

- `src/ha.c`: persistent HA WebSocket session, authentication, reconnect, initial
  state fetch, state subscription, and outbound command queue.
- `src/protocol.c` and `src/model.c`: HA JSON protocol decoding and entity state.
- `src/json.c`: small internal JSON parser; no Jansson or browser runtime.
- `src/ui.c`: fixed 800x480 software-rendered touchscreen and controls.
- `src/config.c`: strict local dashboard configuration parsing.
- `sprite/home-assistant.app`: the Sprite launcher and sandbox manifest.
- `scripts/configure.sh`: installs configuration and token into Sprite's private
  per-app state directory with restrictive permissions.
- `scripts/package.sh`: creates an i386 installable `ofapp-home-assistant` package.
- `scripts/install-kiosk.sh`: installs the separate generic Luakit kiosk app.
- `sprite/openframe-kiosk.app`: the neutral Sprite manifest for that kiosk.

On the target, Sprite supplies SDL2 at `/opt/sprite/lib` and starts the app with
`SDL_VIDEODRIVER=x11`. The package deliberately does not depend on Debian SDL2, so
installation cannot pull Mesa onto the OpenFrame.

## Native dashboard requirements

- Debian Trixie OpenFrame image with `openframe-sprite`
- O2 Joggler/OpenFrame 1 or another Sprite device at 800x480
- Home Assistant reachable over `ws://` or `wss://`
- A Home Assistant long-lived access token

Use a valid certificate for `wss://`; certificate verification is intentionally
enabled. Plain `ws://` is useful only on a trusted local network.

## Configure the native Home Assistant dashboard

1. In Home Assistant, open your user profile, create a **Long-lived access token**,
   and keep it private.
2. Install the package as described below.
3. Copy and edit the example as the normal `of` user:

```sh
cp /usr/share/ofapp-home-assistant/dashboard.example.json ~/ha-dashboard.json
editor ~/ha-dashboard.json
```

The URL is HA's WebSocket endpoint, normally
`wss://homeassistant.local:8123/api/websocket` or `ws://<HA-address>:8123/api/websocket`.
Edit the cards and entity IDs for your installation. Supported card types are:

| `type` | `entity` domain | Display/control |
|---|---|---|
| `weather` | `weather` | condition, temperature, humidity |
| `light` | `light` | state and tap-to-toggle |
| `media_player` | `media_player` | title, volume minus/plus, play/pause |
| `info` | any readable entity | state plus optional configured `unit` |
| `number` | `number` | touch slider, using the entity's min/max values |
| `switch` | `switch` | tap-to-toggle switch |
| `select` | `select` | tap to cycle through its available options |

Set `"control": "slider"` on a light or media-player card to replace its buttons
with a drag slider. Slider cards span the full three-tile control row. Lights
use tap-to-toggle above the brightness slider; media players keep play/pause
above the volume slider. The fixed layout accepts at most 2 weather cards,
9 control-tile slots, and 1 media player overall. Entity IDs must be unique.

When the media integration uses a separate number entity for hardware volume,
link it to the media card:

```json
{
  "type": "media_player",
  "entity": "media_player.woonkamer",
  "label": "Zone 1",
  "control": "slider",
  "volume_entity": "number.zonepro_zone1_volume"
}
```

The play/pause controls still target the media player, while the linked number
entity provides slider state and receives `number.set_value`.

The token is **not** part of `ha-dashboard.json`. Install the local configuration
and token into the sandboxed Sprite app state:

```sh
sudo openframe-ha-panel-configure ~/ha-dashboard.json
```

The command checks the JSON, prompts for the token without echoing it, and writes
both `$HOME/config.json` and `$HOME/token` as the Sprite DynamicUser with mode
`0600`. Close and reopen the Home Assistant tile after configuration. A token is
never written to this repository or to a world-readable `/boot` settings file.

## Build and test

The OpenFrame is i386, so build the package in an i386 Debian Trixie chroot/container
or matching OpenFrame build environment:

```sh
sudo apt update
sudo apt install --no-install-recommends \
  build-essential pkg-config libsdl2-dev libwebsockets-dev
make test
make check
make package VERSION=1.2.1
```

`make test` runs the parser, configuration, HA message, and entity-model tests.
`make check` also builds the native client and validates the sample configuration
without opening a display. The package command writes:

```text
dist/ofapp-home-assistant_1.2.1_i386.deb
```

The build host's `libsdl2-dev` is a build dependency only. `scripts/package.sh`
removes SDL2 from generated runtime dependencies and requires the Mesa-free
`openframe-sprite` package instead.

## Install the generic Web Kiosk

The kiosk targets a Debian Trixie/i386 OpenFrame image with `openframe-sprite`
already installed. On the target, from a checkout of this repository, run:

```sh
sudo ./scripts/install-kiosk.sh
```

The script prompts for an HTTP or HTTPS URL. For unattended installation or to
replace the configured URL, pass it explicitly:

```sh
sudo ./scripts/install-kiosk.sh --url https://example.com/display
```

It validates the i386/Trixie platform and Sprite prerequisite, installs
`luakit`, CA certificates, fonts, and X11 D-Bus support from Debian, and places
the launcher, Luakit configuration, and Sprite manifest in their system
locations. An existing URL and browser profile are preserved on rerun unless a
new `--url` is supplied. `--no-deps` is available for images whose packages have
already been provisioned.

Open **Web Kiosk** from Sprite's home screen. To make it the dedicated display,
touch and hold its tile and select **Open at startup**. The launcher uses the
app-private Sprite home as its XDG configuration, data, and cache roots, so
cookies, login sessions, local storage, and site data survive restarts. Sign in
from the touchscreen when a site requests authentication; no credentials are
stored in this repository or the URL configuration unless the entered URL itself
contains them.

Uninstall without deleting login/cookie data:

```sh
sudo ./scripts/install-kiosk.sh --uninstall
```

To remove the app and its persistent browser profile:

```sh
sudo ./scripts/install-kiosk.sh --uninstall --purge
```

The Debian packages are intentionally retained during uninstall because another
application may use them. A Home Assistant deployment can use the kiosk with its
ordinary browser URL (for example, `http://homeassistant.local:8123`), but the
kiosk itself is not tied to Home Assistant.

## Install the native dashboard on an OpenFrame

Transfer the i386 package to the OpenFrame, then run:

```sh
sudo apt install ./ofapp-home-assistant_1.2.1_i386.deb
sudo openframe-ha-panel-configure /usr/share/ofapp-home-assistant/dashboard.example.json
```

Replace the sample path with the edited `~/ha-dashboard.json` in the second command.
Open **Home Assistant** from Sprite's home screen. To make it the dedicated display,
touch and hold its tile and select **Open at startup**.

For live diagnostics:

```sh
sudo journalctl -u sprite-app-home-assistant.service -f
```

If HA is unreachable, the panel keeps its last state and retries every five seconds.
Authentication failure, token permissions, connection errors, and rejected service
calls are shown in the header and written to the service journal.

## Validation limits

Automated checks cover the internal JSON parser, config constraints, HA handshake
message shapes, service payloads, initial `get_states` results,
`state_changed` updates, Sprite manifests, installer idempotence, URL validation,
uninstall behavior, and kiosk persistence paths. The kiosk is not started in CI.
Actual Luakit/WebKitGTK rendering, touchscreen calibration, X11 presentation,
site-specific input behavior, TLS trust, LAN performance, Atom CPU use, the
Sprite app startup command, and Sprite's private state-directory mapping must be
validated on an O2 Joggler. Disabling WebKit compositing is an explicitly
untested Joggler-specific workaround intended to favor reliable software
rendering.
