# Signed app updates

## Store installations

With a [store dashboard](INSTALL.md#store-dashboard), a signed service can still announce stable releases. Replace the store dashboard and loader ELF as a pair, including for a rollback. A missing or unrecognized dashboard ownership marker also prevents in-app replacement. The previous automatic install preference is preserved. Check it when returning to an ELF-only setup.

## Using the controller

For a managed ELF installation, open **Overview → Options** and highlight **Automatic updates**. Press **✕** to turn it on or off. Your choice is saved on the console. This setting only affects netBlocker.

![Automatic updates turned off](updates.png)

| Setting | What happens when a newer signed release is available |
| --- | --- |
| **Off** (default) | You get a console notification. On Overview or in the updates panel, choose **Update now** to download and install, or **Later** to keep using your version. |
| **On** | Turning this on checks immediately. A newer release downloads and installs in the background. A notification tells you when to restart the service. |

![A simulated upgrade from 0.10.0 to 0.10.1](offer.png)

**Later** is selected first. Press **○** or confirm **Later** to dismiss the offer for this dashboard session. Reopen the dashboard or select **Check for updates** to see it again. You can also select **Download and install** after deferring. With automatic updates on, a manual check also installs a newer signed release.

A signed build schedules a check about 30 seconds after the service starts, even if Media is closed. It checks again every 12 hours and retries a failed check or automatic installation after 30 minutes. Checks may wait while a dialog is open. The service announces a particular available version once per run. It reads a small signed record from GitHub even when automatic installation is off. An older preference for automatic checks does not enable automatic installs.

### Which copy gets updated?

The loader should start `/data/netBlocker/netBlocker.elf`. In-app installation requires that file to match the running build. If the file is absent or different, a signed build still announces releases and directs you to your loader. If PLDMGR keeps its own copy, update it in PLDMGR. Avoid maintaining two copies. An offline build has no release channel and makes no update checks.

### Activate or restore a version

1. Wait for **Restart required**. The current service keeps filtering while you play. Your settings and lists stay in place.
2. When ready, restore your previous working DNS settings, close Media and stop the old service. Start the updated ELF once with the same loader. Let ShadowMountPlus refresh the title before reopening it.
3. Check the running version under **Overview → Options**. Once DNS is online, reapply local DNS and confirm lookups in **Activity**.
4. To go back after an upgrade, choose **Restore previous version**, confirm and repeat the restart steps. Restoring turns automatic installation off so the rejected release stays off your console until you choose to install it again.

If the download or verification fails, the current ELF stays in place. Check the status under **Overview → Options**. If an upgrade prevents Media from starting, restore working DNS, stop the service and put a trusted earlier ELF back at the managed path. The file `previous.bin` contains a verification record and cannot be launched directly. Keep a separate backup of your data before upgrades that change the policy format.

## Publishing signed releases

For local use, plain `make release` builds an offline installer. For the public `prastegar/netblocker` channel, use the same signing key on your Mac for every release. The following commands build and verify local files without uploading them.

```sh
make setup
bash tools/release.sh build
bash tools/release.sh check
```

The first channel build creates a private Ed25519 key in `~/Library/Application Support/netBlocker/` with mode 0600. Keep an encrypted backup. Keep this file private and out of the repository and release assets. Losing it requires a manual installation to establish trust in a new key. Check the printed key creation message if you move to another Mac. The public verification key is embedded in the ELF.

Before subsequent releases, increase the three numeric components in `VERSION` as appropriate and match the native content version in `native/sce_sys/param.json`. For example, 0.10.1 maps to 01.010.001. The first field uses the major number plus one. Test the final file on hardware.

Publish these four assets on the same public GitHub release. Mark stable builds Latest. See [the publishing guide](../RELEASING.md) for the draft helper, pre-releases and automatic PLDMGR catalogs on GitHub Pages.

| Release asset | Use |
| --- | --- |
| `netBlocker.elf` | Standalone installer and service for either installation method. |
| `netBlocker.update` | The 128-byte signed record the app reads to check and verify upgrades. |
| `netBlocker.elf.sha256` | Checks manual transfers and lets the catalog workflow verify the published ELF. |
| `PPSA48753.zip` | Store dashboard paired with the ELF. Its SHA-256 is embedded in the signed build. |

Use a trusted source for the initial download. Anyone with the released binaries can recover the local dashboard pairing token. It checks matching builds and does not provide a security boundary against other software on the console.

## Verification and activation

Checks use the [latest-release asset URLs](https://docs.github.com/en/repositories/releasing-projects-on-github/linking-to-releases) for the configured repository. libcurl uses the [embedded CA bundle](https://curl.se/libcurl/c/CURLOPT_CAINFO_BLOB.html) for both downloads and list imports. Release downloads allow at most four HTTPS redirects. Imported lists still require direct links. A blocked GitHub hostname or invalid system clock can prevent a check.

The release record contains a 12-byte product identifier, three 32-bit version numbers, ELF size, receipt offset and a SHA-256 digest. These integers are little-endian. The last 64 bytes are the Ed25519 signature of the first 64 bytes. The digest covers the full ELF with its 128-byte reserved receipt slot zeroed. The embedded record must exactly match the signed release record. Size is limited to 64 MiB. Keep space for a pending ELF, a verified backup and a staged title.

The updater accepts a strictly newer signed version for installation. It verifies the current managed file against the running build, saves a verified backup, then replaces `/data/netBlocker/netBlocker.elf` by rename after a read-back check. Activation happens on the next launch by the user's existing loader. No update changes the loader configuration. A direct PC launch or another storage location can still check for a newer release but requires manual replacement.
