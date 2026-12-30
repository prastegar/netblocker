# netBlocker v0.10.1 · Preview

This patch adds a separately packaged Media dashboard for app stores. The ELF still includes the dashboard and game detector. Existing users can keep their current installation method.

## Which file do I need?

- **ELF loader or PLDMGR** — Use [netBlocker.elf](https://github.com/prastegar/netblocker/releases/download/v0.10.1/netBlocker.elf) alone. Close Media, stop the old service and launch the new ELF once. Keep your saved settings and managed Media folder.
- **Store installation** — Install the [dashboard ZIP](https://github.com/prastegar/netblocker/releases/download/v0.10.1/PPSA48753.zip) on internal storage first. Then run the matching ELF from this release in your loader. The tile alone cannot filter DNS. Update both components together. Store installs receive alerts with automatic replacement disabled.

Use ShadowMountPlus to rescan Media and confirm PPSA48753 shows 01.010.001. Keep just one copy of the title. See the [installation guide](https://github.com/prastegar/netblocker/blob/v0.10.1/docs/INSTALL.md) before switching methods.

**DNS safety** — Save your current DNS settings. Wait for DNS online before using local DNS. Restore working DNS before stopping netBlocker. Fresh installs block PlayStation Network, telemetry and system update domains by default. Some games require PSN.

The signed update record and ELF checksum support verification. Keep them on the release page. This preview stays separate from the stable update channel.

[Project license](https://github.com/prastegar/netblocker/blob/v0.10.1/LICENSE) · [PLDMGR preview feed](https://prastegar.github.io/netblocker/preview/payloads.json)
