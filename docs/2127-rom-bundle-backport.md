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


## Stage 3b — session-local dependency catalog

Introduce an isolated BundleCIAHandler. RegisterBundle takes the outer archive
path and a caller-supplied base application title ID. Only one visible main ROM,
optional metadata, and CIA/ZCIA members are allowed. The catalog accepts only
SDMC updates/DLC matching the base application's low title word; duplicate
titles, unrelated/system titles, invalid archives and updates without content
index zero are rejected. Registration builds a temporary map and publishes it
only on complete success; a failed registration leaves the catalog empty.
Lookup uses the actual content index from stage 3a and returns read-only handles.

This is not a live AM module or an entitlement/authorization check. The caller
must establish the base title ID from the selected ROM, validate authenticity
and access rights as required, and bind the catalog to the emulation session in
stage 3c. No guest-facing ticket API, installed title changes, persistent
registration, or boot behavior changes. Raw content must not be exposed to the
guest until those checks are in place. Stage 2 still rejects dependency bundles.
Synthetic policy/catalog tests added; full build, valid real archives, malformed
registration rollback, lifecycle/serialization and access-control tests pending.
AI-assisted implementation.


## Stage 3c-1 — verified update overlay during boot

Allow CIA/ZCIA names during main-ROM identification, but refuse dependency
bundles during AppLoader_NCCH::Load unless the catalog contains exactly one
matching update and content index zero. Existing installed update precedence is
retained. If the installed update cannot load, use the bundled content only
after verifying a non-personal ticket, TMD signatures and content record
hashes, ticket rights for index zero, and a streaming SHA-256 of the actual
content. The raw NCCH program ID and executable/exheader must be valid and
boot-time hardware capabilities must match the base application. Fail closed
instead of silently booting without the requested update. The existing
SelfNCCH/RomFS overlay consumes the selected update.

This intentionally excludes DLC, guest AM title/ticket listing, guest FS
content lookup and entitlement integration, installed content modification, and
preboot update dumping. Identification of a dependency bundle is not proof
it can boot. Strict signature/hash requirements may reject decrypted/repacked
CIAs whose original signed data was changed; no verification bypass is added.
The loader borrows the host file; it does not defend against concurrent host
file replacement or serialize a catalog. Real signed fixtures, actual boot,
kernel capability mismatch, installed precedence, archive lifetime/save-state,
and full build/test validation remain pending. AI-assisted implementation.


## Stage 3c-2a — selected update AM/FS read queries

Publish only the verified bundled update actually selected by the boot loader
after successful executable load. AM module owns the transient catalog and
serializes access with a separate mutex. Direct title-info requests can return
the selected TMD's version/type/main content size. NCCH archive read lookup
can open content zero for precisely that update on SDMC, reusing signature,
ticket rights and content digest verification. Existing installation and
deletion paths and title/ticket list scanning are unchanged. Clear on next
NCCH load and on AM state deserialization; no catalog persistence. Existing
already-open serialized file handles are not covered by this change.

DLC and additional update content remain unsupported. Guest entitlement and
list semantics must be addressed separately, especially the pre-existing
legacy missing-ticket rights fallback. No new rights are granted and no
bundled tickets are added to the installed ticket database. Direct query
fallback after savestate restore and repeated hashing performance need
testing; full build, real archive and service integration are unverified.
AI-assisted implementation.


## Stage 3c-2b — verified DLC read services

Permit the matching DLC alongside an optional update. Validate common ticket
and TMD signatures and record hashes before publication. AM direct DLC title
info, Find/ListDLCContentInfos, GetDLCContentInfoCount and both CheckContentRights
commands use the same per-title catalog, preserving real TMD indices. List
pagination uses the requested starting content index and maximum record count.
OWNED comes from the verified ticket; DOWNLOADED means present in the bundle
and not pending, not that its data hash has already been checked. The legacy
missing-ticket fallback is not used for selected bundled DLC. FS restricts
bundle DLC access to SDMC RomFS with matching NCCH program ID and data-only
content, and checks ticket rights and the full content SHA-256 before reading.
No fallback to installed content on a failed selected bundle read.

