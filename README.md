# Azahar YW Compatibility Fork

**An independent, unofficial Azahar fork focused on improving compatibility and usability for the Yo-kai Watch series on Nintendo 3DS.**

Maintained by [AlexanderGG](https://github.com/AlexanderGG-0520), building on [Azahar](https://github.com/azahar-emu/azahar) and [utosa123's YW2 local-play work](https://github.com/utosa123/azahar).

[**Download releases**](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases) · [**Installation**](docs/INSTALLATION.md) · [**Feature guides**](docs/FEATURES.md) · [**Report a problem**](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues) · [**日本語**](README.ja.md)

## Get started

| Platform | Distribution |
| --- | --- |
| Windows | Installer or portable ZIP |
| Linux | AppImage (default or Wayland); Arch/CachyOS package |
| macOS | Universal ZIP |
| Android | Signed arm64 APK; optional Obtainium updates |

Choose a published release and its actual assets from [GitHub Releases](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases), including prereleases where appropriate. See [installation instructions](docs/INSTALLATION.md) for platform-specific steps and checksum verification.

> [!IMPORTANT]
> This is not an official Azahar, Nintendo, LEVEL-5, NetPass or Level256 Network project. Back up saves, NAND, SDMC and user data before installing, updating or testing experimental features.

## What makes this fork different?

- Yo-kai Watch 2 local multiplayer compatibility, camera and HOME Menu fixes.
- Experimental StreetPass over multiplayer rooms and experimental NetPass support via HLE CECD (v0.6.4).
- Virtual YC Chip Manager for selected Yo-ki in Yo-kai Watch 3 and Blasters 2.
- Optional experimental compatibility with Level256 Network.
- Targeted graphics, input, save-date, stability and performance improvements, including Linux Wayland/NVIDIA fixes.
- Fork-specific update notifications and platform-specific update paths; Arch packages use pacman.

Other 3DS games may also run; this project does not guarantee compatibility with every game, region, platform or external service. See [compatibility and verification status](docs/COMPATIBILITY.md) for tested cases and known limitations.

## Documentation

- [Installation and updates](docs/INSTALLATION.md)
- [Using fork-specific features](docs/FEATURES.md)
- [Compatibility and known limitations](docs/COMPATIBILITY.md)
- [Contributing and reporting bugs](CONTRIBUTING.md)
- [AI use and contribution policy](AI-POLICY.md)

## Source and development

| Branch or reference | Purpose |
| --- | --- |
| `master` (this branch) | Public entry point and legacy code. It does not contain all current fork features. |
| [`integration/yw`](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/integration/yw) | Main development branch; may contain unreleased changes. |
| [Release tags and assets](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases) | Fixed versioned source snapshots and published binaries. |

Use a release tag for reproducible builds, or `integration/yw` for development. Do not build the default branch expecting the latest features.

## Support, credits and licensing

Please open an [issue](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues) for bug reports or feature requests. Issue-first, maintainer-led development is preferred; AI-assisted contributions are welcome under our [policy](AI-POLICY.md). This project uses AI assistance, including ChatGPT and OpenAI Codex, with maintainer responsibility for changes and verification.

The current development branch is distributed under [GPL-3.0-or-later](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/integration/yw/LICENSE), while this legacy branch retains its [existing license notices](license.txt). Previous releases retain their applicable licenses; third-party notices and attribution remain in effect.

Game ROMs, firmware, encryption keys, Level256 plugins and credentials are not distributed here. Use lawfully obtained game and system data and follow external services' rules.
