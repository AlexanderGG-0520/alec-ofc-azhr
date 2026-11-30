#!/bin/bash -ex

GITDATE="`git show -s --date=short --format='%ad' | sed 's/-//g'`"
GITREV="`git show -s --format='%h'`"
REV_NAME="azahar-unified-source-${GITDATE}-${GITREV}"

if [ "$GITHUB_REF_TYPE" = "tag" ]; then
    REV_NAME="azahar-unified-source-$GITHUB_REF_NAME"
fi

COMPAT_LIST='dist/compatibility_list/compatibility_list.json'

mkdir artifacts

pip3 install git-archive-all
touch "${COMPAT_LIST}"
git rev-parse HEAD > GIT-COMMIT
if [ "$GITHUB_REF_TYPE" = "tag" ]; then
    printf '%s\n' "$GITHUB_REF_NAME" > GIT-TAG
elif [[ "$GITHUB_REF_TYPE" = "branch" && "$GITHUB_REF_NAME" =~ ^release/(yw-v[0-9]+\.[0-9]+\.[0-9]+)$ ]]; then
    printf '%s\n' "${BASH_REMATCH[1]}" > GIT-TAG
else
    git describe --exact-match --tags HEAD > GIT-TAG || echo 'unknown' > GIT-TAG
fi
git archive-all --include "${COMPAT_LIST}" --include GIT-COMMIT --include GIT-TAG --force-submodules artifacts/"${REV_NAME}.tar"

cd artifacts/
xz -T0 -9 "${REV_NAME}.tar"
sha256sum "${REV_NAME}.tar.xz" > "${REV_NAME}.tar.xz.sha256sum"
cd ..
