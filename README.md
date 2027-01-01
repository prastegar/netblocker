# netBlocker 0.10.2

netBlocker lets you filter DNS requests on a homebrew-enabled PS5. Use your controller to block domains, manage game profiles and see which lookups were blocked. The background service keeps filtering when you close the Media dashboard.

**Before you start** — New installations block PlayStation Network, system update domains and telemetry domains by default. PSN sign-in and games that require it may stop working. Upgrades keep your saved choices.

[Install](#install-on-ps5) · [Set up DNS](#set-up-dns) · [Configure filtering](#configure-filtering) · [Activity](#search-live-activity) · [Network tools](#network-tools) · [Games](#pick-an-app-or-game) · [Troubleshooting](#troubleshooting) · [Roadmap](ROADMAP.md)

![Overview with example DNS activity](docs/overview.png)

## Install on PS5

You need a PS5 that can run homebrew, a background ELF loader such as PLDMGR, and ShadowMountPlus. **Save your DNS settings first.** If you already use netBlocker, follow [Update an existing installation](#update-an-existing-installation).

Choose one installation method. Download from [GitHub Releases](https://github.com/prastegar/netblocker/releases). If your store has an earlier dashboard, use the ELF from that exact release.

- **ELF only (recommended)** — Copy the ELF to `/data/netBlocker/netBlocker.elf` or use the copy provided by your loader. The first launch installs the Media dashboard and includes game detection.
- **Store dashboard** — If available in your store, install the dashboard on internal storage **before** running the ELF. Use the ELF from the same release. The tile alone cannot start the DNS service. See [store setup and switching methods](docs/INSTALL.md#store-dashboard).

Start the ELF **once** in your loader. Skip this step if autostart already ran it. Let ShadowMountPlus rescan, then open **Media → netBlocker**. Wait for **Listeners ready**. Open **Overview → □ → DNS health check** and press **✕**. If the resolver times out, check your connection and upstream address before changing your console’s DNS.

Keep the service running while filtering. After a restart, start it again unless your loader does that automatically. To close the dashboard, use the PS5 Home screen. Pressing ○ on a main tab opens the closing guide.

## Set up DNS

netBlocker leaves the console’s network settings unchanged. **Listeners ready** means both local DNS sockets are open. The health check tests the resolver and filtering separately. Look for fresh queries in **Activity** to confirm that clients are using netBlocker.

1. On the PS5, go to **Settings → Network → Settings → Set Up Internet Connection**. Highlight your current connection, press **Options** and open **Advanced Settings**.
2. If your setup supports a local resolver, set **DNS Settings** to **Manual** and **Primary DNS** to `127.0.0.1`. A secondary resolver outside netBlocker can bypass your rules. If the console rejects the local address, restore your previous settings.
3. Save the connection. In netBlocker, leave **Overview → Filter** selected. Open an app that makes a fresh network request, then return to **Activity**.
4. Look for a new entry and its result. If the list stays empty, try another app or a domain you haven’t used recently. Cached answers may produce no new lookup.

**Before stopping the service**, restore your previous DNS settings. Leaving the console pointed at a stopped resolver can prevent apps from connecting.

## Configure filtering

Use **L1 / R1** to change tabs, the **D-pad** to move, **✕** to select and **○** to go back. A check mark means a switch is on. Overview switches take effect immediately. In a profile editor, press **Options** to save.

| Overview mode | What happens |
| --- | --- |
| Filter | Applies your rules, presets, lists and active profile. Start here. |
| Block all | Denies every supported DNS lookup, including exceptions. |
| Allow all | Bypasses filtering, including the update and PSN presets. |

To use PSN, turn off **Overview → Block PlayStation Network** and retry sign-in. You can leave **Block system updates** and **Block telemetry** enabled. Other rules or lists may still block a required domain.

**Upstream DNS** chooses where netBlocker sends allowed lookups. The choices include `1.1.1.1`, `9.9.9.9` and `8.8.8.8`. Keep the PS5’s primary DNS pointed at the local service.

<details>
<summary>Domains covered by the three preset switches</summary>

| Preset | Domains including subdomains |
| --- | --- |
| Block system updates | `update.playstation.net` |
| Block telemetry | `telemetry-console.api.playstation.com`, `smetrics.aem.playstation.com` |
| Block PlayStation Network | `playstation.net`, `playstation.com`, `psndl.net` |

</details>

### Block or allow a domain

Open **Rules** and add a domain such as `example.org`. The rule covers its subdomains. To allow one exception, add a more specific Allow rule for `safe.example.org`. You can also select a recent lookup in **Activity** to create a rule without typing.

Personal rules take priority over presets and global lists. An active game profile can still restrict a domain you allowed. Review the reason shown in Activity before changing a rule.

### Import a list

1. Under **Blocklists**, choose **HTTPS URL** for a trusted direct link, or copy a text file to `/data/netBlocker/import/` and choose **Import .txt**. Try the [sample list](examples/sample.txt) first.
2. Check the imported count. Plain domains, common hosts entries and simple domain filters are supported. Browser cosmetic rules and exceptions are skipped.
3. Press **✕** on the list to toggle global blocking. For a game-only list, leave global blocking off and attach it to the game profile. Press **△** to refresh manually.

URLs are stored on the console. Avoid links containing passwords or private tokens.

### Redirect a hostname

Open **Rules → Options → New redirect**. Enter an exact hostname and a destination IP address you trust. Leave **While game is active** empty for console-wide use, or select a game. Try the five-minute test before saving. Redirects change DNS answers only. Ports and certificate checks stay unchanged. See the [routing guide](docs/ROUTING.md).

## Pick an app or game

![Game library with example tiles](docs/apps.png)

1. Open **Games → Browse apps and games**. Use **L1 / R1** to change pages, **△** to refresh and **✕** to choose a tile. The name and title ID fill in automatically.
2. Choose a policy and attach any lists you need. Press **Options** to save.
3. Leave **Filter** selected on Overview and launch the game. When netBlocker detects it in focus, the profile activates. Returning Home or suspending the game ends automatic activation once the focus change is detected.

| Game policy | Effect while active |
| --- | --- |
| Standard | Keeps the usual console rules. |
| Block selected | Blocks domains on attached lists. |
| Only selected | Allows only domains on attached lists that also pass the console rules. |
| Block all DNS | Denies all supported DNS lookups. |

**Profiles affect the whole console while active.** Background apps share the same DNS rules. If detection is unavailable, highlight a saved profile and press **△** to start a 30-minute session. Press **△** again to stop it. A timer takes priority over automatic switching.

![Saved game with example activity totals](docs/profiles.png)

Select a saved title to see time in focus, lookups, blocks and redirects. Counts include background activity during detected focus. Totals are saved by title ID in `/data/netBlocker/games.txt` about every 30 seconds and on a clean shutdown. Removing a title clears its totals. Abrupt shutdowns can lose recent changes. Opening the dashboard can change which app is in focus.

## Search live activity

Open **Activity** to follow the last 96 DNS requests. The newest appears first. Lookups stay in memory until they roll off the list or the service stops.

- Press **□** to search by part of a hostname, game name or saved title ID. Press **Options** to apply the search. Press **D-pad left** to clear it.
- Press **△** for **Suggestions**. Hosts blocked at least three times during detected play with the same saved title are grouped and ranked by count. Press **△** again for live activity.
- Press **✕** on a result to review it. Background apps share this DNS service. A repeated block does not prove that the game needs that host. Suggestions never change your rules automatically.

![Repeated blocks grouped by title and hostname](docs/suggestions.png)

### Try a temporary exception

On the review screen, highlight the timed option. Press **△** to cycle through 5, 15 or 30 minutes and **✕** to apply. An active host also offers **End timer**. Use **Overview → □ → End temporary exceptions** to cancel all timers.

![Reviewing a five-minute exact-host exception](docs/temporary.png)

Only that exact hostname gets a temporary exception, across the whole console. In Filter mode this overrides personal blocks, presets and global lists. **Block all** and game profile restrictions still apply. Use caution with system update domains. Up to 16 timers run at once. They end on expiry, restore or service restart. Cached DNS answers and existing connections can outlast an exception.

## Network tools

Press **□** on **Overview**. **Blocklists → Options** opens the same controls at the refresh schedule.

Health checks leave Activity, game lookup totals and diagnostic captures unchanged. A real request for a test hostname still counts. Results expire after five minutes. Run the check again after a settings change.

![Network tools with illustrative health check results](docs/health.png)

| Control | What it does |
| --- | --- |
| DNS health check | Times an IPv4 address lookup for `example.org` at the configured upstream. Skips that query if blocked. Checks a blocked test name through a local DNS listener when possible. This tests the resolver independently of the PS5 network settings. |
| HTTPS blocklist refresh | Choose Off (default), every 6 hours, daily or weekly. The service refreshes remote lists in the background, including profile-only lists. Local files still use **△** for manual refresh. Failed transfers keep the previous list and retry after 30 minutes. |
| Profile activation alerts | Enabled by default. Shows a notification when a detected title activates a saved profile. Manual sessions stay silent. |

### Back up or restore settings

1. Choose **Back up settings** and confirm. This replaces `/data/netBlocker/settings.nbb`. Copy the file to a private location off the console. It contains readable domains, list URLs and addresses.
2. To restore, place a trusted backup at that same path. Choose **Restore settings** and review the confirmation. The backup replaces the filtering mode, presets, resolver, personal rules, profiles, cached lists, redirects, refresh schedule and alert preference. It can also re-enable automatic app installation on a managed build.
3. Check **Overview → Options** for the automatic update setting. Run **DNS health check** and confirm your game profiles. If you imported local files, keep their original text files for future manual refreshes.

Backups include the cached lists for offline use. They exclude game totals, live lookups, diagnostic captures, active timers, the application and the console's own network settings. The checksum detects damaged files. Only use backups you trust.

## Game Network Diagnostics

Use this when a game fails to connect and you want to check whether a DNS rule was involved.

1. Highlight a saved game in **Games** and press **D-pad right**. To capture all console lookups instead, open **Activity → Options** with no title selected.
2. Press **△**. For a selected game, launch it within five minutes. The first lookup while it is in focus starts a five-minute recording. A console-wide recording starts immediately.
3. Reproduce the problem, then return to **Activity → Options**. Press **△** to stop early. Select a result with **✕** to inspect the domain and available actions.
4. Check the reason for any blocked request. A timeout or an upstream error can also explain a failed lookup. DNS diagnostics cannot verify PSN sign-in or identify which process made a request.
5. To start over, stop the current report, press **□** and confirm with **✕**. Only one report is kept in memory at a time. Closing the dashboard preserves it. Stopping the service clears it.

## Update an existing installation

**Store dashboard** — Update the dashboard and loader ELF together using [the store instructions](docs/INSTALL.md#store-dashboard). Signed builds can notify you of newer stable releases. In-app installation and rollback are disabled for this setup.

**ELF only** — Open **Overview → Options → Automatic updates** and press **✕** to change the setting. This controls netBlocker itself. It has no effect on the PS5 system update filter.

- **Off by default** — Signed builds still check for new versions. Choose **Update now** or **Later** when prompted. Press **○** to defer.
- **On** — netBlocker checks immediately and installs the latest signed release in the background. DNS stays active. The new version starts the next time your loader launches the updated ELF.

![Example update prompt with Later selected](docs/offer.png)

In-app installation requires a matching file at `/data/netBlocker/netBlocker.elf`. If PLDMGR maintains a separate copy, update it there. See [update timing, activation and rollback](docs/UPDATES.md#using-the-controller).

### Manual update with the ELF only

1. Restore your previous DNS settings, close the dashboard and stop the old service. Back up `/data/netBlocker/`.
2. Replace only `/data/netBlocker/netBlocker.elf`. Keep your policy, cache, imports and installed Media folder.
3. Start the new ELF once and rescan ShadowMountPlus. For 0.10.2, check that `PPSA48753` shows version `01.010.002`.
4. Reopen the dashboard, confirm **Listeners ready**, then [reapply local DNS](#set-up-dns) and check Activity.

## Troubleshooting

The connection screen shows the dashboard version and build ID. Official release builds include a QR code for that version on GitHub. Compare the ID with `/data/netBlocker/service.log`. Two builds can have the same version and different IDs. If you compiled the app yourself, use the files from the same build.

| Symptom | What to check |
| --- | --- |
| No Media tile | Check `/data/netBlocker/install.log` and rescan ShadowMountPlus. |
| No service answered or service timed out | Check `/data/netBlocker/service.log` for a current heartbeat and dashboard listener. Start the ELF only if it is stopped. |
| Pairing rejected or incompatible response | Compare the build IDs on the waiting screen and in the logs. Rescan and use the Media tile paired with this exact ELF. For a store install, check both downloads. |
| Connection denied | Check local network permissions and the operation shown on screen. |
| Address in use | Check for a duplicate launch or another DNS service. Avoid starting another copy. |
| DNS limited or offline | Press **△** on Overview to check listeners. The address `127.0.0.1` requires the IPv4 listener. Restore working DNS until it is ready. |
| A game is missing | Refresh the picker and check ShadowMountPlus. Use **□** for manual entry if needed. Leave file permissions unchanged. |
| A game asks you to sign in | Check the PSN preset and your account status. DNS rules cannot bypass sign-in requirements. |

For more help, see [recovery and status](docs/INSTALL.md#recovery-and-status) and [dashboard connection checks](docs/INSTALL.md#dashboard-connection-checks).

**Filtering limits** — netBlocker handles standard UDP DNS requests sent to its local service. Direct IP connections, cached answers, alternate resolvers, encrypted DNS and existing connections can bypass filtering. Blocking update domains cannot guarantee that system updates are prevented.

## License

netBlocker is **source-available for noncommercial use**. You can study, build, modify and share it for free under the [netBlocker Source-Available License](LICENSE). Keep the license and notices with redistributed copies and identify any changes.

**AI use is prohibited**, including training, evaluation and sharing code with AI assistants. **Commercial use requires a separate paid written license.** Contact [@prastegar](https://github.com/prastegar) through the [project repository](https://github.com/prastegar/netblocker) to discuss commercial terms. A commercial license does not grant AI rights.

On PS5, the license is included in `/data/homebrew/PPSA48753/assets/BUILD.txt`. Third-party components retain their own licenses.
