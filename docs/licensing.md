# Licensing policy

Starting with this migration, the combined program on the main development branch
is distributed under the GNU General Public License, version 3 or (at your option)
any later version (GPL-3.0-or-later). The upstream license transition is documented
in [Azahar PR #2626](https://github.com/azahar-emu/azahar/pull/2626) and
[PR #2635](https://github.com/azahar-emu/azahar/pull/2635).

- `LICENSE` contains the upstream GPLv3 text and notices.
- `license.txt` is the original, unmodified GPLv2 text and icon notices. Existing
  GPLv2-or-later source notices continue to refer to this file. Choosing GPLv3
  for the combined distribution does not revoke previously granted permissions.
- The two root filenames differ by more than case, so checkout and packaging
  work on case-insensitive file systems. Upstream uses `LICENSE.txt`; when
  importing its GPLv3+ headers, point them to this repository's `LICENSE`.
- New project-owned source files use the GPLv3-or-later header checked by
  `.ci/license-header.rb`. Updated project-owned files should follow that
  template where authorized; retain existing copyright notices and any distinct
  third-party notices. Do not replace GPLv2-only or other third-party licenses.
- Submodules and separately licensed assets keep their own license terms.
- Previously published tags and binaries retain their original licensing.
- New binary releases must include the applicable license texts and provide
  access to the corresponding source (including the scripts used to build and
  install it), as required by GPLv3. Do not publish if third-party license
  compatibility or corresponding source availability remains unresolved.

This migration changes the licensing of the combined distribution, not the
historical license grants for each individual file.
