CC ?= cc
HOST_CC ?= cc
VERSION := $(shell cat VERSION)
VERSION_FLAG := -DNB_VERSION='"$(VERSION)"'
FLAGS := -pthread $(VERSION_FLAG) -std=c11 -O2 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L -Isrc -Ibuild $(CFLAGS)
DNS := src/health_probe.c src/history.c src/diagnostics.c src/platform.c src/service.c src/focus.c src/policy.c src/routing.c
DAEMON := $(DNS) src/maintenance.c src/backup.c src/health.c src/catalog.c src/thumbnail.c src/dashboard.c src/display.c src/ui.c src/import.c src/state_export.c src/protocol.c
CLIENT := src/display.c src/protocol.c src/state_decode.c
TITLE := native/title.c src/platform.c src/render.c $(CLIENT)
SDL_CFLAGS ?= $(shell pkg-config --cflags sdl2)
SDL_LIBS ?= $(shell pkg-config --libs sdl2)
HEADERS := $(wildcard src/*.h)
BUNDLE := src/installer.c src/updates.c src/storage.c build/bundle.c build/blobs.S
DAEMON_INPUTS := VERSION $(DAEMON) $(HEADERS) build/pairing.h
PS5_BIN := $(PS5_PAYLOAD_SDK)/bin

.PHONY: check-source check-assets all release test test-sdl screens clean

# Desktop and console use the same two entry points.
all: build/netblockerd build/netBlocker

# Check the actual dashboard wire format with a host compiler before SDK setup.
check-source: | build
	python3 tools/check_source.py
	@for file in $(DAEMON) $(TITLE) src/installer.c src/updates.c src/storage.c \
	    src/health_probe.h src/release_qr.h src/net.h src/ui.h src/view.h src/state_decode.h src/state_export.h \
	    src/backup.h src/maintenance.h src/history.h tests/state_decode.c tools/title/store_zip.py; do \
	    if [ ! -f "$$file" ]; then \
	        echo "Missing $$file. Restore the complete netBlocker $(VERSION) source tree." >&2; exit 1; \
	    fi; \
	done
	$(HOST_CC) -std=c11 -DPS5=1 -Isrc tests/state_decode.c src/state_decode.c src/state_export.c src/protocol.c -o build/check-source
	build/check-source

release: check-source
	bash tools/macos-release.sh

build:
	mkdir -p $@

build/type.h: tools/font.py fonts/*.ttf | build
	python3 tools/font.py

check-assets:
	python3 tools/title/assets.py

build/pairing.h: Makefile | build
	python3 -c 'import secrets; print("#define NB_PAIR_TOKEN \""+secrets.token_hex(32)+"\""); print("#define NB_BUILD_ID \""+secrets.token_hex(5)+"\"")' > $@.tmp
	mv $@.tmp $@

build/netblockerd: $(DAEMON_INPUTS)
	$(CC) $(FLAGS) -pthread $(DAEMON) $$(pkg-config --cflags --libs libcurl) -lz -lm -o $@

build/netBlocker: VERSION $(TITLE) $(HEADERS) build/type.h build/pairing.h
	$(CC) $(FLAGS) $(SDL_CFLAGS) $(TITLE) $(SDL_LIBS) -lm -o $@

# Internal release step. The native toolchain builds the paired foreground title.
build/netBlocker.elf: game-state/fg_state.c game-state/fg_state.h game-state/fg_member.h game-state/LICENSE game-state/REVISION $(DAEMON_INPUTS) $(BUNDLE) build/app.bin build/roots.pem build/receipt.bin
	"$(PS5_BIN)/prospero-pkg-config" --print-errors --modversion libcurl
	"$(PS5_BIN)/prospero-clang" $(VERSION_FLAG) -std=gnu11 -O2 -Wall -Wextra -DPS5=1 -DNB_BUNDLE -Ibuild -Isrc -pthread \
		$$("$(PS5_BIN)/prospero-pkg-config" --cflags libcurl) -Igame-state $(DAEMON) game-state/fg_state.c $(BUNDLE) \
		$$("$(PS5_BIN)/prospero-pkg-config" --static --libs libcurl) -lcrypto -lz -lSceNet -lkernel_sys -lm -o $@

# Host integration build, called inside the temporary assembly fixture.
build/testbundle: tests/startup.c $(DAEMON_INPUTS) $(BUNDLE) build/app.bin build/roots.pem build/receipt.bin
	$(CC) $(FLAGS) -DNB_BUNDLE -pthread $(DAEMON) $(BUNDLE) tests/startup.c \
		-Wl,--wrap=net_start,--wrap=bind $$(pkg-config --cflags --libs libcurl openssl zlib) -lm -o build/netBlocker.elf

build/screen: VERSION tests/screen.c src/render.c src/protocol.c src/state_export.c src/state_decode.c src/ui.c src/policy.c src/routing.c $(HEADERS) build/type.h build/pairing.h
	$(CC) $(FLAGS) -DNB_RELEASE_LINK -DNB_CONSOLE_PREVIEW $(filter %.c,$^) -lm -o $@

build/unit: VERSION tests/unit.c src/ui.c src/policy.c src/routing.c src/import.c $(HEADERS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) $$(pkg-config --cflags --libs libcurl) -o $@

build/testd: $(DNS) tests/probe.c tests/foreground/fixture.c tests/foreground/notice.c tests/foreground/fg_state.h tests/foreground/fg_member.h $(HEADERS) | build
	$(CC) $(FLAGS) -pthread -DNB_FOCUS_FIXTURE -Itests/foreground -DTEST_UPSTREAM -DUPSTREAM_PORT=19779 $(filter %.c,$^) -o $@

build/fetch: VERSION tests/fetch.c src/import.c src/policy.c src/routing.c $(HEADERS) | build
	$(CC) $(FLAGS) -DNB_CA_FILE='"ca.pem"' $(filter %.c,$^) $$(pkg-config --cflags --libs libcurl) -o $@

build/bench: tests/bench.c src/policy.c src/routing.c src/net.h | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/profiles: tests/profiles.c src/ui.c src/policy.c src/routing.c $(HEADERS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/codec: tests/codec.c $(CLIENT) $(HEADERS) build/pairing.h
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/transport: tests/transport.c src/display.c src/protocol.c src/display.h src/protocol.h build/pairing.h
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/protocol: tests/protocol.c src/protocol.c src/protocol.h | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/state_export: tests/state_export.c src/state_export.c src/protocol.c $(HEADERS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/state_decode: tests/state_decode.c src/state_decode.c src/state_export.c src/protocol.c $(HEADERS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/platform: tests/platform.c src/platform.c src/platform.h | build
	$(CC) $(FLAGS) -DPS5=1 $(filter %.c,$^) -o $@

build/diagd: $(DAEMON_INPUTS) tests/foreground/fixture.c tests/foreground/notice.c tests/foreground/fg_state.h tests/foreground/fg_member.h
	$(CC) $(FLAGS) -pthread -DNB_CATALOG_PORT=19776 -DTEST_UPSTREAM -DUPSTREAM_PORT=19779 \
	    -DNB_FOCUS_FIXTURE -Itests/foreground tests/foreground/fixture.c tests/foreground/notice.c $(DAEMON) $$(pkg-config --cflags --libs libcurl) -lz -lm -o $@

build/diagnostics: tests/diagnostics.c src/diagnostics.c src/ui.c src/policy.c src/routing.c src/protocol.c src/state_export.c src/state_decode.c $(HEADERS) | build
	$(CC) $(FLAGS) -pthread $(filter %.c,$^) -o $@

build/routing: tests/routing.c src/routing.c src/ui.c src/policy.c src/protocol.c src/state_export.c src/state_decode.c $(HEADERS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/intelligence: VERSION tests/intelligence.c src/backup.c src/maintenance.c src/health.c src/health_probe.c src/ui.c src/policy.c src/import.c src/routing.c $(HEADERS) | build
	$(CC) $(FLAGS) -DNB_CA_FILE='"ca.pem"' $(filter %.c,$^) $$(pkg-config --cflags --libs libcurl) -lz -o $@

build/health_probe: tests/health_probe.c src/health_probe.c src/health_probe.h | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

test: build/health_probe build/intelligence build/routing build/diagd build/diagnostics build/platform build/state_decode build/state_export build/protocol build/transport build/profiles build/bench build/fetch build/unit build/testd build/screen build/netblockerd build/codec check-assets
	build/health_probe
	python3 tests/check_source.py
	python3 tests/source_bundle.py
	build/routing
	python3 tests/catalog.py
	python3 tests/routing.py
	build/diagnostics
	python3 tests/diagnostics.py
	python3 tests/run.py
	python3 tests/controls.py
	python3 tests/detector_build.py
	python3 tests/focus.py
	python3 tests/https.py
	build/codec
	build/transport
	build/platform
	build/protocol
	build/state_export
	build/state_decode
	python3 tests/dashboard.py
	python3 tests/packaging.py
	python3 tests/deploy.py
	python3 tests/check_launch.py

build/lifecycle: VERSION tests/lifecycle.c $(TITLE) $(HEADERS) build/type.h build/pairing.h
	$(CC) $(FLAGS) $(SDL_CFLAGS) tests/lifecycle.c $(TITLE) -Wl,--wrap=SDL_PollEvent,--wrap=connect $(SDL_LIBS) -lm -o $@

# Compile the same isolated source set copied into the native build.
build/staged-title: VERSION tools/stage-title.sh $(TITLE) $(HEADERS) build/type.h build/pairing.h
	rm -rf build/staged-src
	bash tools/stage-title.sh build build/staged-src
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L $(CFLAGS) $(SDL_CFLAGS) build/staged-src/*.c $(SDL_LIBS) -lm -o $@

# Run the actual PS5 foreground entry point against host SDL and sockets.
build/console-lifecycle: VERSION tests/lifecycle.c $(TITLE) $(HEADERS) build/type.h build/pairing.h
	$(CC) $(FLAGS) $(SDL_CFLAGS) -DPS5=1 -c native/title.c -o build/console-title.o
	$(CC) $(FLAGS) $(SDL_CFLAGS) -DPS5=1 -c src/render.c -o build/console-render.o
	$(CC) $(FLAGS) $(SDL_CFLAGS) tests/lifecycle.c build/console-title.o build/console-render.o src/platform.c $(CLIENT) -Wl,--wrap=SDL_PollEvent,--wrap=connect $(SDL_LIBS) -lm -o $@

test-sdl: all build/codec build/lifecycle build/staged-title build/console-lifecycle
	NB_SDL_TEST=1 SDL_VIDEODRIVER=dummy python3 tests/dashboard.py
	SDL_VIDEODRIVER=dummy python3 tests/lifecycle.py

screens: build/screen
	build/screen > build/home.ppm
	build/screen health > build/health.ppm
	build/screen suggestions > build/suggestions.ppm
	build/screen suggestions 5 > build/temporary.ppm
	build/screen apps > build/apps.ppm
	build/screen rules > build/rules.ppm
	build/screen close > build/close.ppm
	build/screen waiting > build/waiting.ppm
	build/screen 11 2 > build/updates.ppm
	build/screen offer > build/update-offer.ppm
	build/screen auto > build/update-auto.ppm
	build/screen external > build/update-loader.ppm
	build/screen conflict > build/recovery.ppm
	build/screen partial 6 > build/partial.ppm
	build/screen denied > build/denied.ppm
	build/screen 10 10 > build/lists.ppm
	build/screen 10 10 4 5 > build/keyboard.ppm
	build/screen 10 10 10 > build/activity.ppm
	build/screen 10 10 10 11 > build/diagnostics-start.ppm
	build/screen diagnostics > build/diagnostics.ppm
	build/screen routing > build/routing.ppm
	build/screen routing 5 2 2 2 2 2 > build/redirect.ppm
	build/screen routing 5 8 > build/trial.ppm
	build/screen 9 2 > build/profiles.ppm
	build/screen 9 2 5 2 > build/editor.ppm

clean:
	rm -rf build

.PHONY: setup preview deploy diagnose
setup:
	bash tools/setup.sh

preview:
	python3 tools/deploy.py

deploy:
	python3 tools/deploy.py --apply

diagnose:
	python3 tools/deploy.py --diagnose
