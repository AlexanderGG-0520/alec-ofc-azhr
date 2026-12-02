# Follow-up: residual errors after Windows SOC fix

The maintainer confirmed the Level256 connection works on the candidate. The follow-up keeps that fix unchanged.

The 2026-12-03 runtime log contains 16 delay-generator initialization errors (15 archive opens, one file read). SaveDataArchive and several other archive types do not assign a generator at construction, while NANDArchive explicitly passes null to DiskFile. The previous getters allocate DefaultDelayGenerator on first use. This patch initializes the existing default at construction, preserves non-null explicit models, and normalizes null from older savestates on load without adding serialized fields. It deliberately preserves the previous fallback timing values rather than making an unvalidated device-specific timing change. The unexpected-null error and defensive fallback remain in the getters.

Follow-up scope: the 0xA0 invalid-handle and associated unmapped writes, unsupported 0xA1/ControlProcess operations, GetSystemInfo variants, and HTTP root certificate chain commands require ABI/permission analysis before changes. File-not-found and already-exists responses are not automatically emulator bugs. Do not suppress errors or grant plugin capabilities merely to make logs quiet.

CI must pass both existing tests and the delayed SOC integration test. The fast diagnostic profile reuses the cache saved by run 46980031734; a first follow-up touching common headers can still invalidate many objects. Runtime verification of these filesystem changes is outstanding.
