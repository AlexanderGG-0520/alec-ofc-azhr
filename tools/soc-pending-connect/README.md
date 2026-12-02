# Pending connect reproduction

Based on the diagnostic trace from f83eb29: three attempts on TCP port 25600 returned guest -26 (host 10035), read SO_ERROR=0, restored blocking mode, requested 82 bytes and got -56 (ENOTCONN). There was no logged intervening Poll. The test does not contact Level256 or use its protocol or credentials.

Two sequences, alternating five times on fresh sockets:
- early: nonblocking connect -> SO_ERROR once -> restore blocking -> send 82 synthetic bytes.
- wait: same, but wait for writability or exception before SO_ERROR and send. Echo verifies successful communication.
A zero SO_ERROR is not a proof of completed TCP connect. A successful control and observed timing separation are required before interpreting delayed results. The Linux CI uses a fresh network namespace and delays loopback packets by 250 ms (not just application responses). The Windows native CI is a baseline only, with no artificial handshake latency. Early failures are measurements, not a portable pass/fail contract. No changes to production SOC.

For an actual Windows/Azahar/physical 3DS comparison, use a trusted **dedicated test VM** with a network interface on an accessible test LAN. From its VM console (not SSH through the interface being shaped), apply a reversible netem delay to the dedicated interface only; do not replace qdiscs on a production or management interface. Start `python3 probe.py --serve --bind VM_TEST_IPV4 --port 25601`. Restrict inbound access to the test client. Use the VM test IP, not a public endpoint. On Windows, run `py -3 probe.py --address VM_TEST_IPV4 --port 25601 --min-delay-ms 100`. Optionally add `--require-reproduction` when specifically verifying that all early attempts return ENOTCONN.

Build the guest with devkitPro or use CI artifact. Put a line `VM_TEST_IPV4 25601` into `soc-pending.cfg` at the emulated or physical SD root. Launch the 3DSX with plugins and cheats disabled. Collect `soc-pending.log`; compare both modes and their timing on Windows Azahar, Linux Azahar and physical 3DS. A blocking send can stall on an unresponsive network: use only the controlled responsive test endpoint and stop the test if it does not finish. The guest records errno using libctru rather than raw Winsock codes. CI builds the guest; it does not execute the guest against a delayed remote peer.
