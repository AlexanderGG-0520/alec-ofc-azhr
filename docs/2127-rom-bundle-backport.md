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
