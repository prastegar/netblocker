# Install netBlocker on PS5

**For the standard installation, transfer only `netBlocker.elf`.** It includes the DNS service, paired Media title and HTTPS trust store. The first launch installs the title offline. The service must stay running while you use the dashboard or filter DNS. This build still needs console verification on firmware 13.40 with Kstuff-ng and ShadowMountPlus.

## Store dashboard

Use this route only if you want the store to manage the Media title. A standard ELF installation already includes the tile. The same title ID serves both installation methods.

1. Save your existing DNS configuration. Restore working DNS before stopping a local resolver. Close Media, disable automatic launch temporarily, stop the old service and back up `/data/netBlocker` and your previous release files.
2. **If switching from an ELF installation**, confirm the existing title is netBlocker. Move its entire `/data/homebrew/PPSA48753` folder to a backup outside all scan roots. Leave the settings directory in place. Never merge the two title folders or change ownership markers. Check other drives for duplicates.
3. Install the store dashboard on internal storage. To test the release ZIP manually, extract `PPSA48753.zip` and copy the contained folder into `/data/homebrew/` with permissions preserved. Check that `/data/homebrew/PPSA48753/eboot.bin` exists with no extra nesting. Use 0755 for directories, the executable and loadable modules, and 0644 for ordinary files.
4. Start the matching `netBlocker.elf` from the exact same build once in your loader. Check `/data/netBlocker/install.log` for **Store dashboard verified**. A mismatch leaves the title untouched. Verify the release checksums and reinstall the correct pair if needed.
5. Rescan ShadowMountPlus. Confirm Media version `01.010.002`, open the tile, verify your policy and wait for **Listeners ready** before pointing the PS5 at the local resolver. Restore your preferred loader startup behavior.
6. For an update or rollback, repeat the process with both files from one release. Keep automatic replacement in other loaders disabled if it can change just the ELF. In-app installation and rollback are disabled in store mode. The service preserves any saved preference for the standard installation.

**Removal or switching back** — Restore DNS, close Media, disable autostart and stop the ELF before removing the store title. Leaving the ELF set to launch can recreate a managed dashboard on the next boot. To switch back, start the chosen ELF after removal and rescan. Check the automatic update setting again.

## Build on macOS

Skip this section if you have the release ELF. Extract the source into a fresh folder and open a terminal in the folder containing the Makefile. Run setup again if you used an earlier development build. It installs fontTools and the Python packaging dependencies.

```sh
make setup
make release
(cd release && shasum -a 256 -c netBlocker.elf.sha256)
```

