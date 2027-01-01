# Verification for 0.10.2

## Repeat the host checks

Use a fresh extraction on Linux with the packages listed in [Contributing](../CONTRIBUTING.md#develop-on-linux). Stop any existing desktop instance first. The suite uses temporary directories, temporary certificates, loopback sockets and simulated upstreams. The installer and release tests use synthetic Media files and Linux executables.

```sh
make check-source
make -j4 test
make test-sdl
python3 tests/release_store.py
python3 tests/pages.py
python3 tests/release_qr.py
make screens
NB_SCREEN=3840x2160 build/screen > build/overview-4k.ppm
```

The SDL tests use the GNU linker's wrapping support to inject real SDL controller and termination events into a separate test binary. Release builds exclude the test harness. The isolated title build compiles a copy of the exact source set staged by the macOS script, using a host compiler.

| Area | Host checks |
| --- | --- |
| DNS | IPv4 and IPv6, filtering and forwarding, malformed upstream data, reload and last working policy, 300,000 domains |
| App picker | Simulated ShadowMountPlus library, local metadata, duplicate IDs, rejected paths, full pages, damaged and missing icons, profile reuse, manual input, game-scoped redirects and diagnostic selection |
| Presets | All three switches enabled with a fresh policy, explicit earlier PSN setting preserved and DNS queries blocked in Filter mode |
| Routing | Local A and AAAA responses, missing family and HTTPS suppression, TTL, title changes, rule priorities, protected domains, manual pause, simulated monotonic expiry, save review, export and disabled imports, duplicate rejection, diagnostics and loopback upstream comparison |
| Games | Title-keyed counters after reorder and restart, automatic activation alerts, manual override and quiet mode, diagnostic shortcut and capture timeout |
| Live activity | Host search, grouping by title, exact host timers at all three durations, live upstream resolution, lockdown and profile enforcement |
| Maintenance | Controller-driven DNS probe with a local upstream, local denial check, simulated game totals, capture and live Activity unchanged by probes, same-name client counted, report invalidation, simulated HTTPS schedule, retention on failure, backup and restore, rejection of corrupt data |
| Game diagnostics | Time limit and scope, late replies across runs, grouped hits and overflow, filter and pagination, malformed snapshots, IPv4 and IPv6 capture while disconnected, unchanged policy, reopen and clear, upstream answers, NXDOMAIN, SERVFAIL, empty and truncated replies and timeout |
| Recovery | Occupied dashboard and DNS ports, automatic retry, immediate retry, closed dashboard, duplicate launch, simulated initialization and bind failures |
| Profiles and lists | Manual timers, simulated title changes, rule priorities, cache replacement, import shortcuts, TLS hostname verification, cancellation, redirects and HTML rejection |
| Protocol | Wrong pairing, malformed headers, request ordering, oversized responses, truncated state, stale draft omission, live edits and close |
| Controller hints | Face buttons and the three-line menu at 720p, 1080p and 4K. On and off rendering in the blocklist, profile, update and redirect screens. Repeated direction input, cancellation and review before pausing. |
| Rendering | Fifteen controller sequences at 1920 × 1080 plus 1280 × 720, 1366 × 768, 2560 × 1440, 3840 × 2160 and a 4:3 window |
| Pairing diagnostics | Simulated permission denial, explicit rejection, malformed response, matching log IDs and exclusion of the private token from service status |
| Console input | Host build of the PS5 entry point and renderer with Linux sockets and SDL. Circle opens a local guide after a denied connection, rejected build, stalled handshake or successful pairing. Both dismissal buttons and simulated system termination are exercised. |
| Desktop shutdown | Circle while offline, Circle and system termination during a stalled handshake, teardown order, reconnect after a broken handshake and paired startup |
| Platform | Simulated console network initialization failure, pool failure, valid pool ID zero, repeated startup and cleanup |
| Installation | Managed 0.3.1, 0.3.3, 0.4.0, 0.4.1, 0.4.2, 0.5.0, 0.6.0, 0.7.0, 0.7.1, 0.8.0, 0.9.0 and 0.10.0 metadata upgrades, retained data and backup, file repair, modes, interrupted swaps, unexpected files and symbolic links |
| Store | ZIP structure, bytes and modes, catalog checksum, alternate build rejection, read-only validation, missing marker, update restrictions and simulated four-asset draft |
| Updates and transfer | Embedded trust store, timed checks, opt-in installation, deferred prompts, loader-only alerts, invalid downloads and signed rollback fixtures, simulated FTP transfer, read-only web and registration diagnostics |

The local Linux run used GCC and the installed SDL2 runtime with temporary ABI declarations because the development headers were unavailable. Those declarations are excluded from the archive. The included CI workflow installs the SDL2 development package. For the previous 0.4.0 build, AddressSanitizer and UndefinedBehaviorSanitizer covered state decoding and seven 4K views. Leak detection was disabled because it could not run under tracing.

## Built-in game detection

An offline build test creates a temporary Git repository, checks revision and license handling, rejects an incompatible header and compiles the adapter with the host compiler. The host DNS fixture substitutes a local C function for the console query. It exercises the worker, title selection and expiry through real loopback DNS. It cannot verify the upstream checkout, PS5 linking, console permissions, or game recognition. Confirm the upstream revision and the installed PS-Game-State-Lib-LICENSE.txt when building the release.

## PS5 checks still required

Test v0.10.2 separately. Record the loader, firmware, ShadowMountPlus version, installation route, build ID and both release hashes. Earlier results apply only to those builds.

1. Restore working DNS and upgrade an existing v0.10.1 ELF-only setup. Confirm version 01.010.002, saved rules, DNS activity, closing guide and successful reopen.
2. Follow [store setup](INSTALL.md#store-dashboard). Test the exact ZIP and ELF you intend to distribute. Open the dashboard before starting the ELF to check waiting guidance. Start the ELF once. Confirm verification in install.log, successful pairing, both DNS listeners and persistent settings after reopening.
3. Verify that automatic installation and rollback remain disabled in store mode. Check reboot behavior, autostart and a second launch. Confirm the dashboard stays in place. Restore the original DNS settings before stopping the service.
4. Record whether you tested manual extraction or the actual store client. Repeat with the store client when available to check folder layout, modes, updates and removal.
5. On a quiet test setup, run the DNS health check during a capture. Confirm the test adds no client rows or blocks. Send a new real query for the same host and confirm it is counted once. Check expiry after five minutes and a changed resolver.
6. In a separate test installation, try an unmatched ELF with a store dashboard. Confirm rejection and unchanged store files. Restore the exact pair. Check the QR on a TV from normal viewing distance. Verify the destination after publication.

Check the picker against ShadowMountPlus 1.7 BETA12 and compare displayed names and IDs to installed games and Media apps. Test automatic profiles with the standalone detector stopped. Follow the [foreground checks](INSTALL.md#verify-automatic-game-detection). Verify that the timer continues when switching to the game, check DNS routing and compare any scoped results with the actual reported title. The included screenshots use simulated data. No Jackbox traffic or PSN session was tested.

The native socket option, PS5 shell closure, macOS cross-build, PS5 linking, actual Media registration and runtime behavior are unverified. A host test cannot confirm the cause or resolution of CE-108255-1.

1. Build on macOS, verify the output checksum, then follow the [upgrade instructions](INSTALL.md#upgrading-netblocker). Check loader size limits. Confirm that registration shows PPSA48753 and 01.010.002.
2. On firmware 13.40 with PLDMGR and ShadowMountPlus 1.7 BETA12, check the service log, PID and changing heartbeat. Verify the policy and list files survived the upgrade.
3. Check DualSense navigation, Options, text entry and shoulder buttons. Read the UI dimensions in Overview → Options. Inspect both waiting and connected screens at the available output modes. Measure memory and responsiveness at 4K.
4. Check the Circle guide and dismiss it with Cross. Close through the system menu and reopen. Confirm DNS remains active and a new lookup appears in Activity. Check a list refresh and the console's HTTPS trust store behavior.
5. For the offline test, restore working DNS before stopping the service. Start the already installed Media title with no running ELF. Press Circle on the waiting screen. Verify that it opens the guide and that Circle again dismisses it. Start the paired ELF once, verify automatic connection and test closure through the system menu.
6. If a failure recurs, capture the screen state, error code, logs and final dashboard teardown stage if available. Remove private details before sharing.

## Verify network tools on PS5

- Run **Overview → □ → DNS health check** with a working resolver, then repeat when offline. Confirm that lookups continue while the dashboard is open.
- Open a saved game, check the activation alert, return to **Activity** and compare the title ID and repeated blocks with the time the game was active. Disable alerts and repeat.
- Test a five-minute exception on a harmless blocked test name. Verify exact-host scope, expiry and cancellation. Check that the dashboard remains usable on a busy network.
- Export settings, copy the backup off the console, change a rule and restore. Verify profiles, redirects, list contents and automatic update preferences. Check game totals again after restarting.
- Test a scheduled list refresh with Media closed. Record the results when the list is unavailable.

## Test the updater on PS5

Use two builds from the same signing key with increasing version numbers. Test on a dedicated release channel before distributing a stable update. Public drafts and pre-releases do not exercise the Latest download route. Keep a backup of the initial ELF and settings.

1. With the older build at the managed path and automatic updates off, leave Media closed for at least 30 seconds. Verify the console notice. Open Media, select **Later** and confirm the same version stays installed. Reopen Media and select **Update now**.
2. Confirm lookups continue until you choose to restart. Follow the [activation steps](UPDATES.md#activate-or-restore-a-version). Verify the running version, updated tile, saved rules and DNS activity.
3. Restore the earlier release and restart. Turn **Automatic updates** on. Verify a new release is saved without a prompt. Restart and confirm the setting was retained. Roll back once more and check that automatic installation is off.
4. With only a PLDMGR-managed copy outside the managed path, verify notification and loader guidance. Check that the loader copy is unchanged.

## Additional sample views

These screenshots use illustrative data. The Linux host rendered them with the PS5 layout compiled into the C renderer.

![Adding an HTTPS source](keyboard.png)

![Recent activity](activity.png)

## Additional 0.6.0 checks

AddressSanitizer and UndefinedBehaviorSanitizer covered the routing unit executable and seven 3840 × 2160 views, including the routing list, editor, confirmation, keyboard, action menu, a prefilled redirect and resolver entry. Leak detection was disabled. The resolver fixture uses a local test service. The foreground fixture calls a simulated C detector. Native console linking, actual foreground timing, game compatibility and external DNS connectivity still need hardware verification.
