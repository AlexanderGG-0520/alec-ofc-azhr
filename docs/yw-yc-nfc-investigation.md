# YC chip compatibility investigation (phase 1)

This change adds diagnostics, raw NFC (mode 3) lifecycle support, and raw scan
state handling with an opt-in diagnostic tag, not YC chip emulation. No medal, aura, or reward is generated. Amiibo validation
and save formats remain unchanged.

## Collecting a trace

1. Build this branch in Release or Debug. Set the Azahar log filter to
   `*:Info Service.NFC:Debug` (Debug is available in release builds; Trace is not).
2. Back up the save and boot Yo-kai Watch Busters 2 (Sword or Magnum).
3. Open the medal scanning / T Yoki release screen and wait for the prompt.
   Cancel and repeat once. If testing with an existing amiibo file, record that
   separately; do not treat it as a YC chip.
4. Close the game and extract the relevant lines from the active user directory:

   ```sh
   rg -n 'NFC-IPC|Service\.NFC|unknown / unimplemented.*nfc:' /path/to/user/log/azahar_log.txt
   ```

   Replace the path with the actual Azahar log location. Include game version,
   region, frontend, and exact in-game screen; redact identifying data from
   existing generic service logs before sharing.

## Interpreting the trace

- `request`: port, command ID, raw IPC header, word counts and handler availability.
- `response`: response header and first normal word (NFC result code).
- `unimplemented`: the generic service fallback is invoked. Its synthetic success
  is not evidence of a successful tag transaction.
- `tag_state` / `communication_state`: state values and communication mode.
- The new trace does not dump UID, buffer contents, credentials or raw tag data.

The documented raw tag command `nfc:u 0x00200102` (SendTagCommand) now has a
diagnostic handler that logs sizes and returns an error; no raw data backend exists. Do not assume it is called by YWB2 until a trace confirms it.

