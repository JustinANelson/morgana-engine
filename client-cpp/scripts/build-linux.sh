#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CLIENT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${CLIENT_DIR}/build"
DIST_DIR="${CLIENT_DIR}/dist"
STAGE_DIR="${DIST_DIR}/morgana-client-linux-x86_64"

cmake -S "${CLIENT_DIR}" -B "${BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" --config Release --target morgana_core_tests morgana_client
ctest --test-dir "${BUILD_DIR}" --output-on-failure

rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}"
cp "${BUILD_DIR}/morgana_client" "${STAGE_DIR}/morgana_client"
chmod +x "${STAGE_DIR}/morgana_client"
if [[ -d "${CLIENT_DIR}/assets" ]]; then
    cp -r "${CLIENT_DIR}/assets" "${STAGE_DIR}/engine_assets"
fi
cp "${CLIENT_DIR}/linux/morgana-client.desktop" "${STAGE_DIR}/morgana-client.desktop"
cat << 'EOF' > "${STAGE_DIR}/run.sh"
#!/usr/bin/env bash
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${HERE}"
exec "${HERE}/morgana_client" "$@"
EOF
chmod +x "${STAGE_DIR}/run.sh"

tar -C "${DIST_DIR}" -czf "${DIST_DIR}/morgana-client-linux-x86_64.tar.gz" "morgana-client-linux-x86_64"
echo "Packaged ${DIST_DIR}/morgana-client-linux-x86_64.tar.gz"
