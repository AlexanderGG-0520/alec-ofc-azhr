# Compatibility and known limitations

[Home](../README.md) · [Feature guides](FEATURES.md) · [Report an issue](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues)

This is a record of targeted verification, not a comprehensive compatibility matrix. Results may depend on release, game region, OS, driver, service version and configuration.

| Feature | Verified scope | Limitations |
| --- | --- | --- |
| YW2 local play | Inherits NWM/UDS polling fixes from utosa123's fork; Japanese local communication was demonstrated. | Not all versions, platforms or communication modes tested. |
| Room-based StreetPass | YW2 Shin'uchi Pandanoko appearance; v0.6.4 two isolated instances exchanged four messages in each direction and retained data after restart. | Not all games or platforms tested. |
| NetPass / HLE CECD | v0.6.4 incoming wandering Yo-kai in YW2; outgoing slot processing and HTTP 200 responses. | Independent online recipient delivery of outgoing messages is unverified; incomplete CECD/HTTP coverage; rollback is not fully atomic if storage recovery fails. |
| Virtual YC chips | Selected Yo-ki unlocks in YWB2 Magnum (Sky, Earth, Adventure, Shadow) and YW3 Sukiyaki (Sky, including consumption). | Sword, Sushi, Tempura, full catalog, physical medals and exhaustive duplication/consumption testing remain unverified. |
| Level256 Network | Linux Red Cat Corps / Moon Rabbit Crew room listing and entry with v2.0.1 signed plugin; targeted Windows connectivity regression fixed in v0.6.2. | Experimental, opt-in; Android on-device behavior and all service features not verified. Third-party availability and future compatibility not guaranteed. |
| Camera | Linux YW2 Fushigi Lens solid-green image improvement. | Other devices/OS configurations not fully tested. |
| HOME / Discord | Targeted HOME/DSP event-race and Discord startup deadlock fixes. | Full on-screen HOME navigation and game launch not established for the v0.4.4 fix. |
| Linux rendering | v0.6.4 targeted native Wayland/NVIDIA OpenGL fixes and AppImage startup checks. | Not exhaustive GPU/driver/compositor coverage. |
| Automatic updates | Fork-specific verified downloads and platform update paths. | Full runtime regression coverage across operating systems is incomplete. |

Other 3DS games may work; this fork is not a guarantee of upstream parity. Selected upstream backports do not imply all changes from an upstream release are included.

## Validation references

- [v0.6.4](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/release/yw-v0.6.4/docs/releases/yw-v0.6.4.md): local CTest 269 passed, 5 skipped, 0 failed (274 total); CECD 4 cases, 38 assertions.
- [v0.6.2](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/integration/yw/docs/releases/yw-v0.6.2.md): targeted Windows TCP connection-readiness fix and filesystem/logging work.
- [v0.6.0](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/integration/yw/docs/releases/yw-v0.6.0.md): virtual YC chips and update paths.

Build success and automated regression tests do not establish full runtime compatibility. Back up user data, and include version, game region, OS and redacted logs when reporting a problem.
