#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CLIENT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
TARGET="${1:-simulator}"

if [[ "${TARGET}" == "device" ]]; then
    PLATFORM="OS64"
    BUILD_DIR="${CLIENT_DIR}/build-ios-device"
else
    PLATFORM="SIMULATOR64"
    BUILD_DIR="${CLIENT_DIR}/build-ios-sim"
fi

cmake -S "${CLIENT_DIR}" -B "${BUILD_DIR}" -G Xcode \
    -DCMAKE_TOOLCHAIN_FILE="${CLIENT_DIR}/ios/ios-toolchain.cmake" \
    -DIOS_PLATFORM="${PLATFORM}"

cmake --build "${BUILD_DIR}" --config Release --target morgana_client -- \
    CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO
echo "Built iOS (${PLATFORM}) bundle in ${BUILD_DIR}"
