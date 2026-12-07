# Installation and updates

[Home](../README.md) · [日本語](../README.ja.md) · [Feature guides](FEATURES.md)

## Before installation

Back up your saves, NAND, SDMC and emulator user data. Obtain game and system data lawfully. This fork is independent of official Azahar.

Download only the assets actually attached to the desired [release](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases). If the release supplies `SHA256SUMS.txt`, compare the downloaded file's SHA-256 with the matching entry before running it. On Windows use `Get-FileHash -Algorithm SHA256 <file>` in PowerShell; on Linux use `sha256sum <file>`; on macOS use `shasum -a 256 <file>` (replace the placeholder with the filename).

## Windows

Choose the Windows MSYS2 installer (`*-installer.exe`) or portable ZIP. Run the installer or extract the ZIP into a dedicated directory. Keep backups before migrating user data or replacing a previous installation.

## Linux

Download the x86_64 AppImage. Use the Wayland variant on a native Wayland desktop, or the default variant when appropriate. Mark the downloaded file executable and launch it (replace the filename with the actual downloaded asset):

```sh
chmod +x ./azahar-yw-vX.Y.Z-linux-appimage.AppImage
./azahar-yw-vX.Y.Z-linux-appimage.AppImage
```

For Arch Linux and CachyOS, the package is `azahar-yw-git`. Follow the [signed pacman repository client setup](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/integration/yw/docs/yw-pacman-repo.md#client-setup), verifying the signing key fingerprint against a trusted source before importing it. Never disable package or database signature verification. Once configured:

```sh
sudo pacman -Syu azahar-yw-git
```

The signed binary repository targets x86_64. A [PKGBUILD](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/integration/yw/packaging/aur) is available for local development-source builds. Check actual AUR availability before using an AUR helper.

## macOS

Download the macOS Universal ZIP, extract it and install the app bundle in the desired application directory. Use the operating system's normal security checks; do not disable system-wide security protections.

## Android

Download the signed arm64 vanilla APK from Releases. Android package ID: `io.github.alexandergg0520.azaharyw`. Allow installation from the chosen source only as needed. This fork is distributed through GitHub, not Google Play.

For [Obtainium](https://github.com/ImranR98/Obtainium/releases), add the following GitHub source:

```text
https://github.com/AlexanderGG-0520/alec-ofc-azhr
```

Enable **Include prereleases** if using prerelease builds, and use the APK filter:

```text
^azahar-yw-v[0-9]+\.[0-9]+\.[0-9]+-android-arm64\.apk$
```

In-place APK updates require the same package ID and signing certificate. Back up user data before uninstalling a build with an incompatible signature. Do not update a release with a debug-signed validation APK.

## Updating

Fork-specific update notifications and verified download paths are available on supported desktop and Android builds. OS confirmation or permissions may be required; AppImage restart is manual. Arch users update through pacman. If an in-app update fails, back up data and use the published release assets instead. Full cross-platform runtime verification is not complete.

## Building from source

The default branch is legacy code. Use [integration/yw](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/integration/yw) or a release tag and follow the development branch's [build instructions](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/integration/yw/README.md#linux開発ソースからビルド). Clone with submodules and use the dependencies required by that revision. A successful build does not establish game compatibility.
