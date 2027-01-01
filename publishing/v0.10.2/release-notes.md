# netBlocker v0.10.2 · Preview

DNS health checks now leave Activity, game lookup totals, suggestions and diagnostic captures unchanged. The dashboard distinguishes listener readiness from resolver health. Test results expire after five minutes.

Connection problems now have specific recovery steps. The dashboard shows its local build ID and a QR code for this release. Compare that ID with the service log before replacing files.

## Installation

- **ELF loader or PLDMGR** — Use [netBlocker.elf](https://github.com/prastegar/netblocker/releases/download/v0.10.2/netBlocker.elf) alone. It installs its paired Media dashboard.
- **Store dashboard** — Install [PPSA48753.zip](https://github.com/prastegar/netblocker/releases/download/v0.10.2/PPSA48753.zip) on internal storage first. Then run the matching ELF from this release. Update both files together. Store installs keep in-app replacement disabled.

Save your console DNS settings. Restore working DNS before stopping the old service. Start the new ELF once and rescan Media in ShadowMountPlus. Confirm version 01.010.002 and **Listeners ready**. Run the DNS health check, then verify fresh client traffic in Activity. Fresh installs block PlayStation Network, system update domains and telemetry by default. Some games require PSN.

[Installation guide](https://github.com/prastegar/netblocker/blob/v0.10.2/docs/INSTALL.md) · [License](https://github.com/prastegar/netblocker/blob/v0.10.2/LICENSE) · [PLDMGR preview feed](https://prastegar.github.io/netblocker/preview/payloads.json)