Existing installed title directories take precedence as a whole (including
the New3DS variant when enabled), even when incomplete. No persistent title,
ticket or install/delete APIs are changed; general title/ticket enumeration
and save-state catalog reconstruction are not implemented. Personalized
tickets, repacked CIAs that invalidate signatures/hashes and nonmatching
title variants remain unsupported. Host file mutation, repeated hash costs,
actual signed DLC fixtures, sparse list behavior on hardware and full
compile/service testing remain pending. AI-assisted implementation.


## Stage 3d-1 — host session restoration

System::Shutdown(true) retains the AppLoader but destroys AM and other
services. Retain the selected verified dependency catalog and exact boot
title IDs in AppLoader_NCCH; normal shutdown destroys the loader. Add a
default no-op AppLoader::RestoreHostResources hook, invoked after service and
kernel deserialization, before AM scans and guest execution. The NCCH
implementation clears the new AM catalog, checks the retained base/title
relationship, reopens and hashes the exact bundled update, revalidates DLC
metadata, and republishes the original selection. Failure throws through
the existing savestate load error path. No guest serialization format change,
no persistent tickets, and no change to existing LLE restrictions.

This restores the host catalog for the currently booted loader, not an
identity recorded in the savestate. Cross-bundle states with the same title
ID, host file mutation/replacement, already serialized file handles, changes
to installed DLC precedence, hash caching and real save/load testing remain
unresolved. DLC payload hashes are still checked on open rather than at
restore. A failed restore can leave a partially deserialized system under
the existing error handling; this does not implement transactional savestate
loading. Synthetic selection tests added, not executed. AI-assisted changes.


## Stage 3d-2 — query-only title enumeration and update consistency

GetNumPrograms and GetProgramList now use the same snapshot helper. Keep
the installed scan list unchanged, then append only the selected SDMC
update with verified metadata/rights and selected DLC with at least one
owned present content. Preserve installed ordering, suppress duplicate
IDs, and cap list writes by actual mapped-buffer capacity. No changes to
ticket enumeration, persistent installation/deletion or remote Artic
queries. Bundle update rights queries now explicitly deny unsupported
indices instead of applying the legacy missing-ticket fallback. Product
code reads use the selected verified update rather than an installed
fallback. FS refuses nonzero indices for the selected update rather than
mixing content from another installed version.

Enumeration represents a metadata/rights snapshot, not verification of
every payload or a stable transaction across separate IPC calls. Extra
update content remains unsupported. Existing installed-only AM semantics,
DLC precedence and savestate limitations remain. Real IPC and archive
fixtures and full builds still require validation. AI-assisted changes.


## Stage 4a — Qt discovery and format display

Expose actual TAR-backed container type through AppLoader::IsFileBundle and
the shared format-label helper. Preserve ordinary and Z3DS labels; display
NCSD (Bundle) or NCCH (Bundle) regardless of member compression. Require a
TAR-backed loader for .bcci/.bcxi, not just a matching raw ROM header.
Reject whole-bundle compression/decompression. Add both extensions to the
Qt game list and shared open dialog; use the same case-insensitive list
for drag/drop while retaining legacy .bin. Display the format in the
game list and per-title settings, and update unsupported-format help
without advertising .bcia installation.

Preserve existing SMDH/installed-update icon selection; do not load or
hash bundled updates while scanning the library. A displayed bundle is
not proof that dependencies have passed boot verification. Android, file
associations, creation/extraction, preboot bundled-update metadata, real
Qt UI tests and full builds remain pending. Synthetic format-label tests
added, not executed. AI-assisted changes.


## Stage 4b-1 — bounded TAR creation and extraction

