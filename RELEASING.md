# Publishing netBlocker

The [GitHub release](https://github.com/prastegar/netblocker/releases) carries four files from v0.10.1 onward. GitHub Pages serves the PLDMGR feeds and icons at [prastegar.github.io/netblocker](https://prastegar.github.io/netblocker/). Signing stays on the build Mac.

## Enable GitHub Pages once

1. Include the Pages and CI workflows under **.github/workflows** on the default branch of `prastegar/netblocker`.
2. Open [Settings → Pages](https://github.com/prastegar/netblocker/settings/pages). Under **Build and deployment → Source**, select **GitHub Actions**. Use the existing workflows in this kit.
3. This workflow deploys the entire repository Pages site. If you already host another site there, merge the catalog output into its deployment before enabling this one. The kit assumes the default project URL and a public repository.

No signing key, personal access token or separate hosting branch is needed in GitHub. The build job uses the read-only GitHub token. Only the deployment job has Pages and identity-token write permissions.

## v0.10.2 preview

Keep the earlier previews and their assets intact. Use the checked-in release helper for this version. The standalone v0.10.0 helper lacks the paired ZIP checks. For an existing working tree, merge the changed files into the root and review the diff before committing. Do not replace whole directories with partial ones.

## Build the next release on macOS

Use a clean checkout. For a new version, update `VERSION` and `native/sce_sys/param.json` together. For example, 0.10.2 uses `01.010.002`. Regenerate the public release link with `python3 tools/title/release_qr.py` in a maintainer environment with ReportLab installed. Commit the generated header. Normal builds use the checked-in header. Copy the two Markdown templates from [publishing/v0.10.2](publishing/v0.10.2) into the new tag directory and update the version, links, compatibility and features. Pages regenerates its catalog from public assets and its icon from the app artwork.

Commit and push the tested source before building. Confirm the GitHub host checks pass. From the project root run

```sh
make setup
make check-source
bash tools/release.sh build
bash tools/release.sh check
```

The helper builds with `NB_REPOSITORY=prastegar/netblocker`. For an existing signed build, `bash tools/release.sh prepare` regenerates the notes, follow-up message and catalog record. This overwrites local edits to those documents. Check the ELF checksum and the ZIP checksum embedded in the ELF. The helper keeps the catalog JSON local.

The local `release/size-report.txt` lists ELF and ZIP totals plus compressed and original bytes for each ZIP member. For a comparison, keep the previously approved ELF and dashboard ZIP together in a separate directory and run `NB_SIZE_BASELINE=/path/to/previous bash tools/release.sh check`. Growth above 10% prints a warning for review. Keep the report local.

### Optional source handoff

From a clean Git checkout, `python3 tools/source_bundle.py` writes the complete committed source under `build/source/`. To include a changed-files ZIP, add `--base /path/to/previous-complete.zip`. Use the earlier full archive with its `netBlocker/` root. The helper records both ZIP digests in the overlay comment and verifies the merged bytes, filenames and executable bits. If any file was deleted, distribute the full ZIP only. A replacement ZIP overlays files at the checkout root, including hidden directories. Review local changes first. Keep both source handoffs separate from the four release uploads.

**Keep the private signing key on your Mac.** The first signed build creates `~/Library/Application Support/netBlocker/prastegar_netblocker.key`. Keep an encrypted backup. Restore the original key with mode 0600 before releasing from another Mac. Existing installations trust that key.

Follow the [hardware checklist](docs/verification.md#ps5-checks-still-required) with the exact ELF and ZIP on PS5. Check both the ELF-only upgrade and a separate store-style install. Record which install method you tested. Each rebuild changes the pairing token. Record the firmware and loader versions.

## Create and publish a new draft

Use either the [GitHub website](https://github.com/prastegar/netblocker/releases/new) or the CLI helper. For a website draft, select the tested commit, tag it `vX.Y.Z`, paste `release/release-notes.md` and attach only the following files from `release/`.

| File | Purpose |
| --- | --- |
| `netBlocker.elf` | Service and paired Media dashboard |
| `netBlocker.elf.sha256` | Checksum of the full ELF |
| `netBlocker.update` | Signed update record |
| `PPSA48753.zip` | Paired Media dashboard for ProsperoStore |

For a new CLI draft, install GitHub CLI and sign in first. The helper requires a clean checkout built with this script. It checks the remote commit, tag availability and local assets, then uploads the four files and creates an unpublished pre-release draft.

```sh
bash tools/release.sh draft
```

Review the attachments and choose **Publish release** when ready. Keep the GitHub pre-release checkbox selected during testing. Use a numeric tag like `v0.10.2` even for previews. To promote the same binary, clear the pre-release checkbox, update the notes and mark the release Latest. If you change the binary, increment the version.

## Verify the deployment

1. Run `bash tools/release.sh verify` on your Mac to compare the four public assets with the local files.
2. Look for **Catalog refresh**, followed by **Publish PLDMGR catalog** in GitHub Actions. Release events signal the deployment workflow on the default branch. The workflow re-reads both channels. A draft cannot trigger a public catalog entry.
3. Visit [the source picker](https://prastegar.github.io/netblocker/) and copy one URL. In PLDMGR use **Settings → Manage Sources → Add Source**. Confirm that the icon, version and download work. Choose one channel to avoid duplicate entries.

| Channel | Permanent URL | Selection |
| --- | --- | --- |
| Stable | [payloads.json](https://prastegar.github.io/netblocker/payloads.json) | GitHub Latest, excluding drafts and pre-releases. Absent until a stable release exists. |
| Preview | [preview/payloads.json](https://prastegar.github.io/netblocker/preview/payloads.json) | Highest numeric version among Latest and public pre-releases. Follows stable when no newer preview exists. |

Both feeds use [icons.json](https://prastegar.github.io/netblocker/icons.json). Each item links to the exact versioned ELF and carries its SHA-256. PLDMGR manages its own installed copies. The in-app updater still uses GitHub Latest and only replaces the managed file at `/data/netBlocker/netBlocker.elf`.

The generator checks the downloaded ELF, its checksum, embedded receipt, repository and version for consistency. Signing verifies the signature on the Mac. The catalog does not independently authenticate the publisher. A missing or mismatched asset stops deployment and leaves the previous Pages site intact. If no eligible release remains, disable the site manually if you need to withdraw it.

If no run starts, or assets were still becoming available, run **Publish PLDMGR catalog** manually on the default branch. If the repository uses an older stable release without the three required files, make a complete supported release Latest before deploying. For an existing site, check deployment restrictions for the default branch. See [GitHub Pages workflows](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages) and [PLDMGR custom repositories](https://github.com/itsPLK/ps5-payload-manager/blob/main/CUSTOM_REPOSITORIES.md).

## Update the existing ProsperoStore listing

1. After publishing and verifying all four files, review `release/PPSA48753.json` against the [catalog metadata rules](https://github.com/darkxex/ps5-homebrew-catalog/blob/main/docs/metadata.md). Check the pinned version, icon and ZIP URL. The ZIP hash differs from the ELF hash. Keep `internalOnly` because the installer checks `/data/homebrew/PPSA48753`.
2. Review [the project license](LICENSE) and the bundled notices before distribution. The record uses a custom LicenseRef. Check GitHub’s license detection and confirm the identifier with maintainers if it differs or is unrecognized. Flag any review failure for the maintainers. Preserve the actual license terms.
3. In a fork of [the catalog](https://github.com/darkxex/ps5-homebrew-catalog), compare the accepted `apps/PPSA48753.json` with the generated record. Update version, artifact, digest and icon, preserving reviewed metadata and the internal storage restriction. Submit the record from the repository owner account. Use [the PR draft](publishing/v0.10.2/prospero-pr.md) and add your actual test results. Mention the separate ELF requirement. The local helper never submits a PR.

## Follow up on existing requests

After verifying the preview feed, use the generated `release/listing-request.md` in the existing [PLDMGR mirror](https://github.com/itsPLK/ps5-payloads-mirror/issues/81) and [Payloads Atlas](https://github.com/lucaszhongsj/ps5-payloads-atlas/issues/16) threads as needed. Keep all earlier preview links live. Send a short update in any private submission thread only if the submitted asset needs changing. Share confirmed firmware results for this build only. If a listing requires stable releases, wait until the tested version qualifies.

## Offline checks

Run both tests from the project root after setup. They use synthetic signed files, temporary directories and simulated GitHub commands.

```sh
.venv/bin/python3 tests/release_store.py
.venv/bin/python3 tests/pages.py
```
