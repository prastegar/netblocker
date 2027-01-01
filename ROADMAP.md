# netBlocker roadmap

**Current work** — v0.10.2 is a maintenance candidate. Build and verify it on the target hardware before publication. Future version numbers indicate priority and scope. They can change as we test.

**Next development task** — Decide how the dashboard and service exchange setup progress, then implement the first step of guided setup. Track each checkbox in a separate issue or pull request. Link the test evidence before checking it off.

## P0 · v0.10.2 · Accurate diagnostics and recovery

- [x] Keep health checks out of Activity, suggested rules, game lookup totals and diagnostic captures. Apply the same DNS policy to every request.
- [x] Separate listener readiness, resolver results and observed lookups. Expire test results after five minutes and invalidate them when the relevant settings or listener status change.
- [x] Distinguish an unanswered connection, timeout, denied access, pairing rejection, incompatible response and occupied DNS port. Preserve automatic retry and the PS5 closing guide.
- [x] Show the local version and build ID. Include a release QR on official builds and a local-build hint otherwise. Decode the rendered link at 720p, 1080p and 4K.
- [x] Check README image paths and case, source archive overlays, same-version mixed release pairs and package sizes. Keep both installation methods and the existing signed update flow.

### Before release

- [ ] **Mac build** — Commit the final sources, run host CI, build once with the existing key and verify the four assets. Save the build ID, two checksums and size report. Compare with the last approved binaries when available.
- [ ] **ELF-only upgrade** — On the test PS5, restore working DNS before stopping v0.10.1. Upgrade, confirm saved rules and profiles, register Media version 01.010.002, test diagnostics, close Media and reopen it. Verify the service stays active.
- [ ] **Store upgrade** — Test the internal-storage dashboard with its matching ELF. Inspect the launch and rescan flow, pairing recovery, duplicate launch, DNS conflicts and automatic retry. A mismatched ELF must leave store files unchanged. Verify the actual store client separately from ZIP extraction.
- [ ] **Release** — Record firmware, loader, ShadowMountPlus and exact files tested. Publish the tested pair as a preview, verify all public downloads, scan the QR from a TV and check the preview feed. Update the existing catalog entry only after verification. Retain the previous pair for rollback.
- [ ] **Stable promotion** — Exercise signed upgrades, deferral and rollback on a separate test channel. Promote the same approved files when ready.

## P1 · v0.11.0 · First-run setup

1. [ ] **State contract** — Specify service-owned progress, live status and controller actions. Decide between a coordinated schema change and the compatibility work below. Keep schema 7 unchanged. Test reconnects before building the wizard.
2. [ ] **Connect** — Verify a live handshake and the required DNS listener. Offer the existing recovery actions when either fails. Recommend 127.0.0.1 only when IPv4 is ready.
3. [ ] **Check DNS** — Ask users to record their original setting, including Automatic. Run the resolver and local filtering tests. Explain the three fresh-install blocking defaults. Allow retry or defer without changing policy or PS5 settings.
4. [ ] **Confirm traffic** — Start a 15-second window on request after the user returns from PS5 settings. Count only new client lookups. Distinguish forwarded answers, denials, failures and silence. Explain cached answers and offer retry or DNS restoration. A lookup alone cannot verify the system DNS configuration.
5. [ ] **Resume** — Save progress separately from policy, discard stale evidence on service restart, and let returning users reopen setup from Overview. Test closing Media, switching networks and offline startup.

### Timed pause and safe stopping

- [ ] **Pause for 5 or 15 minutes** — Offer only from Filter. Confirm the console-wide effect on PSN, update protection, redirects and profiles. Focus Cancel initially and show a countdown with Resume now. Keep the existing permanent Allow all option separate.
- [ ] **Enforce expiry in the service** — Use a monotonic deadline. Preserve policy edits, recheck delayed replies, and cancel on lockdown, manual mode change, restore or service restart. Test expiration while Media is closed and across suspend on hardware.
- [ ] **Prepare to stop** — Guide DNS restoration while keeping the service available. Defer automatic shutdown until reliable checks for the active network settings and loader lifecycle work on supported systems. Silence alone cannot establish that stopping is safe.

### Compatibility research · Independent release decision

- [ ] Prototype two independent dashboard and service builds. Define supported versions, bounded capabilities, snapshot schemas and stable controller actions. Retain loopback transport and authenticated pairing. Show a remote version only when a validated peer provides one.
- [ ] Separate installed dashboard integrity from wire compatibility. Evaluate signed dashboard manifests. Preserve release asset pairing, read-only store ownership and rollback checks.
- [ ] Test the current exact pair, unsupported pairs, malformed input, upgrades in both orders, missing capabilities and rollback. Require a coordinated first upgrade. If the prototype fails, keep exact pairing and use a new strict schema for the next feature release.

## P1 · v0.12.0 · Troubleshoot a game

- [ ] Add **Review recent blocks** to a saved game and the app picker. Filter by exact title ID. Preserve the selection when focus moves to Media. Offer a targeted five-minute capture for unsaved titles and empty history.
- [ ] Group repeated failures and explain local denials, redirects, upstream errors and missing traffic. Label results **Observed while this game was active** because background apps share DNS. Explain when PSN sign-in may still be required.
- [ ] Offer temporary access only for eligible exact hosts. Reuse 5, 15 and 30 minutes. Preview the controlling rule, console-wide scope and applicable redirect. Keep update protection, lockdown and profile restrictions out of quick suggestions. Include undo and retest using fresh lookups.
- [ ] Test two titles sharing a host, unknown focus, suspension, background traffic, disabled detection and late responses. Never change a rule merely by opening a suggestion.

## P2 · Quality of life and maintainability

- [ ] Extract common controls and one screen from the renderer. Compare screenshots and controller steps at three resolutions before reorganizing the five tabs. Surface recent health, active profile and pause state.
- [ ] Add guided presets with a switch-by-switch preview. Reuse scheduled subscriptions and offline cache. Treat local names as exact-host routing shortcuts and define private-name failure behavior.
- [ ] Add a restore preview and an off-console backup guide. Validate USB access before implementing USB transfer. Allow sharing reviewed restrictions without private lookups, URLs or endpoints.
- [ ] Start desktop assistance with read-only checks and a transfer preview. Detect duplicate installations and avoid copying a second tile into a managed install.
- [ ] Measure the two packaged launch images using the size report. Compare simpler artwork with current BC7 assets. Require a measurable download benefit and console launch tests before changing the format.

## P3 · Separate proposals

- [ ] **Encrypted upstream DNS** — Prototype asynchronous resolution with bounded work, certificate validation, recursion-free bootstrap, explicit fallback choices and failure tests. Keep local denials responsive.
- [ ] **Phone companion** — Measure typing friction and trial an offline import helper. If demand remains, design an opt-in service with protected transport, console approval and expiring sessions. Start with a list preview. Keep the existing dashboard socket local.

## Project references

[User guide](README.md) · [Hardware checklist](docs/verification.md) · [Development](CONTRIBUTING.md) · [Release procedure](RELEASING.md)