Add common local-filesystem CreateTarArchive and ExtractTarArchive operations.
Generate regular USTAR headers with octal fields, positive base-256 for large
members, checksums, block padding and two end blocks. Copy in bounded chunks
with optional progress/cancellation; validate member count and total offsets.
Extract only the already validated visible regular members into a new directory.
Exclusive output creation prevents overwriting existing files; case-folded
portable ASCII names reject aliases, Windows device names, unsafe characters,
hidden names and trailing dots/spaces. Original host filenames may be Unicode;
callers choose explicit portable member names. Cleanup attempts to remove only
outputs created by the operation, not recursively delete an existing directory.

This is generic TAR I/O, not yet a ROM/CIA format or signature validator.
No .bcia install routing, GUI, Android SAF or libretro VFS integration in this
stage. Assumes the selected parent directory is controlled by the user, not
an adversarial local process renaming/replacing files concurrently. Output is
not atomically published and cleanup can fail due to host I/O errors. Tests
cover header round-trip, large sizes, portable names, file round-trip,
no-overwrite and cancellation cleanup; execution and full platform builds
are pending. AI-assisted changes.


## Stage 4b-2 — CIA installation bundles

Recognize .bcia as an install-only extension and route InstallCIA and
CheckCIAToInstall to bounded TAR member preflight. Qt install picker and
drag/drop accept .bcia; whole-bundle compression and boot loading reject it.
Validate the complete archive structure, portable names, CIA/ZCIA layout,
title category/media, duplicate titles, full contiguous content indices,
and unencrypted NCCH headers before installing. Stream each decompressed
CIA through the existing CIAFile writer with signature checking explicitly
enabled but decryption authorization disabled. Install base titles before
updates and DLC, report aggregate uncompressed progress and stop on error.
Normal CIA/ZCIA install policy is unchanged.

This conservative first implementation supports common-ticket SDMC titles
only. Partial/sparse DLC, personalized tickets, encrypted or repacked
signature-invalid inputs, and system titles are rejected. Preflight is
structural, not an all-members cryptographic preflight; the writer verifies
certificates, ticket/TMD signatures and content/NCCH hashes/signatures
during installation. Installation is sequential, not transactional: earlier
successful titles remain after failure, and existing CIAFile cleanup behavior
applies to a failed member. No protection from concurrent host-file mutation,
Android picker work, or GUI creation/extraction yet. Shape tests added;
signed fixtures and full builds/install tests pending. AI-assisted changes.


## Stage 4b-3 — Qt create/extract tools

Add Tools > Create ROM Bundle and Extract ROM Bundle. Select one executable
ROM with optional CIA dependencies, or CIA/ZCIA files only. Infer .bcci,
.bcxi or .bcia from the member shape and enforce the matching output suffix.
Generate portable member names (game.* and content-N.*), preserving input
bytes and compressed members. Validate bounded CIA layout, duplicate/title
relationships, ROM type/executable status and conservative BCIA install
structure before writing. No signatures are bypassed: creation is structural
validation, while authorization remains the responsibility of boot/install.
Extraction verifies the archive member shape and suffix, then extracts to a
new <bundle-name>-extracted directory under the chosen parent. Neither
operation overwrites existing files. A modal, cancellable progress dialog
uses a worker with value captures and atomics; wait for the worker before
leaving the operation and refuse window close/boot/install while active.

Creation/extraction are desktop Qt only; no Android SAF, metadata generation,
dependency signature preview, compression conversion, or transactional
installation. Validation cannot guarantee boot/install success and assumes
sources are not concurrently modified. Source validation may take time
between cancellation checks; existing unrelated background compression jobs
are not globally coordinated. Classifier regression tests added; full
compile, Qt manual workflow and signed fixture tests pending. AI-assisted.


## Stage 4c-1 — installation safety audit

A CIAFile abort can remove its target content directory, and Close() returns
true even for incomplete/aborted installs. BCIA now refuses existing content
directories or identical ticket paths before any title writes, checks again
before each member, and explicitly checks completion and TIK/TMD/APP results.
The ordinary CIA installation behavior is unchanged. All BCIA members now
receive cryptographic preflight (trusted certificate import, ticket and TMD
signatures, NCCH signature and full content SHA-256) before the first title
write; the existing writer still independently performs its verification.
Certificate import can populate the certificate store during preflight.
CheckCIAToInstall retains structural-only behavior.

