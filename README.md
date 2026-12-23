# netBlocker 0.10.0

netBlocker lets you filter DNS requests on a homebrew-enabled PS5. Use your controller to block domains, manage game profiles and see which lookups were blocked. The background service keeps filtering when you close the Media dashboard.

**Before you start** — New installations block PlayStation Network, system update domains and telemetry domains by default. PSN sign-in and games that require it may stop working. Upgrades keep your saved choices.

[Install](#install-on-ps5) · [Set up DNS](#set-up-dns) · [Configure filtering](#configure-filtering) · [Games](#pick-an-app-or-game) · [Troubleshooting](#troubleshooting)

![Overview with example DNS activity](docs/overview.png)

## Install on PS5

You need a PS5 that can run homebrew, a background ELF loader such as PLDMGR, ShadowMountPlus and the **netBlocker.elf** release file. The ELF includes the dashboard and game detector. This pre-release still needs confirmation on firmware 13.40 with Kstuff-ng and ShadowMountPlus.

1. **Save your current DNS settings** so you can restore them later. If netBlocker is already installed, follow [Update an existing installation](#update-an-existing-installation).
2. Create `/data/netBlocker/` if needed. Copy the ELF to `/data/netBlocker/netBlocker.elf`.
3. Start the ELF **once** in your loader. Skip the manual launch if it already started automatically.
4. Let ShadowMountPlus rescan, then open **Media → netBlocker**. If the tile is missing, check [Troubleshooting](#troubleshooting).
5. Wait for **DNS online** on Overview before changing your console’s DNS.

Keep the service running while filtering. After a restart, start it again unless your loader does that automatically. To close the dashboard, use the PS5 Home screen. Pressing ○ on a main tab opens the closing guide.

## Set up DNS

netBlocker leaves the console’s network settings unchanged. **DNS online** means the service is ready to receive requests. Check Activity to confirm requests are reaching it.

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

Select a saved title to see time in focus, lookups, blocks and redirects. Counts include background activity during detected focus. They reset when the service restarts or you remove the title. Opening the dashboard can change which app is in focus.

## Game Network Diagnostics

Use this when a game fails to connect and you want to check whether a DNS rule was involved.

1. Highlight a saved game in **Games** and press **D-pad right**. To capture all console lookups instead, open **Activity → Options** with no title selected.
2. Press **△**. For a selected game, launch it within five minutes. The first lookup while it is in focus starts a five-minute recording. A console-wide recording starts immediately.
3. Reproduce the problem, then return to **Activity → Options**. Press **△** to stop early. Select a result with **✕** to inspect the domain and available actions.
4. Check the reason for any blocked request. A timeout or an upstream error can also explain a failed lookup. DNS diagnostics cannot verify PSN sign-in or identify which process made a request.
5. To start over, stop the current report, press **□** and confirm with **✕**. Only one report is kept in memory at a time. Closing the dashboard preserves it. Stopping the service clears it.

## Update an existing installation

Open **Overview → Options → Automatic updates** and press **✕** to change the setting. This controls netBlocker itself. It has no effect on the PS5 system update filter.

- **Off by default** — Signed builds still check for new versions. Choose **Update now** or **Later** when prompted. Press **○** to defer.
- **On** — netBlocker checks immediately and installs the latest signed release in the background. DNS stays active. The new version starts the next time your loader launches the updated ELF.

![Example update prompt with Later selected](docs/offer.png)

In-app installation requires a matching file at `/data/netBlocker/netBlocker.elf`. If PLDMGR maintains a separate copy, update it there. See [update timing, activation and rollback](docs/UPDATES.md#using-the-controller).

### Manual update

1. Restore your previous DNS settings, close the dashboard and stop the old service. Back up `/data/netBlocker/`.
2. Replace only `/data/netBlocker/netBlocker.elf`. Keep your policy, cache, imports and installed Media folder.
3. Start the new ELF once and rescan ShadowMountPlus. For 0.10.0, check that `PPSA48753` shows version `01.010.000`.
4. Reopen the dashboard, confirm **DNS online**, then [reapply local DNS](#set-up-dns) and check Activity.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| No Media tile | Check `/data/netBlocker/install.log` and rescan ShadowMountPlus. |
| Waiting for the service | Check `/data/netBlocker/service.log` for a current heartbeat and dashboard listener. Start the ELF only if it is stopped. |
| Pairing failed | Compare the build IDs on the waiting screen and in the logs. Rescan and use the Media tile installed by the running ELF. |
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
