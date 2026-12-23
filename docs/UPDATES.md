# Signed app updates

## Using the controller

Open **Overview → Options** to see the running version, latest checked version and available actions. The system update DNS preset is independent of netBlocker app updates.

![Example of a configured release channel with illustrative versions](updates.png)

1. Select **Check for updates**. A configured build checks a small signed record from its GitHub repository. Automatic checks start disabled. Enabling them requests one check on the first dashboard visit after each service start.
2. Select **Download and install** and confirm with Cross. You can keep using the dashboard during the transfer. No install happens from a check alone.
3. Wait for **Restart required**. Close Media. Restore normal DNS before interrupting the resolver, then restart the service using the same managed file. Let ShadowMountPlus refresh the title before reopening it.
4. To go back after an upgrade, choose **Restore previous version**, confirm and restart the service again. The restore action verifies the saved ELF again and leaves your current rules and list files in place. Keep your own data backup before updates that change the policy format.

When a release cannot be downloaded or verified, the current service continues to run. When the dashboard cannot start after an upgrade, use your computer to put a trusted earlier ELF back at the managed path. The file `previous.bin` includes a verification record and cannot be launched directly.

## Publishing signed releases

For local use, plain `make release` builds an offline installer. To offer upgrades to users, choose a public GitHub repository you control and build with the same repository name and signing key each time. Substitute your actual owner and repository in this example.

```sh
make setup
make release NB_REPOSITORY=your-owner/netBlocker
(cd release && shasum -a 256 -c netBlocker.elf.sha256)
```

The first channel build creates a private Ed25519 key in `~/Library/Application Support/netBlocker/` with mode 0600. Keep an encrypted backup. Keep this file private and out of the repository and release assets. Losing it requires a manual installation to establish trust in a new key. Check the printed key creation message if you move to another Mac. The public verification key is embedded in the ELF.

Before subsequent releases, increase the three numeric components in `VERSION` as appropriate and match the native content version in `native/sce_sys/param.json`. For example, 0.9.0 maps to 01.009.000. The first field uses the major number plus one. Test the final file on hardware.

Publish these three assets on the same public GitHub release. Mark stable builds Latest. See [the publishing guide](../RELEASING.md) for the draft helper, pre-releases and automatic PLDMGR catalogs on GitHub Pages.

| Release asset | Use |
| --- | --- |
| `netBlocker.elf` | The only file users copy to the PS5. |
| `netBlocker.update` | The 128-byte signed record the app reads to check and verify upgrades. |
| `netBlocker.elf.sha256` | Checks manual transfers and lets the catalog workflow verify the published ELF. |

Use a trusted source for the initial download. Anyone with the released binaries can recover the local dashboard pairing token. It checks matching builds and does not provide a security boundary against other software on the console.

## Verification and activation

Checks use the [latest-release asset URLs](https://docs.github.com/en/repositories/releasing-projects-on-github/linking-to-releases) for the configured repository. libcurl uses the [embedded CA bundle](https://curl.se/libcurl/c/CURLOPT_CAINFO_BLOB.html) for both downloads and list imports. Release downloads allow at most four HTTPS redirects. Imported lists still require direct links. A blocked GitHub hostname or invalid system clock can prevent a check.

The release record contains a 12-byte product identifier, three 32-bit version numbers, ELF size, receipt offset and a SHA-256 digest. These integers are little-endian. The last 64 bytes are the Ed25519 signature of the first 64 bytes. The digest covers the full ELF with its 128-byte reserved receipt slot zeroed. The embedded record must exactly match the signed release record. Size is limited to 64 MiB. Keep space for a pending ELF, a verified backup and a staged title.

The updater accepts a strictly newer signed version for installation. It verifies the current managed file against the running build, saves a verified backup, then replaces `/data/netBlocker/netBlocker.elf` by rename after a read-back check. Activation happens on the next launch by the user's existing loader. No update changes the loader configuration. A direct PC launch or another storage location can still check for a newer release but requires manual replacement.