Also clear stale CIAContainer state on a failed bounded member reload and
avoid a zero-total Qt progress division. BCIA replacement/reinstallation is
intentionally rejected until a transactional staging scheme is available.
New-title installation is still sequential and I/O failures can leave earlier
titles or tickets; this is not a transactional install. Host mutation/races
and certificate-store rollback are not covered. This is the first audit
increment, not a complete upstream compatibility audit. Full builds and
signed fixtures remain unverified. AI-assisted changes.


## Stage 4c-2a — routing and DLC identity audit

Per https://www.3dbrew.org/wiki/Title_list/DLC the DLC low byte is a group
index, not the application's variation. Compare remaining low-word identity
for DLC, keep exact matching for updates. Map CTR DLC to SDMC regardless
of group bit 1. Reject multiple DLC groups explicitly. Select installed vs
bundled DLC at boot, not on each query; retained bundled selection remains
the same on restore. Separate source identity from metadata checks to avoid
fallback on verification failure. Reverify selected update rights for
metadata queries. Bound NCCHFile reads at EOF and terminate and validate
guest ExeFS names before host mod lookup.

Multiple DLC groups, installed-source disappearance, cross-bundle state
identity, host mutation, compressed wrapper bounds and signed NCCH mod
override policy remain unresolved. Ordinary DLC media mapping changes too.
Regression tests added, not executed. AI-assisted changes.


## Stage 4c-2b — Z3DS bounds and CST bundle identity

Validate Z3DS header/metadata/compressed extent before allocation or decoder
initialization, cap metadata at 1 MiB, bound compressed callbacks and
uncompressed reads, guard signed seek arithmetic and repeated close. Limit
NCCH wrapper nesting and reject repeated compression. These checks also
apply to ordinary Z3DS files.

Bind bundle savestates to SHA-256 of the exact outer path, selected update/DLC
IDs and complete TAR bytes. Capture at boot, rehash before save/load and
during host resource restoration. Reserve 36 bytes of the existing 256-byte
CST header for a marker and digest; keep serialization payload unchanged.
Reject unmarked old bundle states, marked states on ordinary ROMs, changed
or relocated bundles and sessions selecting an external installed update or
a competing installed DLC group. Ordinary unmarked CST behavior unchanged.
Check file length before allocating the load buffer.

Full archive hashing adds boot/save/load latency; no cached shortcut.
This is not a transactional or authenticated state format, and cannot prevent
concurrent host replacement during reads, changes to unrelated installed
content or mods, or legacy binaries ignoring the marker. Decoder seek-table
allocation bounds beyond the wrapper extent remain to audit. Tests added,
not executed; full build and real signed/seekable fixtures pending. AI-assisted.


## Stage 4c-3 — regression gate and final bounded-I/O fixes

Existing TAR/CIA/AM regression sources are registered with the tests target.
Add a dedicated CTest test named rom-bundle-regression selecting Catch2 [tar].
Windows runs it as a mandatory check before the legacy non-blocking full
CTest pass; Linux already runs CTest as a blocking step.

Add generated compressed TAR member roundtrip/EOF/copy tests, a malformed
NCSD partition test and relative-seek overflow tests. Fix signed overflow
in SubIOFile::Seek, NCSD partition offset/size multiplication and nested
NCSD rejection, and Z3DS writer finalization/duplicate close handling.
No copyrighted ROM fixture is required by these tests.

This is a regression gate, not a completed runtime verification. Existing
CI jobs were queued at review time. No full local checkout/build was
available in the editing environment. Real signed CIA/DLC installation,
state restoration, GUI workflows, Android and platform regressions still
need successful builds and tests. Multiple DLC groups, external-state
identity, transactional BCIA replacement and hostile concurrent host edits
remain unsupported. AI-assisted changes.
