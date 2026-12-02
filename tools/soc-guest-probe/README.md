# SOC guest connection probe

This diagnostic branch is based on yw-v0.6.1 (c21d8f4). Production SOC code is unchanged.

Host baseline: run 46915738258, 20 refused and 20 recovery cases per OS. Linux: connect 115, poll 0x118/0x100, SO_ERROR 111/0. Windows: connect 10035, poll 0x13/0x10, SO_ERROR 10061/0. Both recovered and exchanged bytes in every recovery case.

The guest test exercises real libctru socket calls through Azahar SOC IPC (or a physical 3DS), rather than replacing the SOC service with a Python model. It logs return values, errno, poll flags, and SO_ERROR without inspecting network payloads or using Level256 credentials.

1. Build with devkitPro 3ds-dev: `make -C tools/soc-guest-probe` (or use the CI artifact).
2. On the Azahar host, run `python tools/soc-guest-probe/server.py`. Keep it running.
3. Copy the generated soc-probe.cfg into the emulated SD root. Launch soc-guest-probe.3dsx; disable cheats and plugin loading for this test.
4. Collect sdmc:/soc-guest-probe.log. Repeat with Windows and Linux using the same Azahar revision. For physical 3DS, run the server on a trusted LAN with --bind <host LAN IPv4> --guest-address <host LAN IPv4>, allowing only the required local inbound traffic.
5. Compare refused and successful cases, including the sign and value of SO_ERROR. Do not change the production translation until the real 3DS reference behavior is established.

Limitations: the host baseline does not execute SOC IPC. The guest test covers TCP refusal and echo only, not the Level256 protocol, server authentication, or real outage. The closed bound port is intentionally not listening; firewall behavior can affect its observed result. CI compiles the guest only; actual guest execution remains a separate test.
