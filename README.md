# netBlocker 0.9.0

netBlocker is a controller-operated DNS filter for PS5 homebrew. Manage rules from the Media dashboard. The paired service keeps filtering when you close the app.

**One file installs the app and runs the service.** Run `make setup` once and then `make release` on macOS. Transfer `release/netBlocker.elf` to `/data/netBlocker/netBlocker.elf` and start it with your existing background loader. It contains the paired Media title and CA bundle. The first launch works offline. See [Setup and installation](docs/INSTALL.md) for console checks, the optional one-file FTP transfer and troubleshooting.

**Overview → Options** opens [netBlocker updates](docs/UPDATES.md). App updates are optional. To configure signed GitHub releases, set `NB_REPOSITORY=owner/repo` when building. An ordinary build keeps release checks disabled.

This is pre-release software. Linux tests cover the paired app and service. Native linking, registration, DualSense input and console DNS routing still need testing on PS5 firmware 13.40 with Kstuff-ng and drakmor ShadowMountPlus.

![Controller overview with illustrative data](docs/overview.png)

The Overview shows the default settings. Its example lookups use the real policy engine and illustrative hostnames. The lists and profiles in the screenshots are examples.

## Games

Games replaces the Profiles tab. Existing profiles carry over. Highlight a saved title to see its DNS policy, time in focus, lookups, blocks and redirects. The header shows the detected title when available. Opening the dashboard may itself change focus.

- **Cross** edits the selected profile. **Options** opens the tile library.
- **D-pad right** opens diagnostics for a saved title ID. Press **Triangle** to arm it. Switch to the game within five minutes. The first DNS request while that title is in focus starts a fresh five-minute capture. The timer continues if you leave the game, but only matching requests count. A pending capture expires after five minutes without a match.
- One capture can exist at a time. If you already have a report, stop it if necessary and clear it before choosing another title. To restore the saved title selection, return to Games and press right again.
- **Triangle** on a profile starts or stops a manual session. A manual session alone does not count as game focus.

Totals measure console DNS during detected focus and include background activity. A request counts when answered and stays associated with the title observed when it began. Redirect counts include suppressed answers from routing rules. Time in focus is approximate. Statistics stay in memory across dashboard reconnects and reset when the service restarts or the title is removed. Reordering profiles keeps each title's counters. The dashboard does not store a permanent domain history.

## Pick an app or game

New installations enable **Block PlayStation Network**, **Block system updates** and **Block telemetry**. Upgrading preserves the saved switches. On an existing console, check **Overview → Block PlayStation Network** and turn it on if needed. This can prevent PSN sign-in and break games that require online services.

![App picker with illustrative tiles](docs/apps.png)

1. In **Games**, press **Options** or select **Browse apps and games**. Use the D-pad and L1 / R1 to move through pages. Triangle refreshes the list. A green check marks a saved profile.
2. Select a tile with Cross. netBlocker fills in the profile name and title ID or opens the existing profile. No policy changes until you save.
3. Choose a DNS policy with Left / Right. Choose **Block all DNS** to deny supported DNS during the session, or attach lists for more selective filtering. Press **Options** to save. Keep **Filter** selected on Overview for automatic profiles.
4. The built-in detector activates a profile when it recognizes the game in front. The rule affects all console DNS reaching netBlocker while that title is active. It cannot stop an application from launching or isolate traffic from a single process. If detection is unavailable, Triangle on a saved profile starts a 30-minute console-wide session.

The picker also opens from a profile's **Automatic title ID** field and the redirect editor's **While game is active** field. In **Activity → Options**, press Square before starting a capture to choose a game. Selecting a title for a capture or redirect does not create a profile.

