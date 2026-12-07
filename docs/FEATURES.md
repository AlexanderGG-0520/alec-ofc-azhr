# Fork-specific feature guides

[Home](../README.md) · [Installation](INSTALLATION.md) · [Compatibility](COMPATIBILITY.md)

Use a published build containing the feature. Back up data before testing.

## Yo-kai Watch 2 local play

Both peers should use compatible builds, connect to the same Azahar multiplayer room and use distinct virtual console identities (including MAC addresses). Use matching game regions and compatible game versions. Start the game's local communication mode. Joining a room alone does not establish a successful game session.

## StreetPass over multiplayer rooms

Both peers need a compatible build, a running game and completed in-game StreetPass registration. Join the same room with distinct console identities. A separate UDS battle session is not required. Delivery is experimental and depends on game state. Do not use valuable unbacked-up saves for testing.

## NetPass (experimental)

v0.6.4 adds HLE CECD SPR operations used by NetPass. With a compatible NetPass installation and game, configure in-game StreetPass first, use distinct virtual console identities and keep CECD in HLE mode for the new path. Use NetPass normally, then check the game's StreetPass data. Obtain and configure NetPass separately using its own documentation; it is not bundled here.

Actual incoming wandering Yo-kai were verified in YW2; outgoing slot processing and HTTP 200 responses were observed. End-to-end delivery of outgoing NetPass messages to an independent online client is still unverified. See the [v0.6.4 release notes](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/release/yw-v0.6.4/docs/releases/yw-v0.6.4.md).

## Virtual YC chips and Yo-ki

1. Launch a supported game and reach its Yo-ki scan screen.
2. Desktop: open **File → Virtual YC Chip Manager**. Android vanilla: open **amiibo → Virtual YC Chip Manager** in the in-game menu.
3. Choose a Yo-ki, create a named chip and insert it.
4. Complete the in-game unlock and eject the chip. On Android, reopen the manager to refresh consumption status.

Chips use the `.ayc` format and are stored under the desktop user directory's `yc-chips` folder or Android app-private storage. The manager supports chip duplication in later builds; duplication and all consumption behavior are not exhaustively verified. The catalog does not guarantee every Yo-ki or physical medal works.

## Level256 Network (experimental, optional)

This fork provides opt-in compatibility with the supported signed Level256 3GX plugin. The external service and its plugin are independently operated and not distributed here. Follow the provider's official setup and access requirements, enable only the relevant fork compatibility option, and use a supported game and plugin version.

This is not an endorsement, affiliation, or promise of ongoing service support. Service changes can break compatibility; the maintainer may choose whether to investigate future issues. Do not share keys, account credentials or private diagnostic data.

See the [development branch documentation](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/integration/yw/README.md) for additional technical details and historical verification.
