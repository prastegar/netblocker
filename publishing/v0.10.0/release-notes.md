# netBlocker v0.10.0 for PS5

Filter DNS requests, manage game profiles and review blocked domains from the PS5 Media dashboard. One background ELF installs the dashboard and includes game detection.

**Fresh installs block PlayStation Network, system update domains and telemetry domains by default.** If an online game needs PSN, review **Overview → Block PlayStation Network**. Upgrading keeps your saved choices.

## Automatic updates

- Open **Overview → Options → Automatic updates**. Leave it off for notifications with **Update now** and **Later**, or turn it on to install new signed stable releases in the background.
- DNS keeps running until you choose to restart the service. In-app installs replace only a matching `/data/netBlocker/netBlocker.elf`. Update separate PLDMGR copies through PLDMGR.
- Use **Restore previous version** to roll back a managed upgrade. This also turns automatic installation off.

## Install

1. Save your existing DNS settings. For an upgrade, restore working DNS, close the dashboard, stop the old service and back up `/data/netBlocker/`.
2. Download [netBlocker.elf](https://github.com/prastegar/netblocker/releases/download/v0.10.0/netBlocker.elf). Copy it to `/data/netBlocker/netBlocker.elf` and start it once with a background loader. If you install through PLDMGR instead, maintain that copy in PLDMGR. Avoid running two copies.
3. Rescan ShadowMountPlus and open **Media → netBlocker**. Look for `PPSA48753` version `01.010.000`.
4. Once DNS is online, use `127.0.0.1` as primary DNS if your setup supports it. Check **Activity** for fresh lookups. Keep the ELF running and restore your old DNS before stopping it.

## PLDMGR

After the catalog deploys, choose **Settings → Manage Sources → Add Source**. Add one [netBlocker source](https://prastegar.github.io/netblocker/).

- Preview builds — `https://prastegar.github.io/netblocker/preview/payloads.json`
- Stable builds, available after the first stable release — `https://prastegar.github.io/netblocker/payloads.json`

## License

The [netBlocker Source-Available License](https://github.com/prastegar/netblocker/blob/v0.10.0/LICENSE) permits free noncommercial use and redistribution under its terms. AI use is prohibited. Commercial use requires a separate paid written license. The installed `assets/BUILD.txt` includes the full terms. Third-party components keep their own licenses.

## Compatibility

This is a preview build. Detection depends on firmware and title behavior. Profiles affect console DNS during the active session. Direct IP connections, cached answers and alternate resolvers can bypass filtering. DNS filtering cannot bypass PSN authentication.

[Setup and troubleshooting](https://github.com/prastegar/netblocker/blob/v0.10.0/README.md) · [SHA-256 checksum](https://github.com/prastegar/netblocker/releases/download/v0.10.0/netBlocker.elf.sha256)
