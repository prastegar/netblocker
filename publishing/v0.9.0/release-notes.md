# netBlocker v0.9.0 for PS5

Filter DNS requests, manage game profiles and review blocked domains from the PS5 Media dashboard. One background ELF installs the dashboard and includes game detection.

**Fresh installs block PlayStation Network, system update domains and telemetry domains by default.** If an online game needs PSN, review **Overview → Block PlayStation Network**. Upgrading keeps your saved choices.

## Highlights

- Browse games and apps by tile, then assign a DNS profile.
- Check time in focus, DNS lookups, blocks and redirects for a saved game. Counts include background apps and reset when the service restarts.
- Select a saved game and press D-pad right to open diagnostics. Press Triangle to wait up to five minutes for the first lookup while that game is in focus. That lookup starts a five-minute capture.
- Import blocklists or test a hostname redirect before saving it.

## Install

1. Save your existing DNS settings. For an upgrade, restore working DNS, close the dashboard, stop the old service and back up `/data/netBlocker/`.
2. Download [netBlocker.elf](https://github.com/prastegar/netblocker/releases/download/v0.9.0/netBlocker.elf). Copy it to `/data/netBlocker/netBlocker.elf` and start it once with a background loader. If you install through PLDMGR instead, maintain that copy in PLDMGR. Avoid running two copies.
3. Rescan ShadowMountPlus and open **Media → netBlocker**. Look for `PPSA48753` version `01.009.000`.
4. Once DNS is online, use `127.0.0.1` as primary DNS if your setup supports it. Check **Activity** for fresh lookups. Keep the ELF running and restore your old DNS before stopping it.

## PLDMGR

After the catalog deploys, choose **Settings → Manage Sources → Add Source**. Add one [netBlocker source](https://prastegar.github.io/netblocker/).

- Preview builds, including the first 0.9.0 pre-release — `https://prastegar.github.io/netblocker/preview/payloads.json`
- Stable builds, available after the first stable release — `https://prastegar.github.io/netblocker/payloads.json`

## Compatibility

This is a preview build. Detection depends on firmware and title behavior. Profiles affect console DNS during the active session. Direct IP connections, cached answers and alternate resolvers can bypass filtering. DNS filtering cannot bypass PSN authentication.

[Setup and troubleshooting](https://github.com/prastegar/netblocker/blob/v0.9.0/README.md) · [SHA-256 checksum](https://github.com/prastegar/netblocker/releases/download/v0.9.0/netBlocker.elf.sha256)
