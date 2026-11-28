# ROM Bundle backport — stage 1

References: upstream [#2369](https://github.com/azahar-emu/azahar/pull/2369),
[#2673](https://github.com/azahar-emu/azahar/pull/2673) and
[#2679](https://github.com/azahar-emu/azahar/pull/2679).

Stage 1 introduces the read-only TAR index and member abstraction, retaining
upstream's TarArchive/TarIOFile API shape. This fork uses a small bounded header
reader rather than introducing microtar at this stage: it validates unsigned
octal/positive GNU base-256 sizes, checks checksums and full padded member ranges,
requires a two-block end marker, caps total headers and regular members, and
rejects duplicate names, non-flat paths, links, and extended record types.
Hidden flat regular files and zero-size directory records are ignored.
PAX/long-name/sparse records are unsupported deliberately. Only ordinary flat
uncompressed TAR bundles are in scope. No extraction or host file creation.

Keep SubIOFile range checks from the upstream fix, preserve TarIOFile identity
through OpenCopy, disallow writes and resizing, and serialize SubIOFile's
fragment fields rather than skipping them. No loader/AM/frontend changes:
.bcci/.bcxi/.bcia files are not yet usable. The compressed CIA member fix
(#2679) must be included when AM registration is implemented. Existing CIA
signature verification, authorization and Level256 code remain untouched.

Added synthetic header/index regression tests. Full build, IOFile integration
and serialization roundtrip, actual GodMode9 bundles, large files, compressed
members and platform-specific tests remain pending. AI-assisted implementation.


## Stage 2 — standalone ROM loader

NCCHContainer now opens a single flat CCI/3DS or CXI/APP member (including ZCCI/ZCXI) through the bounded TAR reader, reusing the existing NCCH/NCSD loading path. The inner magic must agree with the member extension; the existing raw/crypto/Z3DS path takes precedence. No recursive TAR opening or extraction. The outer filename remains the backing path. The legacy whole-file compression API rejects bundled ROMs.

Only a single ROM and optional `metadata` member are accepted at this stage. Metadata is not interpreted or trusted. Other visible members (including CIA/ZCIA dependencies) and ambiguous ROM selection are rejected until AM integration; this intentionally avoids booting a base title without its bundled update. Recognize .bcci/.bcxi extensions without extension-only fallback for invalid bundles. .bcia, bundled title registration, front-end filters/labels, creation, extraction and updated icon/title selection are deferred. This is narrower than upstream #2369.

Synthetic selection cases added. Full build, actual Z3DS/TAR reader and loader integration, save-state roundtrip, encrypted input regression, installed update overlay, and Android/desktop boot tests remain pending. AI-assisted implementation.


## Stage 3a — bounded CIA/ZCIA member reader

This preparatory AM stage adds a separate read-only CIA member API, not live
registration. It checks the complete section layout and allocation limits,
unwraps a bounded ZCIA with the expected CIA magic (upstream #2679), rejects
encrypted CIA contents and mismatched ticket/TMD title IDs, and maps present
TMD chunks by actual content index with checked offsets. Duplicate/out-of-order
indices, unmatched bitmap entries and inconsistent content lengths fail closed.
No installation, rights grant, ticket persistence or signature-policy changes.
The stage 2 restriction on dependencies remains until AM and FS consumers are
connected. A successful parse is not proof of authenticity or authorization.
Existing Z3DS decoder and ticket parser remain dependencies; their full
malformed-input audit, actual CIA/ZCIA fixtures, read-only nested IO/serialization,
signature and permission checks, and build/test execution remain pending.
AI-assisted implementation.