References: [3dbrew NFC services](https://www.3dbrew.org/wiki/NFC_Services),
[SendTagCommand](https://www.3dbrew.org/wiki/NFC:SendTagCommand).

## Validation checklist

- [ ] Release and Debug builds succeed.
- [ ] With Service.NFC at Info, no new debug trace lines appear.
- [ ] With Service.NFC at Debug, YWB2 scanning and cancellation show the expected
  requests, replies and states (or establish that another service is used).
- [ ] Missing NFC handlers are explicitly marked unimplemented, not successful.
- [ ] Existing amiibo detection, mount, read/write and removal still work.
- [ ] No new diagnostics appear for non-NFC services.

## Follow-up

Use the observed command sequence and a lawful reference tag dump/real-device
capture to identify the actual YC chip format and protocol. Add a separate
generic tag backend with validated file sizes, bounded page operations, explicit
insertion/removal, and proper errors. Preserve amiibo validation and regression
test both paths. Do not guess game-specific flags, NFC replies or aura IDs.

## Phase 2: initial mode 3 lifecycle

The YWB2 Magnum trace confirms Initialize(3), followed by GetActivateEvent and
GetDeactivateEvent failures (0xC8A17600), Disconnect, Connect, an idle adapter
status, GetConnectResult and Finalize(3). Mode 3 is documented as raw NFC mode
([3dbrew Initialize](https://www.3dbrew.org/wiki/NFC:Initialize)).

The branch now initializes and finalizes the existing NFC device for mode 3,
returns its real event handles, and uses its adapter state for connect/disconnect
and status. An already idle disconnect is accepted because YWB2 issues it before
Connect. The raw path rejects amiibo file insertion. No raw tag scanning or raw
command implementation has been added in this phase.

Rebuild, repeat the same in-game test, and check that event replies succeed
with handle descriptors and communication_state=2 after Connect. Record the next
command (especially 0x001F or 0x0020 if present). Repeat cancel/reopen to check
state cleanup. The exact real-hardware behavior and runtime results remain
unverified; do not infer successful tag reads from synthetic stub responses.

## Phase 3: raw scan and diagnostic tag

The maintainer's second YWB2 trace confirms successful event replies, adapter
state 2, and StartOtherTagScanning (0x001F0080) with arguments 0 and 0xffffffff.
The game subsequently polls communication status. Phase 3 implements raw scan
state transitions without reloading amiibo data. The second scan argument is
not interpreted because its semantics are unknown.

First test normally: `raw_scan_state=2` should appear. Then restart Azahar with
`AZAHAR_NFC_TEST_TAG=1` in the environment and repeat. The diagnostic fixture
sets tag state 3 and signals the activation event. It does not have a UID or
contents and does not simulate successful tag reads. SendTagCommand logs its
input/output sizes and timeout and returns an error rather than synthetic
success. Raw GetTagInfo also returns an unsupported error. Capture the next
command and repeat cancellation/reopening. No environment variable is needed
for normal amiibo use. Phase 3 has not been compiled or runtime-tested here.

## Phase 4: diagnostic tag metadata

The third YWB2 trace confirms 0x001F succeeds, the diagnostic fixture signals
activation, and the game calls GetTagInfo (0x0011). The unsupported result
0xC8A1760A blocks progress. The amiibo removal timer also fires three seconds
later. Phase 4 supplies a synthetic seven-byte UID and Type A/Type 2 metadata
for the detected raw fixture (both tag-info variants), returns invalid-state
without a detected tag, and avoids applying the amiibo removal timer to raw
metadata reads. The UID and protocol choice are diagnostic assumptions, not a
verified YC chip dump. No tag pages or medal rewards are fabricated.

Run with `AZAHAR_NFC_TEST_TAG=1` again. Expect `diagnostic raw tag info
uid_length=7 type=2` and result zero for GetTagInfo. Capture any following raw
command opcode, lengths and timeout. SendTagCommand still fails deliberately
with zero transferred bytes. Opcode logging excludes raw payloads. Verify
cancel/reopen and no-fixture scans; retain amiibo regression checks.

IPC layout cross-check: [libctru NFC implementation](https://github.com/devkitPro/libctru/blob/master/libctru/source/services/nfc.c).
Phase 4 compile/runtime checks remain outstanding.

## Phase 5: bounded FAST_READ of blank diagnostic memory

The fourth YWB2 trace confirms GetTagInfo succeeds and SendTagCommand receives
three input bytes, 180 bytes of output capacity, and opcode 0x3A (FAST_READ).
The NTAG213 geometry (45 four-byte pages) fits the output capacity, but the
actual page range and physical chip type are not established yet.

The opt-in fixture now exposes a blank 180-byte read-only image with a UID
consistent with GetTagInfo, UID check bytes, an empty TLV area and a capability
container. FAST_READ accepts exactly three bytes, validates inclusive page
bounds and output capacity, and returns the actual length via static buffer 0.
All other opcodes remain unsupported; no medal data or aura is fabricated.
This is a diagnostic memory image, not a complete NTAG213 implementation.

Rebuild and repeat with `AZAHAR_NFC_TEST_TAG=1`. Capture `fast_read first=`,
`fast_read fixture_bytes=`, and subsequent IPC calls or the in-game error.
Check full and partial reads, reversed/out-of-range pages, insufficient output
capacity, unsupported opcodes, and no-fixture state. Compile/runtime verification
of phase 5 remains outstanding. Reference: [NXP NTAG21x data sheet](https://www.nxp.com/docs/en/data-sheet/NTAG213_215_216.pdf).

## Phase 6: read-only raw tag image import

The fifth YWB2 trace confirms two successful FAST_READ replies for pages 0x00
through 0x05 (24 bytes); the game finalizes and restarts scanning afterward.
The trace alone cannot distinguish game-side data rejection from other reasons
for retrying. A valid reference medal is required before interpreting the data.

Set `AZAHAR_NFC_RAW_TAG_FILE` to the absolute path of a raw 180-byte binary dump
of a tag you own (pages 0x00–0x2C, four bytes each, in order). This is not a
Flipper text file, NDEF-only export, amiibo dump or decrypted payload. The file
is opened read-only; size and both UID BCC bytes are validated. GetTagInfo and
FAST_READ use the same immutable image for the process lifetime. Restart the
emulator to change the image. A nonempty file path takes priority over
`AZAHAR_NFC_TEST_TAG=1`; invalid input does not fall back to the blank fixture.
With neither option set, no raw tag is inserted. Do not restore savestates
captured during raw scanning under a different image/configuration.

Example: `AZAHAR_NFC_RAW_TAG_FILE=/absolute/path/medal.bin azahar`.
Observe `raw tag image loaded bytes=180 read_only=true`, `raw tag info ...
source=file`, and `fast_read bytes=24 source=file`. Capture any subsequent raw
opcode and exact in-game message. No UID or tag contents are logged by the new
trace. The source file is never modified. Password authentication, writes,
medal-specific format and aura handling are not implemented. The imported dump
path and new code have not been runtime-tested; phase 5's partial read response
is confirmed only by the maintainer's log.

## Phase 7: guest call-site tracing without a physical medal

When no reference medal dump is available, retain the blank fixture and trace
where the guest issues GetTagInfo and SendTagCommand. The SVC layer logs
`[NFC-GUEST]` at Debug level with guest title ID, thread ID, PC, LR and SP,
without reading guest stack contents or logging tag data. Use these addresses
with the exact running game version's decrypted executable and ExHeader in
an ARM disassembler; the PC/LR can be inside an SDK wrapper, so follow callers
or use a debugger to establish where the 24-byte response is validated.

Run again with `AZAHAR_NFC_TEST_TAG=1` and `*:Info Service.NFC:Debug`.
Collect `rg -n 'NFC-GUEST|fast_read|raw_command' azahar_log.txt` and the precise
on-screen message. This is a diagnostic change only; no game validation is
patched and no aura ID is assumed. Build and runtime checks remain pending.

## Phase 7 follow-up: guest call-site trace in service dispatcher

The maintainer's complete shutdown log confirms four successful FAST_READ calls
with the blank fixture, normal process cleanup, and no NFC-GUEST entries. The
previous SVC port-name predicate may not match these sessions; the exact reason
is not yet established. Move guest tracing to the confirmed ServiceFrameworkBase
NFC dispatch path and remove the previous SVC trace. Verify that the client
thread is the running thread before sampling live CPU registers. If it is not,
log `live context unavailable` rather than attributing another thread's PC/LR/SP
to the request. No NFC replies are changed. Rebuild and repeat the existing
fixture test, collecting `rg -n 'NFC-GUEST|fast_read|raw_command' azahar_log.txt`.
Compile/runtime validation of this follow-up remains pending.
