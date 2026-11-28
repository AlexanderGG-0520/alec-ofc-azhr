# Savestate recovery groundwork (2127)

Adapted from upstream [#2730](https://github.com/azahar-emu/azahar/pull/2730) (PabloMK7).

- Restore the current CPU's process and timing selection on load.
- Serialize FS process launch/media/product metadata with class version 1. Version 0 states have no such metadata.
- Invalidate restored host socket descriptors, preserve guest IDs, advance allocation IDs, and report invalid descriptors in Poll.
- HTTP context handles are tracked as lost on load (version 1); unavailable contexts return an IPC error rather than asserting. The fork's older HTTP request implementation is retained.
- Rescan AM's host-derived title/ticket lists after deserialization. ROM Bundle is not yet supported, so no bundle registration is added.
- Add a socket serialization regression test.

The existing LLE system-module savestate guard and the separate LLE audio guard remain in place intentionally. Before removing the former, verify representative system modules, HLE restore, HOME handoff, FS media type after restore, lost network handles/reconnect, old states, and AM scanning. Live network connections cannot be restored from a savestate. RPC input/save/load commands and newer HTTP transport changes are out of scope.
