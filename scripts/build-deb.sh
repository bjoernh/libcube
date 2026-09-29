#!/usr/bin/env bash
set -euo pipefail

# Build libcube Debian packages (.deb) inside a Debian-trixie container,
# mirroring how cubed builds for the Cube hardware, and optionally deploy them
# to the cube device (like cubed's build-deploy-rpi.sh).
#
#   ./scripts/build-deb.sh                       # build arm64 (the cube device)
#   ./scripts/build-deb.sh amd64                 # fast local sanity build
#   ./scripts/build-deb.sh arm64 --deploy        # build + install on the cube
#   ./scripts/build-deb.sh --deploy --with-dev   # also install libcube-dev
#   ./scripts/build-deb.sh --deploy --host cube@10.0.0.5
#   CUBE_HOST=cube@10.0.0.5 ./scripts/build-deb.sh --deploy
#
# arm64 builds run under QEMU emulation (requires binfmt/qemu-user-static on the
# host), so dpkg-buildpackage — including the gated test suite — executes as if
# natively on aarch64. Artifacts land in dist/<arch>/.
#
# Deploy scps the runtime package (and libcube-dev with --with-dev) to the
# device and installs it with dpkg + apt, which pulls in the SDL2/systemd
# runtime dependencies and refreshes the ldconfig cache.

CUBE_HOST="${CUBE_HOST:-}"   # e.g. cube@<cube-ip>; required with --deploy
ARCH_ARG=arm64
DEPLOY=0
WITH_DEV=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        arm64|aarch64|linux/arm64) ARCH_ARG=arm64 ;;
        amd64|x86_64|linux/amd64)  ARCH_ARG=amd64 ;;
        --deploy)    DEPLOY=1 ;;
        --with-dev)  WITH_DEV=1 ;;
        --host)      CUBE_HOST="${2:?--host needs an argument}"; shift ;;
        --host=*)    CUBE_HOST="${1#--host=}" ;;
        -h|--help)   awk 'NR>=4 && /^#/{sub(/^# ?/,"");print;next} NR>=4{exit}' "$0"; exit 0 ;;
        *) echo "unknown argument: $1 (try --help)" >&2; exit 1 ;;
    esac
    shift
done

case "$ARCH_ARG" in
    arm64) PLATFORM=linux/arm64; TAG=arm64 ;;
    amd64) PLATFORM=linux/amd64; TAG=amd64 ;;
esac

if [[ "${DEPLOY}" == 1 && "${TAG}" != arm64 ]]; then
    echo "error: --deploy targets the arm64 cube device; build arm64 (the default)" >&2
    exit 1
fi

if [[ "${DEPLOY}" == 1 && -z "${CUBE_HOST}" ]]; then
    echo "error: --deploy needs a target: pass --host cube@<cube-ip> or set CUBE_HOST" >&2
    exit 1
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE="cube-build:latest"
OUT="${REPO_ROOT}/dist/${TAG}"
mkdir -p "${OUT}"

echo "==> Building toolchain image (native host)"
BUILD_CONTEXT="${CUBE_BUILD_CONTEXT:-${REPO_ROOT}/../docker}"
if [[ ! -f "${BUILD_CONTEXT}/Dockerfile" ]]; then
    echo "error: no toolchain Dockerfile at ${BUILD_CONTEXT}." >&2
    echo "       Set CUBE_BUILD_CONTEXT to a directory with a Debian-trixie build" >&2
    echo "       Dockerfile, or build natively on a Debian trixie arm64 host with" >&2
    echo "       'dpkg-buildpackage -us -uc -b' (see debian/control Build-Depends)." >&2
    exit 1
fi
docker build -t "${IMAGE}" "${BUILD_CONTEXT}"

# Ensure persistent ccache directory exists on the host
mkdir -p "${REPO_ROOT}/.ccache"

echo "==> Building .debs in container (native cross-compilation)"
docker run --rm \
    -v "${REPO_ROOT}:/src:ro" \
    -v "${REPO_ROOT}/.ccache:/ccache" \
    -v "${OUT}:/out" \
    "${IMAGE}" bash -euo pipefail -c '
        # Configure ccache environment
        export CCACHE_DIR=/ccache
        export CCACHE_MAXSIZE=10G

        # Copy the source out of the read-only mount into a clean build tree,
        # leaving behind host build artifacts and VCS/agent scratch dirs.
        rsync -a \
            --exclude=build/ --exclude=dist/ --exclude=.git/ \
            --exclude=.claude/ --exclude=.antigravitycli/ \
            --exclude=.ccache/ \
            /src/ /build/libcube/

        if [[ "'"${TAG}"'" == "arm64" ]]; then
            cd /build/libcube
            DEB_BUILD_OPTIONS="parallel=$(nproc)" dpkg-buildpackage -aarm64 -b -us -uc
        else
            cd /build/libcube
            DEB_BUILD_OPTIONS="parallel=$(nproc)" dpkg-buildpackage -b -us -uc
        fi

        # dpkg-buildpackage writes artifacts to the parent directory.
        cp /build/*.deb /out/ 2>/dev/null || true
        cp /build/*.ddeb /out/ 2>/dev/null || true
        echo "--- produced ---"
        ls -1 /out
    '

echo "==> Artifacts in ${OUT}:"
ls -l "${OUT}"

if [[ "${DEPLOY}" != 1 ]]; then
    exit 0
fi

# ── Deploy to the cube device ────────────────────────────────────────────────
RUNTIME_DEB="$(ls -1t "${OUT}"/libcube2_*_arm64.deb 2>/dev/null | head -1 || true)"
if [[ -z "${RUNTIME_DEB}" ]]; then
    echo "error: no libcube2 .deb found in ${OUT}" >&2
    exit 1
fi

DEBS=("${RUNTIME_DEB}")
if [[ "${WITH_DEV}" == 1 ]]; then
    DEV_DEB="$(ls -1t "${OUT}"/libcube-dev_*_arm64.deb 2>/dev/null | head -1 || true)"
    if [[ -n "${DEV_DEB}" ]]; then
        DEBS+=("${DEV_DEB}")
    else
        echo "warning: --with-dev requested but no libcube-dev .deb found" >&2
    fi
fi

echo "==> Deploying to ${CUBE_HOST}: ${DEBS[*]##*/}"
REMOTE_FILES=()
for deb in "${DEBS[@]}"; do
    base="$(basename "${deb}")"
    scp "${deb}" "${CUBE_HOST}:/tmp/${base}"
    REMOTE_FILES+=("/tmp/${base}")
done

# dpkg -i reinstalls even the same version (so re-deploying 2.0.0 works while
# iterating); the apt-get -f fallback resolves SDL2/systemd runtime deps. The
# shared-library ldconfig trigger runs automatically from the package.
ssh "${CUBE_HOST}" "sudo dpkg -i ${REMOTE_FILES[*]} || sudo apt-get install -f -y; rm -f ${REMOTE_FILES[*]}"

echo "==> Installed on ${CUBE_HOST}:"
ssh "${CUBE_HOST}" "dpkg-query -W -f='  \${Package} \${Version} \${Architecture}\n' libcube2 libcube-dev 2>/dev/null; ls -l /usr/lib/aarch64-linux-gnu/libcube.so* 2>/dev/null"

echo "==> Note: applications already linked against libcube must be restarted to pick up the new shared library."
