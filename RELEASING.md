# Release netBlocker on GitHub and PLDMGR

This kit targets [prastegar/netblocker](https://github.com/prastegar/netblocker). The walkthrough uses tag `v0.9.0`, Media title `PPSA48753` and content version `01.009.000`. Use a public repository for public downloads. Check [existing releases](https://github.com/prastegar/netblocker/releases) first. If you have published this version already, choose a newer version before distributing a different build.

## 1. Prepare the source

Extract the kit into the project root beside the Makefile. Review the changes, especially the replacement `prepare_store.py`. The user README stays unchanged.

Edit [release notes](publishing/v0.9.0/release-notes.md) if needed. Commit and push the source and kit to GitHub. Confirm that GitHub Actions passed for that commit. The host checks exercise Linux builds. Build and sign the PS5 ELF on your Mac.

## 2. Build locally

From the repository root on macOS with Homebrew, Git and Python 3 installed, run

```sh
make setup
bash tools/release.sh build
bash tools/release.sh check
```

The build runs `make release NB_REPOSITORY=prastegar/netblocker` and generates the PLDMGR catalog, icons, notes and listing request. It does not publish. If you already built that exact signed version, use `bash tools/release.sh prepare` instead of rebuilding and use the website option below. An ordinary offline build lacks the signed update record.

**Protect the signing key.** On the first channel build the packager creates `~/Library/Application Support/netBlocker/prastegar_netblocker.key`. Keep an encrypted backup. Never commit, upload or send it. On a replacement Mac, restore the original key with mode 0600 before building. Existing installations trust that key. If a previously used signing identity is missing, stop before generating another.

## 3. Test the final files

- Run `bash tools/release.sh check` to check the ELF, receipt, version, SHA-256, catalog links and artwork for consistency. The signing step verifies the signature. The catalog check does not independently authenticate a publisher.
- Test the exact final ELF on the console. Check install, pairing, DNS routing, app tiles, profile switching, diagnostics and closing the dashboard. Verify that only one service is running. Save firmware, loader and ShadowMountPlus versions with the results.
- New builds regenerate the pairing token. If you rebuild, repeat the checks and use all five assets from that run.
- Review `release/release-notes.md`. The generated text includes the checksum. A new build or prepare step regenerates the drafts. Edit the source template to keep changes.

## 4. Create one GitHub draft

**Website.** Open [New release](https://github.com/prastegar/netblocker/releases/new). Choose tag `v0.9.0` on the tested commit and title `netBlocker v0.9.0`. Paste `release/release-notes.md` into the description. Attach exactly these five files from `release/`. Select pre-release for initial testing and save the draft.

| File | Purpose |
| --- | --- |
| `netBlocker.elf` | PS5 service, detector and paired Media dashboard |
| `netBlocker.elf.sha256` | Checksum of the complete ELF |
| `netBlocker.update` | Signed update record |
| `payloads.json` | PLDMGR entry with version-specific links, date and ELF checksum |
| `icons.json` | PLDMGR icon catalog |

**Optional GitHub CLI.** For a clean Git checkout built with the build command above, you can have the helper create the draft and attach the five assets. Install GitHub CLI with `brew install gh` and sign in with `gh auth login` if needed. This command uploads files to GitHub and leaves the release unpublished.

```sh
bash tools/release.sh draft
```

The helper checks the Git commit, tag availability and local ELF. If a draft already exists, edit it on GitHub. Keep `release/.built-from`, drafts, keys and preview files off the asset list. The [GitHub release guide](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository) explains the final review and publish controls.

## 5. Publish and verify

Check the target commit, release notes, filenames and distribution rights. Choose **Publish release** when ready. A draft cannot serve public PLDMGR downloads. After publishing, compare all five public downloads with your local copies.

```sh
bash tools/release.sh verify
```

For a stable release, remove the pre-release designation, review the preview wording and mark it **Latest**. The app checks the latest release for signed upgrades. A test installation already running 0.9.0 needs a higher signed version for a subsequent in-app upgrade. Keep earlier release downloads available.

## 6. Add the PLDMGR source

Use **Settings → Manage Sources → Add Source** in a compatible PLDMGR version. Paste the catalog URL, then refresh and verify that the icon, version and download work. See the [custom repositories guide](https://github.com/itsPLK/ps5-payload-manager/blob/main/CUSTOM_REPOSITORIES.md).

For this public version, including a published pre-release, use

```text
https://github.com/prastegar/netblocker/releases/download/v0.9.0/payloads.json
```

For users who want future stable releases, use this URL once a stable release with the five assets is Latest

```text
https://github.com/prastegar/netblocker/releases/latest/download/payloads.json
```

Choose one source to avoid duplicate entries. PLDMGR manages its own installation path. Use PLDMGR for those updates. netBlocker’s in-app replacement works with the managed path `/data/netBlocker/netBlocker.elf`. Avoid running both copies.

## 7. Request inclusion in the default mirror

After verifying the public downloads, complete the two fields in `release/listing-request.md` with actual test results and the redistribution permission you can grant. Submit it to [PS5 Payloads Mirror issues](https://github.com/itsPLK/ps5-payloads-mirror/issues/new/choose). The maintainers decide whether to list the app. A custom source is independently usable.

## Maintaining the kit

For later releases, change `VERSION` and `native/sce_sys/param.json` together. Copy the two Markdown templates into a folder under `publishing/` named after the new tag, then update the notes, title version and links. The JSON files there illustrate the catalog and artwork. The helper regenerates the real files from the signed ELF and app icon. Only upload files from `release/`.

For an optional offline helper test after setup, run `.venv/bin/python3 tests/release_store.py`. It uses a temporary repository, a synthetic signed fixture and simulated GitHub commands. No credentials or PS5 SDK are required for that test.
