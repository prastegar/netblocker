# Publishing netBlocker

The [GitHub release](https://github.com/prastegar/netblocker/releases) carries three files. GitHub Pages serves the PLDMGR feeds and icons at [prastegar.github.io/netblocker](https://prastegar.github.io/netblocker/). Signing stays on the build Mac.

## Enable GitHub Pages once

1. Include the Pages and CI workflows under **.github/workflows** on the default branch of `prastegar/netblocker`.
2. Open [Settings → Pages](https://github.com/prastegar/netblocker/settings/pages). Under **Build and deployment → Source**, select **GitHub Actions**. Use the existing workflows in this kit.
3. This workflow deploys the entire repository Pages site. If you already host another site there, merge the catalog output into its deployment before enabling this one. The kit assumes the default project URL and a public repository.

No signing key, personal access token or separate hosting branch is needed in GitHub. The build job uses the read-only GitHub token. Only the deployment job has Pages and identity-token write permissions.

## If you already created the 0.9.0 draft

Keep your tested binary, tag and target commit. Do **not** rerun build or draft just to switch catalogs.

1. From the 0.9.0 checkout with the original three signed files in `release/`, run `bash tools/release.sh prepare` to refresh both Markdown drafts. Save any custom edits first. If you only have the draft online, edit the PLDMGR paragraph directly using [the template](publishing/v0.9.0/release-notes.md). Preserve its existing checksum.
2. Open the existing draft in [Releases](https://github.com/prastegar/netblocker/releases). Check the tag is `v0.9.0`. Remove only the two JSON attachments, `payloads.json` and `icons.json`. Check the three files below are present and paste the updated notes.
3. Publish as a pre-release after testing. In [Actions → Publish PLDMGR catalog](https://github.com/prastegar/netblocker/actions/workflows/catalog-pages.yml), choose **Run workflow** on the default branch. This covers older draft commits that lack the release trigger. Only public assets can be read.
4. Follow the [verification steps](#verify-the-deployment) using Preview. The stable URL appears after the first stable release.

If 0.9.0 is already public, keep its existing attachments for old clients. Trigger the workflow manually. Share the new Pages links so users can switch before the next release. Older GitHub `latest/download/payloads.json` links stop working when Latest has only the three release assets.

## Build the next release on macOS

Use a clean checkout. For a new version, update `VERSION` and `native/sce_sys/param.json` together. For example, 0.10.0 uses `01.010.000`. Copy the two Markdown templates from [publishing/v0.10.0](publishing/v0.10.0) into the new tag directory and update the version, links, compatibility and features. The JSON previews are illustrative. Pages regenerates its catalog from public assets and its icon from the app artwork.

Commit and push the tested source before building. Confirm the GitHub host checks pass. From the project root run

```sh
make setup
bash tools/release.sh build
bash tools/release.sh check
```

The helper builds with `NB_REPOSITORY=prastegar/netblocker`. For an existing signed build, `bash tools/release.sh prepare` regenerates the notes and mirror request. Older local JSON files can remain on disk. They are never uploaded by the new helper.

**Keep the private signing key on your Mac.** The first signed build creates `~/Library/Application Support/netBlocker/prastegar_netblocker.key`. Keep an encrypted backup. Restore the original key with mode 0600 before releasing from another Mac. Existing installations trust that key.

Test the exact ELF on PS5, including pairing, DNS routing, profiles, diagnostics and closing the dashboard. Each rebuild changes the pairing token. Record the firmware and loader versions.

## Create and publish a new draft

Use either the [GitHub website](https://github.com/prastegar/netblocker/releases/new) or the CLI helper. For a website draft, select the tested commit, tag it `vX.Y.Z`, paste `release/release-notes.md` and attach only the following files from `release/`.

| File | Purpose |
| --- | --- |
| `netBlocker.elf` | Service and paired Media dashboard |
| `netBlocker.elf.sha256` | Checksum of the full ELF |
| `netBlocker.update` | Signed update record |

For a new CLI draft, install GitHub CLI and sign in first. The helper requires a clean checkout built with this script. It checks the remote commit, tag availability and local ELF, then uploads only the three files and creates an unpublished pre-release draft.

```sh
bash tools/release.sh draft
```

Review the attachments and choose **Publish release** when ready. Keep the GitHub pre-release checkbox selected during testing. Use a numeric tag like `v0.10.0` even for previews. To promote the same binary, clear the pre-release checkbox, update the notes and mark the release Latest. If you change the binary, increment the version.

## Verify the deployment

1. Run `bash tools/release.sh verify` on your Mac to compare the three public assets with the local files.
2. Look for **Catalog refresh**, followed by **Publish PLDMGR catalog** in GitHub Actions. Release events signal the deployment workflow on the default branch. The workflow re-reads both channels. A draft cannot trigger a public catalog entry.
3. Visit [the source picker](https://prastegar.github.io/netblocker/) and copy one URL. In PLDMGR use **Settings → Manage Sources → Add Source**. Confirm that the icon, version and download work. Choose one channel to avoid duplicate entries.

| Channel | Permanent URL | Selection |
| --- | --- | --- |
| Stable | [payloads.json](https://prastegar.github.io/netblocker/payloads.json) | GitHub Latest, excluding drafts and pre-releases. Absent until a stable release exists. |
| Preview | [preview/payloads.json](https://prastegar.github.io/netblocker/preview/payloads.json) | Highest numeric version among Latest and public pre-releases. Follows stable when no newer preview exists. |

Both feeds use [icons.json](https://prastegar.github.io/netblocker/icons.json). Each item links to the exact versioned ELF and carries its SHA-256. PLDMGR manages its own installed copies. The in-app updater still uses GitHub Latest and only replaces the managed file at `/data/netBlocker/netBlocker.elf`.

The generator checks the downloaded ELF, its checksum, embedded receipt, repository and version for consistency. Signing verifies the signature on the Mac. The catalog does not independently authenticate the publisher. A missing or mismatched asset stops deployment and leaves the previous Pages site intact. If no eligible release remains, disable the site manually if you need to withdraw it.

If no run starts, or assets were still becoming available, run **Publish PLDMGR catalog** manually on the default branch. If the repository uses an older stable release without the three required files, make a complete supported release Latest before deploying. For an existing site, check deployment restrictions for the default branch. See [GitHub Pages workflows](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages) and [PLDMGR custom repositories](https://github.com/itsPLK/ps5-payload-manager/blob/main/CUSTOM_REPOSITORIES.md).

## Request a default mirror listing

The packager includes the [project license](LICENSE) in the installed `assets/BUILD.txt` alongside separate third-party notices. Before release, verify that the tag contains the license, the release notes link to that exact revision and the bundled dependencies permit the planned distribution. Keep the three existing release assets.

Once the stable feed works, fill in the confirmed compatibility results and check the mirror terms in `release/listing-request.md`. Submit the request to [PS5 Payloads Mirror issues](https://github.com/itsPLK/ps5-payloads-mirror/issues/new/choose). The maintainers decide on inclusion.

## Offline checks

Run both tests from the project root after setup. They use synthetic signed files, temporary directories and simulated GitHub commands.

```sh
.venv/bin/python3 tests/release_store.py
.venv/bin/python3 tests/pages.py
```
