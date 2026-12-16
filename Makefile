CC ?= gcc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -Werror -Wno-unused-parameter -march=atom
CPPFLAGS += -D_GNU_SOURCE -DOFHA_VERSION=\"1.2.1\"
LDLIBS += $(shell $(PKG_CONFIG) --libs sdl2 libwebsockets) -lm
SDL_CFLAGS := $(shell $(PKG_CONFIG) --cflags sdl2)
LWS_CFLAGS := $(shell $(PKG_CONFIG) --cflags libwebsockets)
APP_SOURCES := src/main.c src/json.c src/config.c src/model.c src/protocol.c src/ha.c src/ui.c
TEST_SOURCES := src/json.c src/config.c src/model.c src/protocol.c tests/core_tests.c

.PHONY: all test test-kiosk check install clean package

all: build/openframe-ha-panel

build/openframe-ha-panel: $(APP_SOURCES) src/*.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SDL_CFLAGS) $(LWS_CFLAGS) $(APP_SOURCES) -o $@ $(LDLIBS)

build/core_tests: $(TEST_SOURCES) src/*.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc $(TEST_SOURCES) -o $@ -lm

test: build/core_tests test-kiosk
	./build/core_tests config/dashboard.example.json

test-kiosk:
	./tests/kiosk_tests.sh

check: test build/openframe-ha-panel
	./build/openframe-ha-panel --check --config config/dashboard.example.json
	./scripts/check-manifest.sh

install: all
	install -Dm755 build/openframe-ha-panel $(DESTDIR)/usr/lib/ofapp-home-assistant/openframe-ha-panel
	install -Dm644 sprite/home-assistant.app $(DESTDIR)/usr/share/sprite/apps/home-assistant.app
	install -Dm644 config/dashboard.example.json $(DESTDIR)/usr/share/ofapp-home-assistant/dashboard.example.json
	install -Dm755 scripts/configure.sh $(DESTDIR)/usr/bin/openframe-ha-panel-configure

package: build/openframe-ha-panel
	./scripts/package.sh "$(VERSION)"

clean:
	rm -rf build dist
