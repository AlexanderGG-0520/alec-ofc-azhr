# Signed pacman repository (Azahar YW)

The public source repository `AlexanderGG-0520/azahar-yw` builds the `azahar-yw-git` binary package from `release/yw-vX.Y.Z`, pinned to the matching published release tag and publishes an Arch Linux **x86_64** repository through GitHub Pages.

- Repository database: `https://alexandergg-0520.github.io/azahar-yw/pacman/x86_64/azahar-yw.db`
- Signing public key: `https://alexandergg-0520.github.io/azahar-yw/pacman-repo-key.asc`
- Workflow: `.github/workflows/yw-pacman-repo.yml`
- Package/repository names: `azahar-yw-git` / `azahar-yw`

## One-time maintainer setup

1. In **Settings → Pages** for `AlexanderGG-0520/azahar-yw`, enable Pages and select **GitHub Actions** as the publication source. The built-in `GITHUB_TOKEN` cannot enable Pages on a previously unconfigured repository.
2. In **Settings → Secrets and variables → Actions**, configure the **existing** repository signing key as one of `PACMAN_GPG_PRIVATE_KEY`, `PACMAN_GPG_KEY`, or `PACMAN_REPO_GPG_PRIVATE_KEY`. The secret can be an ASCII-armored private key or its base64-encoded contents.
3. If the private key requires a passphrase, set `PACMAN_GPG_PASSPHRASE`, `PACMAN_GPG_PASSWORD`, or `PACMAN_REPO_GPG_PASSPHRASE`.
4. **Reuse the old GPG signing key** whenever possible. Replacing the key changes the fingerprint and requires users to verify and trust the new key. Do not publish the private key in git or in release assets.

The workflow fails closed if no signing key is configured. The private key is used only in the separate signing job, after the package build, and is not included in the Pages output.

## Publishing

The release dry-run builds and validates the Arch x86_64 package once. It embeds the intended release tag, uses the exact source SHA in the package version, and retains the complete package, source metadata and SHA-256 as the `yw-arch-package-<tag>` artifact.

Both normal publication and verified dry-run publication call `yw-pacman-repo.yml` in the same Actions run using `workflow_call`, after the GitHub release is published. The caller supplies the exact tag and source run ID. The reusable workflow checks the published tag, successful validation jobs, package filename, package version and checksum; it signs the existing package, creates the repository database and deploys Pages. **No compilation or automatic rebuild fallback is allowed.** An absent, expired or invalid artifact fails closed.

Integration pushes and release events do not republish packages. For recovery, manually run the pacman workflow on `integration/yw` with the published version and original build run ID. If no valid package artifact exists, a separate intentional build must be arranged; legacy releases do not gain artifacts retroactively.

The Pages environment `azahar-yw-pages` must allow `release/*` as well as the trusted manual recovery refs. The called workflow retains its caller's ref. The signing key is inherited only by the reusable workflow; package verification occurs before importing it. A successful deployment job is required before announcing availability.

## Client setup

Download the public key, verify its fingerprint with a trusted source, then add and locally sign it with `pacman-key`. Do not trust an unknown key solely because it is downloadable.

Add this repository to `/etc/pacman.conf`:

```ini
[azahar-yw]
SigLevel = Required DatabaseRequired TrustedOnly
Server = https://alexandergg-0520.github.io/azahar-yw/pacman/$arch
```

If you already use `[azahar-yw]` at the former `alec-ofc-azhr` Pages URL, update only the `Server` line above. Keep the existing trusted key and `SigLevel` unchanged.

Then run `sudo pacman -Syu` followed by `sudo pacman -S azahar-yw-git`. **Never** change `SigLevel` to `Never` as a workaround.

Only **x86_64** binaries are published by this workflow. The existing PKGBUILD remains available at `packaging/aur/` for development source builds; the signed binary workflow overrides its source to the published release commit.

## Publish a verified dry-run without rebuilding

On a release branch containing `.github/workflows/yw-publish-verified.yml`, push a dedicated commit adding only `.github/publish-verified/yw-vX.Y.Z.json`. Use a successful, non-publishing all-target run of `yw-release.yml` for the same branch, and its unexpired verified-release-payload artifact. The marker has four string fields: `dry_run_id`, `dry_sha`, `artifact_id`, and `artifact_sha256` (64 lowercase hexadecimal digits, without the sha256 prefix). The workflow verifies provenance, checksums, expected files, upload digests and the release tag before calling Arch distribution in the same run. It does not rebuild the desktop/Android assets. Arch distribution reuses the separately retained validated Arch package from the same dry-run. Do not use a normal release-trigger marker to publish a verified payload.