**Coverage and permissions.** The ELF requests the [ShadowMountPlus 1.7 library and PNG thumbnails](https://github.com/drakmor/ShadowMountPlus/blob/1.7/docs/api.md) on the console at `127.0.0.1:10101`. It also reads accessible metadata in `/user/appmeta/<title ID>/` and `/data/homebrew/<title ID>/sce_sys/`. It does not modify those files, change permissions, mount games or edit the console database. Leave file permissions as installed. The library may include discovered titles that are not installed, and may omit installed apps. If the API is off or unavailable, the picker can still show readable local entries.

The picker keeps up to 2,048 unique IDs in memory, excludes netBlocker itself and loads ten tiles per page. It accepts a 4 MiB library response and individual PNGs up to 4 MiB, 1024 × 1024, 8-bit non-interlaced. Missing or unsupported artwork falls back to initials. Non-ASCII names may show question marks or the title ID. The preview uses fictional titles. If a title is missing, use Square for manual entry in the profile or redirect picker. In the diagnostic picker, Square resets the scope to all console DNS.

## Network routing

**Rules → Redirects** opens [Network routing](docs/ROUTING.md). Use a trusted IPv4 or IPv6 address for an exact hostname, optionally limited to a foreground title. Press Triangle to try the rule for five minutes or Options to review a save. Use Options on the routing list to pause all redirects. The same list supports custom upstream DNS and disabled imports.

![Example network routing rules](docs/routing.png)

## Game Network Diagnostics

Open **Activity → Options** to check whether a game error coincides with DNS filtering. Recording is passive. Cross on a result opens [lookup actions](docs/ROUTING.md#start-from-a-game-diagnostic). An upstream comparison sends a separate DNS query only when selected. Rule changes require review.

1. For a first test, keep **All console DNS**. Press **Triangle** to record. The service must be running and the console must already send DNS to it.
2. Switch to the game and reproduce the error once. For a Jackbox Party Pack, note whether the prompt appears before you see a room code. Keep the ELF running. Media can disconnect or close.
3. Reopen **Activity → Options**. Press **Triangle** to stop early or let the capture stop at five minutes. **Circle** goes back without stopping.
4. Use **Up / Down** to inspect results. **Left / Right** toggles between everything and results without a complete positive answer. **Square**, then **Cross**, clears a stopped report. **Circle** cancels the confirmation.

![Example DNS report using simulated data](docs/diagnostics.png)

The screenshot uses illustrative hostnames and counts. It contains no observations from a game or console.

**Optional title scope.** Before recording, Left and Right cycle through saved profile title IDs. A scoped capture accepts a lookup only when the built-in detector reports that ID in the foreground. An unavailable detector or a late focus change can leave gaps. No game-specific ID is built in. Even a scoped report can contain background lookups from other apps. Selecting a scope never activates a profile or changes its restrictions.

**Reading the report**

| Finding | What it means |
| --- | --- |
| Blocked | netBlocker denied a lookup. Inspect the selected row to see which personal suffix, global list, preset, profile or mode was responsible. A list number refers to its position during capture. |
| PSN preset blocks | A subset of Blocked. Only the PlayStation Network preset increments this count. A personal rule or a list can also block PlayStation domains. Keep system update protection in place while investigating. |
| Other DNS results | Includes negative upstream replies, timeouts, truncated responses, local failures and suppressed address families or hints. An empty answer can be normal for a record type. NXDOMAIN here came from the resolver. A local block has its own label. |
| Answered | The upstream response contained an answer. Sign-in, TLS, connections and game server health remain untested. |
| No lookups | Check the scope, detector and local DNS routing. Cached results, direct IP connections and alternate resolvers can be invisible. |

For **NP-102937-2**, [PlayStation Support](https://www.playstation.com/en-us/support/error-codes/ps5/np-102937-2/) identifies a signed-out account. Check **Settings → Users and Accounts → Sign In**. A DNS report cannot establish PSN authentication or remove a game's online requirements. Avoid broad exceptions based on a single lookup.

The separate report lives in service memory until cleared or the ELF stops. Clearing it preserves the normal 12-entry Activity history. No diagnostic file is written. The report counts requests started and completed within the capture window. It groups repeated results by domain, record type, decision, source, reply and reported title. **First** shows the first completion time in each group relative to capture start. Up to 128 groups are retained, with preference for blocks and other unusual results. Omitted lookups still contribute to totals. Long names may be shortened on screen.

## Closing the PS5 dashboard

In 0.9.0, Circle on the waiting screen, during an import or on a dashboard tab opens a local guide. Cross or Circle dismisses it. To close the app, hold PS to go home, highlight netBlocker under Media, press Options and choose Close App. The background ELF stays independent. Inside dialogs, Circle still goes back.

## Connection checks in 0.9.0

The waiting screen distinguishes a rejected build from a local permission error. Compare the ten-character build ID on screen with the one in `/data/netBlocker/service.log`. The ID is a public label generated independently of the private pairing token. See the [connection checklist](docs/INSTALL.md#dashboard-connection-checks).

## Dashboard quality

The Media app draws text and graphics locally at the resolution reported by SDL. Open **Overview → Options** to see the actual UI pixel dimensions. A 4K TV can receive a lower-resolution surface from the console. The app cannot guarantee a 4K surface. It uses the same rendering path for the waiting screen and dashboard.

Use a fresh source directory. Build the ELF and title together. Version 0.4.0 introduced the state protocol that replaces the old frame transport, so the 0.3.3 dashboard cannot communicate with the new service. The [upgrade checklist](docs/INSTALL.md#upgrading-netblocker) covers the transition.

## Automatic recovery

Version 0.9.0 keeps the 256 MiB Media reservation introduced in 0.3.3. The installer verifies file contents and permissions, repairs the managed title, and records the embedded version and size in `/data/netBlocker/install.log`. See [launch troubleshooting](docs/INSTALL.md#media-launch-error-0x80a40087) for the upgrade and registration checks.

The ELF installs the Media files before network initialization. It retries failed listeners every three seconds, including while the dashboard is closed. It leaves other DNS services and loader settings alone.

**Retry now** requests an immediate DNS retry. **Continue to dashboard** allows you to manage settings while waiting. Press Triangle on Overview to return to the recovery panel. The header reports limited service when only one address is listening. If only IPv6 is available, a console configured to use 127.0.0.1 will not send requests to this service.

![Automatic recovery rendered with the console layout and simulated listeners.](docs/recovery.png)

## Start with the controls

The dashboard draws controller symbols at the current display resolution. The three horizontal bars represent Options. Prompts follow the focused row, so a title field offers app selection while a switch offers a toggle. A check on the right means on. A dash on the left means off. The switches in an editor change a draft until you save. The Overview presets and individual blocklist switches apply immediately.

![Controller prompts while entering a URL](docs/keyboard.png)

| Input | Effect |
| --- | --- |
| L1 / R1 | Switch among Overview, Rules, Blocklists, Activity and Games |
| D-pad | Move focus, select a mode or move around the on-screen keyboard |
| Cross | Activate the selection, confirm a change or enter a character |
| Circle | Cancel a dialog or show the PS5 closing guide |
| Square | Remove a selected rule or list with confirmation, or backspace while typing |
| Triangle | Open recovery details on Overview when DNS is limited, refresh a source or toggle keyboard case |
| Options | Open updates from Overview, routing from Rules, the picker from Games or diagnostics from Activity, submit text or save a profile |

The desktop app maps Page Up and Page Down to the shoulder buttons, arrows to the D-pad, Enter or Space to Cross, Escape to Circle (desktop uses its own exit flow), Delete or Backspace to Square, F5 to Triangle and F10 to Options. Use the on-screen keyboard to enter text.

**Overview** has three modes. Filter applies personal rules, domain presets and imported lists. Block all returns NXDOMAIN for every supported DNS lookup, including exceptions. Allow all bypasses filtering. Switching modes requires confirmation. Select a preset to toggle it or select Upstream DNS to cycle through 1.1.1.1, 9.9.9.9 and 8.8.8.8. Forwarded lookups use plain UDP DNS.

![Example Block and Allow controls](docs/rules.png)

**Rules** lets you add an allow or block rule. Selecting an existing rule changes its action. A rule for `example.org` applies to the domain and its subdomains. A more specific personal rule takes priority. Personal rules outrank presets and global lists. Session restrictions are applied afterwards. To bypass only the block on `safe.example.org`, add a personal Allow rule for that name.

**Activity** retains 12 recent requests in memory, with result, time, record type and reason. Select a row to add an Allow or Block rule. Saved changes take effect after the service accepts the new revision. DNS online means both local DNS sockets are listening. Check Activity to verify your console actually sends DNS to it.

## App and game sessions

**Profiles control the whole console's DNS during a session.** A title ID can trigger a session, but cannot prove which app initiated an individual lookup. The service never grants an exception based on the focused title. It cannot grant an unmodified YouTube app exclusive permission for incoming or outgoing connections. Every background app using this DNS server sees the same additional restrictions. No app modifications are required.

![Saved title with illustrative DNS statistics](docs/profiles.png)

### Try a YouTube session

1. On Overview select **Filter**. In Blocklists, move to **Global import** and press Cross to turn it off. This only changes the scope for new imports in the current UI session. Import a local file or direct HTTPS list. The switch on the imported row should be **off**. A switch that is on blocks the list globally, even when the profile is inactive.
2. Select **Games** with L1 from Overview. Choose **Browse apps and games**, press Square for manual entry, enter YouTube and continue. Names are labels only. Choose **Block selected** and check the intended list. Press Options to save. Leave the automatic title ID empty for manual use.
3. Select the profile and press Triangle, then Cross to confirm. Check the Overview session name. Open the unmodified app. After 30 minutes the extra restrictions expire. To stop early, return to that profile and press Triangle again. A new timer replaces the previous timer. Timer expiry uses the console clock and survives restarting the service.
4. To test with harmless names, import the supplied sample list. During the session a fresh lookup for `tracker.example.org` should have the reason **Profile**. After expiry or cancellation it should go upstream if no global rule matches. Look at the reason in Activity because an upstream resolver can also return NXDOMAIN for a test domain.

![Changing session settings](docs/editor.png)

| DNS policy | Additional effect during the session |
| --- | --- |
| Standard | No extra restrictions. Global decisions remain in effect. |
| Block selected | Denies domains in any attached list and their subdomains. |
| Only selected | Denies everything outside the union of attached lists. Global denials still apply inside the lists. |
| Block all DNS | Denies all supported queries for the entire console. |

Use up to 32 unique names with a maximum of 40 ASCII characters each. Select a saved profile to edit it. Use Left and Right on DNS policy. Press Cross to toggle an attachment and Options to save. Square clears the automatic title ID in the editor or removes a profile with confirmation from the Games tab. Detach a list from all profiles before deleting it. Refreshing a list preserves its scope and associations. Attached lists stay stored when you change to Standard or Block all DNS.

**Priority** is determined first by Overview. Global Block all and Allow all disable session processing and cancel an active timer when selected. In Filter, a timed session takes precedence over an automatic session. When the timer ends, automatic selection resumes. The daemon first evaluates normal console rules and then applies any additional session restrictions. A personal allowance cannot override an active session denial. A profile can never reopen a destination denied by the base policy.

### Optional automatic switching

The PS5 release builds [PS Game State Lib](https://github.com/StonedModder/ps-game-state-lib) directly into the background ELF. Launch netBlocker once. The detector works with the dashboard closed. A second payload and TCP port 9877 are no longer needed. The desktop build supports manual sessions.

Choose a tile or enter a unique title ID of four letters and five digits in the profile editor. Keep Filter mode selected. When a saved profile, enabled redirect or running diagnostic needs a title, a worker calls the C library about every 800 ms. Only a valid active title with medium or high confidence can match. A failed query clears the match. A sample expires 1.6 seconds after the query was requested. The detector reads local process and system log information. netBlocker keeps the title ID for matching and scoped diagnostics. It does not publish raw system logs.

Games shows **Detection idle** when no title needs watching and **Waiting for detector** when a fresh reading is unavailable. Home, suspension or uncertain focus can show **No title in focus**. With the dashboard open the game may already have lost focus. Check Activity after returning from the game. A blocked request showing **Profile** confirms a session restriction. Detection depends on firmware and title behavior. Media apps remain unverified. Use a manual timer if needed.

Automatic activation follows a polling cycle, so an early lookup can precede detection. A switch to Home, suspension, unknown or unmatched title, expired sample, low confidence, or detector outage removes the automatic session and restores normal filtering. It never removes the underlying rules. A manual timer remains active independently. Inspect Activity for the reason **Profile**. The foreground signal does not identify a socket owner and is never used for a per-process allow decision. Cached lookups and established connections can remain effective across switches.

## Import a list

1. Place an ASCII-named .txt file in `/data/netBlocker/import/` on the console. For a desktop test use `./netBlocker-data/import/`. An example is included in `examples/sample.txt`.
2. Open Blocklists and select Import .txt, then choose a file. Alternatively, select HTTPS URL and enter a trusted direct link to a text list. You can also save a direct HTTPS address as the first line of a .txt file and import it to review the address before connecting.
3. Press Cross on a list to enable or disable global blocking. Profile assignments are independent of this switch. Press Triangle to fetch it again. Refresh is manual and replaces its cached contents only after a successful import. Removing a list deletes its cache and retains your original input file.

![Lists screen](docs/lists.png)

Supported lines include plain domains, `*.example.org`, hosts entries with a loopback or null address, and simple Adblock domain anchors such as `||ads.example.org^`. All supported forms cover both the base domain and its subdomains. Comments, unsupported syntax and empty lines are skipped. Cosmetic filters, regular expressions, path filters, exceptions such as `@@` and script rules are unsupported. Imported lists can only block. Use personal rules to allow a domain. A mixed file imports supported entries, so review the reported count. A file with no usable domains is rejected.

Limits are 12 MiB per download, 24 lists, 300,000 total entries across globally enabled and profile-attached lists including duplicates, 256 personal rules, 128 visible import files and 511 bytes per URL. Use ASCII or Punycode domains. The downloader requires HTTPS with a DNS hostname, a valid certificate and a direct HTTP 200 response. Redirects and credentials in the authority are rejected. URLs are stored locally in plain text. Avoid tokens and private links. HTTPS refresh needs working DNS and uses the embedded trust store on PS5. An active block can prevent refreshing the source itself.

## Filtering scope

New installations start in Filter mode. **Block system updates**, **Block telemetry** and **Block PlayStation Network** are all on by default. An explicit saved choice takes priority. Omitting the preset setting uses the defaults.

These switches affect DNS lookups only. They do not change PS5 system settings. Personal allow rules and global Allow all can bypass the presets. App and game sessions cannot loosen them.

| Preset | Domains including subdomains |
| --- | --- |
| Block system updates | `update.playstation.net` |
| Block telemetry | `telemetry-console.api.playstation.com`, `smetrics.aem.playstation.com` |
| Block PlayStation Network | `playstation.net`, `playstation.com`, `psndl.net` |

This version filters single-question IN-class UDP DNS on loopback. It does not configure console DNS, intercept traffic, filter existing connections, prevent direct IP use, handle TCP DNS or block alternate resolvers, encrypted DNS, cached answers or every possible system update. It has no inbound connection controls. A DNS failure may cause a client to try another resolver. Do not rely on this as an internet kill switch. Network-wide disconnection requires separate network controls.

## How the app and service work

The service verifies a compressed copy of the title against a SHA-256 file table before installing it under `/data/homebrew/PPSA48753`. A dashboard worker owns the policy editor, imports and local socket. The DNS thread publishes status in memory and keeps answering lookups while Media is closed.

The foreground title connects to `127.0.0.1:19780`. A build-specific token pairs the two components over loopback. Treat the console as a trusted environment. The protocol is local and unencrypted. NBIP version 1 carries button commands and bounded snapshots. Version 0.9.0 requires snapshot schema 5 in both components. A diagnostic page travels only during diagnostics and lookup actions. An unchanged state needs only a 16-byte reply. The title validates the state before publishing it to the SDL thread. A broken connection triggers automatic retries and discards queued input.

The renderer rasterizes bundled Inter outlines and geometric controls on the CPU, caching glyphs and the background at the current output size. SDL presents the result via an accelerated streaming texture when available, with a window surface fallback. The layout fits a centered 16:9 area. On shutdown the foreground app joins the socket worker before releasing the controller, graphics, SDL and network resources.

The daemon stores `policy.txt`, `cache/` and `import/` in `/data/netBlocker` on PS5 or `./netBlocker-data` on Linux. Only the daemon writes policy and cache files. The policy header is `netBlocker/2` followed by a revision number. The DNS thread checks the file every 500 ms. It keeps the last working policy on a failed reload and returns SERVFAIL if the initial policy cannot be loaded. Back up the entire directory to keep the policy and its cache consistent.

The service accepts up to 48 pending upstream queries with a two-second timeout. Compiling large lists during a reload can temporarily delay lookups. The 300,000-entry test ran on Linux. Measure memory and latency on the console before relying on that limit.

## Develop on Linux

Install a C11 compiler, Git, Make, pkg-config, libcurl, OpenSSL and zlib development files, Python 3 with Pillow, fontTools and cryptography, and the OpenSSL CLI. The interactive dashboard also needs SDL2 development headers. Debian and Ubuntu package names are `build-essential git pkg-config libcurl4-openssl-dev python3-pil python3-fonttools python3-cryptography libssl-dev zlib1g-dev openssl libsdl2-dev`.

| Command | Purpose |
| --- | --- |
| `make test` | Run the DNS, policy, protocol, import, rendering and packaging tests without SDL2 headers |
| `make test-sdl` | Test paired startup, offline Circle, stalled pairing, termination and reconnection with SDL’s dummy video driver |
| `make all` | Build the desktop pair from the same source as the console pair |
| `make screens` | Render sample dashboard views under `build/` |
| `make clean` | Clear generated build files |

Stop the desktop pair before running tests. Tests use UDP 1053 and 19779 and TCP 19776 and 19780 on loopback. For interactive use, run `./build/netblockerd` and `./build/netBlocker` in separate terminals. With the default settings, `dig @127.0.0.1 -p 1053 fuk01.ps5.update.playstation.net A` should return NXDOMAIN. Check Activity for the reason **Updates**.

See [verification notes](docs/verification.md) for test coverage.

## Build dependencies

The macOS script downloads [PacBrew](https://github.com/ps5-payload-dev/pacbrew-repo) 0.41.1 and checks its SHA-256 digest. The title uses [native app tooling](https://github.com/drakmor/ps5-native-app-boilerplate) with [macOS build support](https://github.com/kvaps/syobon-action-ps5/tree/9469362). The build extracts toolchain files, an SDL portability shim and notices at revision `9469362`. It records the resolved commit in `assets/BUILD.txt` inside the installed title. Review the external build scripts and licensing terms before running or redistributing the output.

The included Inter fonts are under the [SIL Open Font License](fonts/OFL.txt). The tile and launch background are supplied ready to use. To regenerate them, install Inter, Inkscape and ImageMagick, then run `python3 tools/title/art.py` from the project root.
