# Azahar YW Compatibility Fork v0.6.0 (prerelease)

## Changes

- Virtual YC Chip Manager for desktop and Android vanilla APK: create, insert, eject, rename and delete synthetic chips; persist consumption in the AYC format.
- Shared Japanese Yo-ki catalog for YWB2 and YW3, including the different sealing master numbers.
- Release builds display the release tag instead of a short commit hash.
- Fork-specific update notification and verified downloads. Windows installer, portable ZIP, macOS bundle, Linux AppImage and Android APK have platform-specific update paths. Arch Linux remains managed by pacman.
- Linux AppImage and Wayland AppImage release artifacts.

## Compatibility and known limitations

Experimental: actual aura unlock and consumption were confirmed in YWB2 Magnum and YW3 Sukiyaki for selected Yo-ki. Sword, Sushi and Tempura and other Yo-ki remain unverified. Full runtime regression testing and cross-platform updater testing are deferred; please report problems through GitHub Issues with version, OS, game version and relevant redacted logs.

Android YC management and self-update target the vanilla APK, not Google Play. Updating Android requires the same signing certificate and system installation confirmation. Desktop updates may require permissions; AppImage restart is manual. Keep backups of user data and the old application. Automatic recovery after power loss or a post-update startup crash is not implemented.

Do not use debug-signed validation APKs as release updates.
