#!/bin/bash
# Build a self-contained dist/GeneralsXZH.app that embeds the retail game assets,
# so the game runs without ~/GeneralsX or any external install. Private use only:
# the resulting bundle contains EA-copyrighted data and must not be redistributed.
#
# Usage:
#   ./scripts/build/macos/package-macos-zh-with-assets.sh [ASSETS_DIR]
#
# ASSETS_DIR (default: ~/GeneralsAssets) must contain:
#   Generals/*.big      base game archives
#   GeneralsZH/*.big    Zero Hour archives (+ retail Data/ folder)
#   manifest.sha256     checksums, verified before packaging
#
# Files under mods/active/ are overlaid onto the Zero Hour asset root inside
# the bundle (e.g. mods/active/Data/INI/... overrides INIs from the .big files).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/../../.." && pwd)"
ASSETS_DIR="${1:-${HOME}/GeneralsAssets}"
DIST_DIR="${PROJECT_ROOT}/dist"
APP_DIR="${DIST_DIR}/GeneralsXZH.app"
BUNDLE_ZIP="${PROJECT_ROOT}/macos-arm64-GeneralsXZH.zip"
MODS_DIR="${PROJECT_ROOT}/mods/active"

for required in Generals/INI.big GeneralsZH/INIZH.big manifest.sha256; do
    if [[ ! -f "${ASSETS_DIR}/${required}" ]]; then
        echo "ERROR: ${ASSETS_DIR}/${required} not found" >&2
        exit 1
    fi
done

echo "Verifying assets in ${ASSETS_DIR}..."
(cd "${ASSETS_DIR}" && shasum -a 256 --quiet -c manifest.sha256)

"${SCRIPT_DIR}/bundle-macos-zh.sh"

rm -rf "${APP_DIR}"
mkdir -p "${DIST_DIR}"
ditto -x -k "${BUNDLE_ZIP}" "${DIST_DIR}"
rm -f "${BUNDLE_ZIP}"

# cp -c uses APFS clones: the 2.4 GB of assets take no extra disk space.
echo "Embedding assets..."
cp -cR "${ASSETS_DIR}/Generals" "${APP_DIR}/Contents/Resources/Generals"
cp -cR "${ASSETS_DIR}/GeneralsZH" "${APP_DIR}/Contents/Resources/GeneralsZH"

if [[ -d "${MODS_DIR}" ]]; then
    echo "Overlaying mods from ${MODS_DIR}..."
    rsync -a --exclude='.gitkeep' "${MODS_DIR}/" "${APP_DIR}/Contents/Resources/GeneralsZH/"
fi

codesign --force --deep --sign - "${APP_DIR}"

echo ""
echo "Done: ${APP_DIR} ($(du -sh "${APP_DIR}" | cut -f1))"
echo "Run:  open ${APP_DIR}"
echo "  or: ${APP_DIR}/Contents/MacOS/run.sh -win"
