# Add netBlocker to the PS5 payload mirror

Please consider listing [netBlocker](https://github.com/prastegar/netblocker) under Networking. It provides a controller-operated Media dashboard for DNS filtering, game profiles, hostname redirects and short diagnostic captures.

- [Release v0.10.0](https://github.com/prastegar/netblocker/releases/tag/v0.10.0)
- [netBlocker.elf](https://github.com/prastegar/netblocker/releases/download/v0.10.0/netBlocker.elf) and [SHA-256](https://github.com/prastegar/netblocker/releases/download/v0.10.0/netBlocker.elf.sha256)
- [PLDMGR catalog](https://prastegar.github.io/netblocker/payloads.json) and [icons](https://prastegar.github.io/netblocker/icons.json)
- [Installation guide](https://github.com/prastegar/netblocker/blob/v0.10.0/README.md)

The ELF installs Media title PPSA48753 under `/data/homebrew/PPSA48753` and stores settings in `/data/netBlocker`. It runs in the background on loopback UDP 53 and TCP 19780. It needs a compatible loader and ShadowMountPlus. Users configure DNS manually. The default filters include PSN, telemetry and update domains. Game detection is built in.

Tested firmware, loader, ShadowMountPlus version and results — [add confirmed results]

Free noncommercial mirrors may redistribute the unmodified ELF under the [netBlocker Source-Available License](https://github.com/prastegar/netblocker/blob/v0.10.0/LICENSE). Please keep the embedded license and third-party notices intact. Commercial use requires a separate paid written license. AI use is prohibited.

Thank you for reviewing the request.
