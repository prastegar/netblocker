# Add netBlocker v0.10.1 (PPSA48753)

Following up on [the separate service discussion](https://github.com/darkxex/ps5-homebrew-catalog/issues/2198#issuecomment-8161787477). This submission packages the netBlocker Media dashboard for internal storage. Its companion service verifies the installed files at `/data/homebrew/PPSA48753` and leaves store files in place.

**Requires ShadowMountPlus and the [matching background ELF](https://github.com/prastegar/netblocker/releases/download/v0.10.1/netBlocker.elf).** Users launch the ELF once through their loader. The dashboard alone cannot filter DNS. Both components must come from the same build. Fresh installs block PSN, telemetry and system update domains by default.

[Preview release](https://github.com/prastegar/netblocker/releases/tag/v0.10.1) · [Installation](https://github.com/prastegar/netblocker/blob/v0.10.1/docs/INSTALL.md) · [Custom noncommercial license](https://github.com/prastegar/netblocker/blob/v0.10.1/LICENSE)

Please confirm the custom license identifier is suitable for the catalog.
