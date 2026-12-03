# YW release CI efficiency

Baseline: dry-run 46992988110 (v0.6.2). Windows and both Linux targets had 0% ccache hits. macOS had 184 cacheable calls per architecture despite compiling the application. Android was at 99.96% of its 750 MB cache bound, with two ABIs compiled; Arch had 16.45% hits. The existing successful v0.6.2 payload and Arch package must not be rebuilt or retagged because of these CI-only changes.

Changes:
- Linux: extend the existing same-repository, successful release-push-only cross-branch cache lookup and export to both AppImage variants. First build with the new artifact names is cold unless local cache exists. The helper has a Python standard-library REST fallback when gh is absent in a build image.
- Windows: fingerprint actual installed MSYS2 packages and compiler content before cache restoration; prefer matching toolchain keys. Existing cross-release artifacts remain a safe fallback because ccache still validates compiler content and includes. This does not pin MSYS2 packages, nor guarantee hits after updates.
- macOS: initialize CMake C/C++ compiler launcher variables through the environment; no optimization flags or architecture changes.
- Android: separate Gradle dependency and native compiler caches; increase native capacity to 2 GB. Both ABIs and release signing remain intact.
- Arch/Linux/macOS/Windows: 1.5 GB per compiler cache. Release cache artifact retention increases to 30 days; actual storage and eviction depend on the repository quota. Do not cache signing secrets.
- Precompressed release artifacts use upload compression level 0. Preserve checksums, verification, and no-rebuild publication.
- Narrow CI-only PRs use a lightweight policy workflow rather than the entire upstream build matrix. Integration pushes changing only this exact allowlist skip Android; unknown/missing history or any other path still builds. Source changes and release branch pushes retain native validation. If branch protection requires a skipped matrix check, adjust required checks only after review.
- No runtime speedup claim until measured on subsequent full builds. Existing diagnostic branch remains separate. The release LTO flags, tests, signing and verified publication workflow are unchanged. No v0.6.2 publish marker is created by this PR.
