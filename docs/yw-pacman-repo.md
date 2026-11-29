# Signed pacman repository (Azahar YW)

The public source repository `AlexanderGG-0520/alec-ofc-azhr` builds the `azahar-yw-git` binary package from `release/yw-vX.Y.Z`, pinned to the matching published release tag and publishes an Arch Linux **x86_64** repository through GitHub Pages.

- Repository database: `https://alexandergg-0520.github.io/alec-ofc-azhr/pacman/x86_64/azahar-yw.db`
- Signing public key: `https://alexandergg-0520.github.io/alec-ofc-azhr/pacman-repo-key.asc`
- Workflow: `.github/workflows/yw-pacman-repo.yml`
- Package/repository names: `azahar-yw-git` / `azahar-yw`

## One-time maintainer setup

1. In **Settings → Pages** for `AlexanderGG-0520/alec-ofc-azhr`, enable Pages and select **GitHub Actions** as the publication source. The built-in `GITHUB_TOKEN` cannot enable Pages on a previously unconfigured repository.
2. In **Settings → Secrets and variables → Actions**, configure the **existing** repository signing key as one of `PACMAN_GPG_PRIVATE_KEY`, `PACMAN_GPG_KEY`, or `PACMAN_REPO_GPG_PRIVATE_KEY`. The secret can be an ASCII-armored private key or its base64-encoded contents.
3. If the private key requires a passphrase, set `PACMAN_GPG_PASSPHRASE`, `PACMAN_GPG_PASSWORD`, or `PACMAN_REPO_GPG_PASSPHRASE`.
4. **Reuse the old GPG signing key** whenever possible. Replacing the key changes the fingerprint and requires users to verify and trust the new key. Do not publish the private key in git or in release assets.

The workflow fails closed if no signing key is configured. The private key is used only in the separate signing job, after the package build, and is not included in the Pages output.

## Publishing

- A change to the package files, workflow, or `.github/pacman-repo-trigger/**` on `integration/yw` starts a build of the newest published version (including prereleases).
- Publishing a new GitHub Release starts a build (workflow is also present on the default branch `master`).
- **Actions → Azahar YW pacman repository → Run workflow** runs it manually from `master` or `integration/yw`. Set `version` to a published tag (for example `yw-v0.5.1`), or leave it empty to select the newest published version.

The workflow builds as an unprivileged user from the exact published tag commit on the selected release branch. Missing branches, invalid releases, and tags not contained in the release branch fail closed; the development branch is never used as the package source. The source repository is public, but the workflow still uses the local checkout to ensure the package corresponds to the selected commit. The workflow signs the package, creates the `azahar-yw.db` / `azahar-yw.files` databases and their detached signatures, and publishes the package plus public key. The Pages deployment is only attempted after all prior steps succeed.

**Verification before announcing success:** the workflow must finish with a successful **deploy** job; the database and `.sig` files must return HTTP 200; an Arch/CachyOS client must successfully run `pacman -Sy` against the repository without weakening signature verification. The existence of a workflow or build artifact alone is not proof that the repository is live.


### Deployment environment

The GitHub Pages deployment runs in the dedicated GitHub Actions environment `azahar-yw-pages`, rather than `github-pages`. This avoids inheriting an existing `github-pages` environment policy that may only permit `master` while the pacman build runs on `integration/yw`. The workflow restricts deployment to `integration/yw`, `master`, or a published release event. For stronger enforcement, protect the `azahar-yw-pages` environment under **Settings → Environments → azahar-yw-pages** and explicitly allow the intended branches and release tags. Do not restrict it solely to `master` if the integration branch must publish.

## Client setup

Download the public key, verify its fingerprint with a trusted source, then add and locally sign it with `pacman-key`. Do not trust an unknown key solely because it is downloadable.

Add this repository to `/etc/pacman.conf`:

```ini
[azahar-yw]
SigLevel = Required DatabaseRequired TrustedOnly
Server = https://alexandergg-0520.github.io/alec-ofc-azhr/pacman/$arch
```

Then run `sudo pacman -Syu` followed by `sudo pacman -S azahar-yw-git`. **Never** change `SigLevel` to `Never` as a workaround.

Only **x86_64** binaries are published by this workflow. The existing PKGBUILD remains available at `packaging/aur/` for development source builds; the signed binary workflow overrides its source to the published release commit.
