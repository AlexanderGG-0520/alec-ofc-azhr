# 2127 backport release validation

Do not publish a release or create a release tag until the selected
integration/yw commit has a successful build and regression report.
A merged PR is not evidence of a successful build.

## v0.5.0 prerelease policy (2026-11-28)

The maintainer elected to waive manual game/device verification for this
prerelease and collect runtime regressions through GitHub Issues. The
manual checks below remain recommended follow-up, not publication gates.
The maintainer's Linux Release build on PR #46 (a2d13b098) succeeded:
241 passed, 5 skipped, zero failed, 246 CTest entries. The separate build
log was not supplied, so absence of warnings is unconfirmed.

Required for publication: successful distribution build and artifact
validation through the existing release workflow, including Android
release signing, checksums and release notes. Preserve prerelease status
and disclose untested runtime behavior. Other CI results must not be
reported as passing without evidence.

## Original release gates / follow-up checklist

- Successful CI on the exact candidate SHA: Linux x86_64 and ARM64,
  native Windows and MXE, macOS, Android, source package and other enabled
  distribution jobs. Native CTest must pass, including ROM bundle, MSAA,
  FastInterp (when compiled in), RPC and existing compatibility tests.
- Test clean install and existing-user upgrade without overwriting save
  data. Verify Windows installer/portable, Linux distribution artifacts,
  macOS/Android artifacts and Android signing compatibility as applicable.
- On legally obtained local fixtures: boot YW1/YW2/YWB with default
  settings, reproduce HOME transitions and StreetPass, Level256 account
  registration/online and 3GX v3, and preserve existing user data.
- Exercise BCCI/BCXI boot with matching update/DLC, compressed members,
  BCIA install of new titles and failure handling, GUI create/extract,
  and CST save/load identity checks. Test ordinary CIA/ROM workflows too.
- Compare Dynarmic with opt-in FastInterp, including plugin and SVC
  behavior; test default single-sample OpenGL/Vulkan, experimental MSAA,
  unsupported GPU fallback. Test HLE and same-configuration LLE service
  savestates, including RPC and expected network disconnection.
- Review upstream 2127.0.1 residual differences, document intentional
  fork divergence and unported fixes. Do not call the fork equivalent
  to the upstream release simply because the feature roadmap is complete.
- After validation, select a release version, prepare changelog, build
  signed/reproducible distribution assets from the release SHA, verify
  checksums and upload assets. Prefer prerelease if experimental features
  remain insufficiently tested; never mark a broken build stable.

## Current assessment

PRs #40–43 were merged, but their PR build workflows were queued at review.
No full local checkout/build or real-game/GPU test was available. Static
audit fixed a broken Windows script quote, made its full CTest pass required,
guarded NCCH wrapper probing, bounded CST header strings/slots and checked
RPC write payload lengths and process-list arithmetic. Additional named
CTest checks select MSAA and savestate RPC cases. This is not a completed
runtime validation or release authorization. AI-assisted changes.
