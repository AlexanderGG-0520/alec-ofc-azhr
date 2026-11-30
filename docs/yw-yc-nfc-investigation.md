# YC chip compatibility investigation (phase 1)

This change adds diagnostics, not YC chip emulation. No medal, aura, or reward is
generated; the NFC device state machine, command replies, save format, and amiibo
validation remain unchanged.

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

The documented raw tag command `nfc:u 0x00200102` (SendTagCommand) currently has
no handler. Do not assume it is called by YWB2 until a trace confirms it.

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