The macOS build fetches [PS Game State Lib](https://github.com/StonedModder/ps-game-state-lib) at revision `963a0e256ab32090143d44dc7964551aca70ed77`. It compiles the detector into the service and includes the upstream MIT license in the installed Media assets. An existing Git checkout containing that commit can be supplied with `make release NB_GAME_STATE_SOURCE=/absolute/path/to/ps-game-state-lib`. The build reads the pinned Git object and ignores uncommitted changes. A missing revision or incompatible API stops the build.

The build downloads the pinned SDK into a local cache and uses temporary build directories. It leaves the SDK in /opt alone. The output includes `release/netBlocker.elf` and its matching `release/PPSA48753.zip`. The checksum is for verification on your computer. The default build makes no requests for app updates. HTTPS blocklist imports still work.

To build for a public update channel, see [Publishing signed releases](UPDATES.md). Choose this before distributing the first version if you want in-app upgrades.

## Upgrading netBlocker

These steps apply to ELF-only installs. For a store installation use [Store dashboard](#store-dashboard).

1. Download the v0.10.2 release ELF or build from source as above. Keep your previous ELF as a backup. Each new release build creates a new pairing token.
2. Save your previous DNS settings. If using the local resolver, restore working DNS before stopping it. Back up `/data/netBlocker`. Close Media and stop the old service. If PLDMGR cannot show the old process, check for automatic startup before using a restart to clear it.
3. Replace only `/data/netBlocker/netBlocker.elf`. Keep the managed Media directory, policy, imports and cache in place. Start the new ELF once in PLDMGR. Avoid starting it manually if it already ran automatically.
4. Check `/data/netBlocker/install.log` for `0.10.2`, `01.010.002`, and `256 MiB`. After a ShadowMountPlus rescan, confirm `PPSA48753` points to `/data/homebrew/PPSA48753` with that version. Each release build pairs its own Media title and service. Use the title installed by this exact ELF.
5. Check `/data/netBlocker/service.log`. Look for TCP 19780 on loopback and UDP 53 on both `127.0.0.1` and `::1`. The process ID and heartbeat help distinguish a running service from an old log. During normal operation the heartbeat refreshes about every 30 seconds. A loader checkmark alone cannot establish listener health. An address-in-use error identifies a port conflict and leaves the owner unknown.
6. Open Media, then **Overview → Options**. Check the version and UI resolution. Return to Overview and press Circle to see the closing guide. Close netBlocker through the system menu. Reopen Media and verify the service stayed up and the saved policy still works before restoring any local DNS selection.

### Verify automatic game detection

Start only netBlocker for this check. Remove any autoload entry for the standalone detector if you used it solely for netBlocker. Choose Filter and save a profile for an installed game. With no manual session running, attach a test blocklist for a known game domain and use Block selected. Keep that list disabled globally. Open the game and trigger a fresh lookup. On return, check Activity for a Profile block. Check that the added restriction stops on Home and resumes when the game returns to the foreground. Test a title-specific redirect and capture separately. The service log records a generic detection state on heartbeat. If detection remains unavailable, use a timed profile. Ordinary DNS filtering works independently.

### Verify presets and the app picker

Fresh policies start with all three switches enabled. An upgrade keeps explicit settings, including a previous PSN opt-out. Check Overview before testing online features. PSN blocking can prevent sign-in.

Open **Games → Browse apps and games**. If only local metadata is shown, check whether ShadowMountPlus serves its API on the console's loopback address and port 10101. The picker needs no network-facing API. Avoid recursive permission changes. The ZIP archive mode does not grant access to other titles. Select a tile, check its ID and use Circle to discard the draft or Options to save it. For missing titles and automatic activation, see [the picker guide](../README.md#pick-an-app-or-game).

### Verify routing

Back up the entire data directory before changing policy. Existing 0.5.0 and 0.6.0 settings remain readable. Use **Rules → Redirects** to review new settings. Try a five-minute rule for a hostname you control, verify the answer in Activity and stop it. Follow the [routing guide](ROUTING.md) to check title detection, test expiry, import and rollback. Restore your earlier backup before running an older binary that cannot read redirect entries.

### Verify game diagnostics

Open **Activity → Options** and press Triangle. Switch to the game, reproduce the problem and reopen this screen. The timer or completed report should survive a Media restart while the ELF stays running. Stop with Triangle, inspect the results and clear with Square then Cross. See [Game Network Diagnostics](../README.md#game-network-diagnostics) for scope, privacy and limitations. No report is added to the service log.

### Dashboard connection checks

The dashboard distinguishes pairing rejection, a denied connection, timeout, incompatible data and a missing response. Close Media completely, rescan the title and reopen it once before replacing any files. Keep only one running service. There is no separate token file to delete or copy.

![Example connection screen with a release QR and illustrative build ID](waiting.png)

The QR in an official build opens the project release page for the local dashboard version. It contains only the public URL. The link becomes available when the release is public. A rejected handshake does not report the running ELF version. Check the log on the console. For custom builds, keep the exact two files you built together.

Compare the public build ID on the waiting screen with the IDs in `install.log` and `service.log`. Every fresh release generates a new pair, even when the version number stays the same. Check the heartbeat again 45 seconds later. The log describes the last completed handshake since listener startup, so compare it with the current screen.

| Evidence | What to check |
| --- | --- |
| Different build IDs | Close Media. Confirm the loader ran the same ELF that installed the title. Check for duplicate scan paths and rescan PPSA48753 at `/data/homebrew/PPSA48753`. |
| Pairing rejected | Look for `Last dashboard handshake: build token rejected`. Compare the IDs. If they match, keep both logs and the release checksum for investigation. |
| Connection denied | Record the exact operation and error number. If the operation is Connect and the service shows no handshake, the client could not complete its TCP connection. Replacing the token cannot correct a socket denial. |
| No service answered | Check that the heartbeat advances and TCP 19780 is listening. Avoid launching a second instance. |
| Incompatible response | Confirm the owner of TCP 19780 and use the exact pair. |
| Service timed out | Check the heartbeat before restarting the ELF. |
| Accepted followed by an error | The previous handshake succeeded. Record the subsequent on-screen error, especially State exchange or Decode state. |

Keep `build/pairing.h` private. Only the public build ID is needed for comparison.

### Closing the dashboard and CE-108255-1

On older builds, avoid the Circle shortcut on the waiting screen. Hold the PS button to go home, highlight netBlocker in Media, press Options and select Close App.

On 0.10.2 the waiting screen shows a Circle icon next to **How to close**. Circle opens the guide locally, without waiting for the ELF or closing the process. Cross or Circle returns to the previous screen. The same guide is available during imports and from dashboard tabs. Inside dialogs, Circle retains the existing back action. Continue using the PS5 system menu for actual closure.

![PS5 closing guide](close.png)

If the old close prompt appears, verify the registered version is 01.010.002 and rescan the title. If a crash recurs, record whether it happened on opening the guide, dismissing it, or choosing Close App in the system menu. If available, retain the final dashboard lines from the launch diagnostic below. The service log belongs to the separate ELF. The error code alone does not establish a cause.

## Media launch error 0x80A40087

If the PS5 shows CE-107694-7 and the kernel log reports `mountApp0Dir` with `0x80A40087`, the system rejected the download data size before starting the dashboard. The [PS5 error table](https://www.psdevwiki.com/ps5/Talk:Error_Codes) identifies this as `SCE_PROCESS_STARTER_ERROR_INVALID_DOWNLOAD_DATA_SIZE`. A [hardware report on firmware 13.00](https://github.com/cobanov/PS5LM/issues/164) documents the same rejection for an undersized reservation. The earlier netBlocker title requested 64 MiB on firmware 13.40. Version 0.10.2 retains the 256 MiB reservation from 0.3.3 in `sce_sys/param.json`. This is a local storage reservation for the title.

1. Build the new source as above. The release output should show `contentVersion 01.010.002` and `downloadDataSize 256 MiB`. You can upgrade directly from 0.3.1.
2. Restore working DNS, close Media and stop the earlier netBlocker service. Replace only `/data/netBlocker/netBlocker.elf` and run the new ELF once. A duplicate instance exits while the previous service is running. Leave the existing policy, imports, cache and managed title in place.
3. Check `/data/netBlocker/install.log` for the verified Media files, version and size. The installer restores the expected permissions, including 0755 for the executable and loadable modules and 0644 for ordinary data files. Do not assign 0777 recursively.
4. Allow ShadowMountPlus to rescan. If the registration still shows an older version, run a rescan from its Library after the files have settled. Check with `python3 tools/check_launch.py 192.168.1.50 --registration` using your console's address. The command queries the registered source and version without reading logs. The folder should be `/data/homebrew/PPSA48753`. Open **Media → netBlocker** once the new version is registered.
5. For a persistent failure, compare the registered version with the one in `install.log`, then capture one fresh attempt below. If needed, temporarily set `debug = on` under the existing `[general]` section of `/data/shadowmount/config.ini`. Restore the previous debug setting after capturing. A different kernel error needs its own diagnosis.

The [ShadowMountPlus configuration example](https://github.com/drakmor/ShadowMountPlus/blob/1.7/config.ini.example) uses `depth` in the `[scan]` section. A warning about an unknown `scan_depth` entry concerns discovery. It does not tell you why a visible app failed to launch.

### Capture one failed launch from your Mac

On the same trusted LAN, run `python3 tools/check_launch.py 192.168.1.50` with your console's address. Launch the tile once when prompted and press Return on the Mac after the failure. Use `--port` if ShadowMountPlus uses a different port from 10101. Add `--recent` to inspect existing entries without a new launch.

The script uses the read operations in the [ShadowMountPlus API](https://github.com/drakmor/ShadowMountPlus/blob/1.7/docs/api.md) to check the source path and collect bounded log snapshots. It does not enable logging. Context lines can refer to other apps. Review the filtered output before sharing. If a log rotated or was unavailable, check the snapshot label before attributing an older entry to the latest attempt.

## Upgrading after a 0.3.0 startup failure

If 0.3.0 wrote “Cannot bind DNS” in `install.log`, it exited before installing the Media files. The message covered both IPv4 socket creation and binding errors. It could not identify the cause. Close older running builds, copy the new ELF over the previous one and start it. Leave your saved DNS settings unchanged until the intended listener is ready. Keep the existing policy, cache and imports.

## First launch

For the store version, follow [Store dashboard](#store-dashboard) instead.

1. Save your existing DNS settings. Back up any existing `/data/netBlocker` data. Close Media and stop older copies of netBlocker. If another resolver is using the same address, keep a working DNS configuration while you decide which resolver to run.
2. Check for title ID `PPSA48753` across scanned drives. A different app using that ID is a conflict. If you manually installed a prior netBlocker development title, verify its identity and move that title folder outside all scan roots once. The installer refuses an unmarked folder. Keep your rules, cache and imports in place.
3. Copy **only** `release/netBlocker.elf` to `/data/netBlocker/netBlocker.elf`. Create that folder if needed. You can also send the ELF directly from a computer for an offline trial. In-app replacement needs the matching file on the console at the location above.
4. Launch that ELF using your existing background loader. If you use an autoloader, point it at that same file. netBlocker leaves loader configuration and console network settings alone.
5. Wait for [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus) to rescan. Open **Media → netBlocker**. With both DNS listeners ready the app shows **Listeners ready**. Otherwise it opens the recovery panel. Verify that **Block system updates**, **Block telemetry** and **Block PlayStation Network** are enabled for a fresh install.
6. If your console supports a local DNS resolver, select `127.0.0.1` only after the service is running. An alternate resolver can bypass filtering. Check Activity for fresh queries. The readiness indicator confirms both local listeners. It cannot verify system DNS routing. Try adding a personal block rule for a test domain, then make an uncached lookup.
7. Close the dashboard through the PS5 home screen and reopen it. The service should keep filtering while the dashboard is closed.

**Before stopping the service or restarting without it, restore your saved DNS settings.** DNS rules affect lookups. They cannot disable the console updater, prevent every telemetry connection or filter traffic that uses other resolution paths.

## Recovery and status

The installer runs before network initialization and checks the title files independently of DNS. A console notification reports the result when supported. ShadowMountPlus still performs registration. The dashboard needs network initialization and the local TCP listener on 19780. A DNS bind error does not prevent it from opening.

- **DNS offline** means neither DNS address is listening. You can edit rules while the service retries.
- **DNS limited** means only one of IPv4 and IPv6 works. Look for the active address on Overview. A console pointing to 127.0.0.1 requires the IPv4 listener.
- **Port in use** indicates a conflicting address. It does not identify a process. Only stop a service you recognize and intend to replace.
- **Permission denied** indicates a socket or bind permission error. Check `service.log` for the failed operation and error number. Confirm local UDP 53 support with your loader.
- **Retry now** retries missing DNS listeners. **Continue to dashboard** or Circle dismisses the prompt. Triangle on Overview reopens it. The service retries failed listeners every three seconds, even after you close Media.

## Optional transfer from the Mac

On a trusted private network you can use the console's existing FTP server. FTP sends data and credentials in clear text. Review the destination with the first command and substitute your address and port in the second.

```sh
make preview
make deploy PS5=192.168.1.50 FTP_PORT=2121
```

The tool checks the local ELF, uploads a temporary file, compares the returned bytes and renames it into place. It saves any recognized prior ELF under the printed backup name and attempts to restore it if the final rename fails. The server must support directory listings, downloads, uploads and renames. For a login other than anonymous, set FTP_USER and FTP_PASSWORD in the environment. The transfer does not start the service.

## Diagnose a missing tile

No FTP service is required to read the logs. On your trusted LAN, open your console's web file manager and navigate to `/data/netBlocker`. Read `service.log` for the network status and `install.log` for the Media title. Builds before 0.3.1 only have the installation log. If text preview is unavailable, download these small files and open them locally.

For a compatible PS5 Web File Manager, use the HTTP port displayed by your browser. From the extracted source directory run the following command with your actual IP address and port.

```sh
make diagnose PS5=192.168.1.50 WEB_PORT=8888
```

Web mode uses read-only GET requests to `/api/text` and `/api/list`. It checks the logs, Media metadata, required title filenames and the launch permissions on `eboot.bin` and `libc.prx` if the server returns numeric modes. It checks the ownership marker by name only. If the server has different routes, open the logs in your browser. An unavailable file may indicate a permissions error, an unsupported route or a missing file.

For consoles already running FTP, use `make diagnose PS5=192.168.1.50 FTP_PORT=2121` with the actual FTP port instead. Use only one port option. FTP can also verify the marker contents. The diagnosis command does not need a local release build. It never writes to the console or confirms registration. Automated deployment still requires FTP. You can also upload the ELF manually using your web file manager.

If the title files verify but there is no tile, check `/data/shadowmount/debug.log` for `PPSA48753`. Confirm that `/data/homebrew` is included when using custom scan paths. Look for a duplicate ID on other drives and allow the scanner to finish its stability check. See [ShadowMountPlus scanning](https://github.com/drakmor/ShadowMountPlus#game-locations-and-scanning).

## Files created on the console

| Path | Purpose |
| --- | --- |
| `/data/homebrew/PPSA48753/` | Paired Media title. Files are staged and verified before the directory appears here. |
| `/data/netBlocker/install.log` | Latest Media installation stage or verification result. |
| `/data/netBlocker/service.log` | Network initialization or dashboard and DNS listener status. Reports operation and error numbers. |
| `/data/netBlocker/service.lock` | Instance lock. The operating system releases it on exit. The file may remain. |
| `/data/netBlocker/policy.txt` | DNS rules, profile settings and presets. |
| `/data/netBlocker/cache/` and `import/` | Saved lists and optional user-supplied text files. |
| `/data/netBlocker/title.old` | Prior managed title kept outside the scan folder for interrupted swap recovery. |
| `/data/netBlocker/previous.bin` | Verified rollback data after an in-app upgrade. |

For ELF-only installations, the installer checks existing title files on every start. It leaves a matching installation in place and repairs missing or damaged managed files. Keep custom files outside the title folder. A missing ownership marker, extra file or symbolic link can block replacement. When updating manually, close the app first and replace just the ELF. The next launch installs the matching title.

## Troubleshooting

| Symptom | First check |
| --- | --- |
| Build fails | In zsh run `set -o pipefail` then `make release 2>&1 \| tee build.log`. Check the first failure. |
| No tile | Read `/data/netBlocker/install.log`. Check loader size limits if the ELF never starts. Confirm write access to the data and homebrew folders. A DNS conflict no longer prevents title installation. |
| Files verified but no tile | Check ShadowMountPlus registration and scan settings. Custom scan paths replace the defaults. Include `/data/homebrew`, allow time for the stability check and avoid duplicate title IDs. Check both Media and Games for a cached entry. |
| Waiting screen persists | Check network initialization and TCP 19780 in service.log and confirm the title and ELF are from the same build. Keep both ports private. |
| Controller does not respond | Check SDL GameController recognition. If needed, put a matching mapping file at `native/gamecontrollerdb.txt` and rebuild. |
| Updates unavailable | Offline builds have no publisher configured. A signed build needs its matching ELF at the managed path for install and rollback. |
| Activity stays empty | Confirm local DNS routing and try an uncached name. |
| Config error | Back up the data folder. Check the policy and corresponding list cache. Restore a known working set with both processes stopped. |
