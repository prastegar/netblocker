# Contributing to netBlocker

For console setup and everyday use, see the [user guide](README.md). Pick the next task from the [roadmap](ROADMAP.md).

## Contribution terms

Read the [project license](LICENSE) before contributing. Only submit material you have the right to license under those terms. Keep third-party notices intact and identify any new dependencies and their licenses. Disable AI assistants and automated AI review for files covered by this license.

Contributors keep copyright in their work. The public license grants no commercial rights. Before including outside contributions in a commercial offer, the maintainer must obtain any additional rights needed from the relevant contributors in writing.

## Build a PS5 release on macOS

Start in a fresh source directory with Homebrew and Python 3 installed. From the directory containing the Makefile, run

```sh
make setup
make release
(cd release && shasum -a 256 -c netBlocker.elf.sha256)
```

The ELF and `release/PPSA48753.zip` share one validated title file set and a fresh pairing token. For the standard install, deploy only `release/netBlocker.elf`. For store testing install the ZIP first and run the same build’s ELF. Rebuilding the same version changes the pair. See [macOS setup and pinned dependencies](docs/INSTALL.md#build-on-macos).

The standard build leaves app update checks disabled. For a signed update channel, follow [Signed app updates](docs/UPDATES.md) before publishing the first release. Set `NB_REPOSITORY=owner/repo` when building for that channel.

## Test a change

Run `make test` and `make test-sdl` on Linux. For UI changes, run `make screens` and check controller prompts, long labels and empty states. Use the [verification checklist](docs/verification.md) for console tests. Include the firmware, loader, ShadowMountPlus version and test results with reports of console issues. Remove pairing secrets, private URLs and unrelated lookup history from logs.

## Game detection and the tile library

The PS5 service compiles [PS Game State Lib](https://github.com/StonedModder/ps-game-state-lib) into the ELF. The detector polls about every 800 ms when a saved profile, active title redirect or scoped capture needs a title. It accepts medium or high confidence active readings and expires samples 1.6 seconds after the request. Linux tests use a simulated detector.

The picker queries ShadowMountPlus at `127.0.0.1:10101` and reads accessible metadata in `/user/appmeta/<title ID>/` and `/data/homebrew/<title ID>/sce_sys/`. It holds up to 2,048 IDs and displays ten tiles per page. Missing or unsupported artwork falls back to initials. The picker accepts a 4 MiB API response and non-interlaced 8-bit PNGs up to 4 MiB and 1024 × 1024 pixels.

## How the app and service work

The service verifies a compressed copy of the title against a SHA-256 file table before installing it under `/data/homebrew/PPSA48753`. A store title carries `assets/netBlocker-store.txt` in place of installer ownership. The service checks its files read-only and refuses automatic ELF replacement. A dashboard worker owns the policy editor, imports and local socket. The DNS thread publishes status in memory and keeps answering lookups while Media is closed.

The foreground title connects to `127.0.0.1:19780`. A build-specific token pairs the two components over loopback. Treat the console as a trusted environment. The protocol is local and unencrypted. NBIP version 1 carries button commands and bounded snapshots. Version 0.10.2 requires snapshot schema 7 in both components. A diagnostic page travels only during diagnostics and lookup actions. An unchanged state needs only a 16-byte reply. The title validates the state before publishing it to the SDL thread. A broken connection triggers automatic retries and discards queued input.

A health check registers one short-lived local UDP socket and its exact DNS question before sending. The listener consumes the match once. The request uses normal policy. Only user-facing accounting and capture are skipped. The service keeps a typed result for up to five minutes and formats the result into the existing snapshot text fields. Do not treat successful self-tests as evidence that PS5 settings route clients through netBlocker.

The DNS thread records up to 96 recent events. The dashboard filters a copy and groups repeated denials by exact host and observed title. Only aggregate counters reach `games.txt`. A separate writer checkpoints changed counters. The dashboard owns settings writes and applies scheduled downloads only after checking that the list still matches. The backup stores a versioned policy, cached lists and the app update preference. Restore assigns fresh cache IDs and validates the staged policy before replacing the manifest.

The renderer rasterizes bundled Inter outlines and geometric controls on the CPU, caching glyphs and the background at the current output size. SDL presents the result via an accelerated streaming texture when available, with a window surface fallback. The layout fits a centered 16:9 area. On shutdown the foreground app joins the socket worker before releasing the controller, graphics, SDL and network resources.

The daemon stores `policy.txt`, `cache/` and `import/` in `/data/netBlocker` on PS5 or `./netBlocker-data` on Linux. Only the daemon writes policy and cache files. The policy header is `netBlocker/2` followed by a revision number. The DNS thread checks the file every 500 ms. It keeps the last working policy on a failed reload and returns SERVFAIL if the initial policy cannot be loaded. Back up the entire directory to keep the policy and its cache consistent.

The service accepts up to 48 pending upstream queries with a two-second timeout. Compiling large lists during a reload can temporarily delay lookups. The 300,000-entry test ran on Linux. Measure memory and latency on the console before relying on that limit.

## Develop on Linux

Install a C11 compiler, Git, Make, pkg-config, libcurl, OpenSSL and zlib development files, Python 3 with Pillow, fontTools and cryptography, and the OpenSSL CLI. The interactive dashboard also needs SDL2 development headers. Debian and Ubuntu package names are `build-essential git pkg-config libcurl4-openssl-dev python3-pil python3-fonttools python3-cryptography libssl-dev zlib1g-dev openssl libsdl2-dev zbar-tools`. The QR check uses libzbar from the zbar-tools package.

| Command | Purpose |
| --- | --- |
| `make test` | Run the DNS, policy, protocol, import, rendering and packaging tests without SDL2 headers |
| `python3 tests/release_qr.py` | After `make test`, decode the waiting and pairing screens at 720p, 1080p and 4K |
| `make test-sdl` | Test paired startup, offline Circle, stalled pairing, termination and reconnection with SDL’s dummy video driver |
| `make all` | Build the desktop pair from the same source as the console pair |
| `make screens` | Render sample dashboard views under `build/` |
| `make clean` | Clear generated build files |

Stop the desktop pair before running tests. Tests use UDP 1053 and 19779 and TCP 19776 and 19780 on loopback. For interactive use, run `./build/netblockerd` and `./build/netBlocker` in separate terminals. With the default settings, `dig @127.0.0.1 -p 1053 fuk01.ps5.update.playstation.net A` should return NXDOMAIN. Check Activity for the reason **Updates**.

The desktop app maps Page Up and Page Down to the shoulder buttons, arrows to the D-pad, Enter or Space to Cross, Escape to Circle (desktop uses its own exit flow), Delete or Backspace to Square, F5 to Triangle and F10 to Options. Use the on-screen keyboard to enter text.

See [verification notes](docs/verification.md) for test coverage.

## Build dependencies

The macOS script downloads [PacBrew](https://github.com/ps5-payload-dev/pacbrew-repo) 0.41.1 and checks its SHA-256 digest. The title uses [native app tooling](https://github.com/drakmor/ps5-native-app-boilerplate) with [macOS build support](https://github.com/kvaps/syobon-action-ps5/tree/9469362). The build extracts toolchain files, an SDL portability shim and notices at revision `9469362`. It records the resolved commit in `assets/BUILD.txt` inside the installed title. Review the external build scripts and licensing terms before running or redistributing the output.

The included Inter fonts are under the [SIL Open Font License](fonts/OFL.txt). The tile and launch background are supplied ready to use. To regenerate them, install Inter, Inkscape and ImageMagick, then run `python3 tools/title/art.py` from the project root.
