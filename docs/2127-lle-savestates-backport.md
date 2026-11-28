# LLE service savestate backport

Source: upstream [#2730](https://github.com/azahar-emu/azahar/pull/2730).

The fork already contains the kernel current-process/timer fix, versioned FS
program/product maps, HTTP lost-context handling and SOC lost-descriptor
restoration from earlier work. Preserve those implementations and the
existing Bundle identity/AM host resource restoration, Level256 hooks and
HOME fixes. Remove the blanket LLE service-module prohibition. Keep the
existing serialization layout, require the same active LLE module list and
CPU core count, reject LLE audio before shutdown, check reinitialization
results and reset serialization status even on exceptions. Fix lost SOC
blocking receive (negative descriptors are ignored by POSIX poll).
Disk and buffer paths retain Bundle identity checks; buffer path also
checks loader support and multiplayer restriction.

RPC: add upstream IDs 9/10 with exactly two u32 arguments (slot 0–10,
reserved zero), reply u32 1 for accepted, 0 for rejected. Acceptance is
not completion. Only new savestate requests are restricted to loopback;
existing remote RPC behavior is unchanged. Stop UDP reception, join RPC
worker before destroying the reply target and core resources, and recreate
RPC only after restore. The upstream AzaharRPC.py is absent at the fork's
current path, so provide a standalone local CLI, e.g.
`python3 dist/scripting/savestate_rpc.py save 1`.
Do not automatically retry requests after a timeout. Requests are handled
by the existing emulation-thread signal pipeline. Qt/Android error details
are escaped before rich-text display.

Limitations: HLE audio required, matching active module list/core count
required, no guarantee for arbitrary LLE services, live sockets/HTTP
requests are not restored, async requests may defer or prevent a state
operation, Artic Base and connected multiplayer load restrictions remain.
Restoration is not transactional after shutdown, and the legacy RPC memory
operations remain asynchronous. No new authentication for existing RPC
commands. Added packet validation regression; existing SOC serialization
test retained. Full native/Android builds and actual LLE, Level256,
HOME and RPC round trips remain unverified. AI-assisted integration.
