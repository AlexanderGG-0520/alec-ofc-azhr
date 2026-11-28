# 3GX v3 backport

Upstream: [Azahar #2833](https://github.com/azahar-emu/azahar/pull/2833), PabloMK7.

- Disk headers: accept v2 (0x94 bytes) and v3 (0x9C known bytes), check declared length against the snapshot and reject incomplete extension fields. V2 reserved bytes remain ignored. Future extensions of v3 can be skipped.
- Guest header: retain 0x100 bytes, config at 0x80, put the built-in FS handle at 0x30. Advertise plg:ldr 1.0.3. HOME notification and reply timeout are left unused, as upstream.
- Unlike upstream reopening the SDMC path, the fork exposes only the built-in range copied from the same immutable file snapshot used for signature verification. Reuse the existing serialized in-memory IVFC backend. No relaxation of Level256 signature, title, opt-in, owner or capability restrictions.
- Validate executable allocation size in 64 bits before narrowing. Close a created built-in handle if guest memory allocation fails. Clear parser state before fallback candidates. Clamp subfile reads and preserve the subfile range and read-only semantics in linked sessions.

## Validation

Run existing plugin and Level256 signature/capability tests, the new header and snapshot read tests, and the full build. Test v2 Level256 on supported titles (registration and online room), signed/unsigned v3, v3 with and without embedded data, read/seek/EOF/write rejection, malformed header/range, fallback between plugins, repeated title launches, save-state behavior, and memory/handle exhaustion. A v3 format alone does not grant Level256 authorization. No claim of runtime verification until these checks pass.
