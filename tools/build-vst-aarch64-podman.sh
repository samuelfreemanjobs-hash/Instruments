#!/usr/bin/env bash
# Cross-build vst/<Name> inside dockcross/linux-arm64 (Podman or Docker).
# Produces Contents/aarch64-linux/*.so for Melodee on MPC Sample microSD.
#
# Usage:
#   ./tools/build-vst-aarch64-podman.sh MpcMessenger
#
# Requires: podman or docker, repo with init'd vst/JUCE submodule.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NAME="${1:-}"
if [[ -z "${NAME}" ]]; then
  echo "Usage: $0 <PluginName>" >&2
  exit 1
fi

VST="${ROOT}/vst/${NAME}"
if [[ ! -f "${VST}/CMakeLists.txt" ]]; then
  echo "Not found: ${VST}/CMakeLists.txt" >&2
  exit 1
fi

RUNNER=""
if command -v podman >/dev/null 2>&1; then
  RUNNER=podman
elif command -v docker >/dev/null 2>&1; then
  RUNNER=docker
else
  echo "Install podman or docker." >&2
  exit 1
fi

IMAGE="${MPC_DOCKCROSS_IMAGE:-docker.io/dockcross/linux-arm64}"
"${RUNNER}" pull "${IMAGE}"

if [[ ! -f "${ROOT}/vst/JUCE/CMakeLists.txt" ]]; then
  echo "Init JUCE: git submodule update --init vst/JUCE" >&2
  exit 1
fi

# Let dockcross entrypoint set CC/CXX and CMAKE_TOOLCHAIN_FILE (under /xcc/... on current images).
"${RUNNER}" run --rm -v "${ROOT}:/work:z" -w "/work/vst/${NAME}" "${IMAGE}" bash -ceu "
  # juceaide (host binary inside the container) needs X11/ALSA/freetype headers even for headless plugins.
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -qq
  # Host (amd64) libs only for native juceaide — arm64 :arm64 packages must come later or
  # the native juceaide link picks up /usr/lib/aarch64-linux-gnu/*.so (wrong ELF format).
  apt-get install -y -qq --no-install-recommends \\
    libasound2-dev libfreetype6-dev \\
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev \\
    libgtk-3-dev
  toolchain=\"\${CMAKE_TOOLCHAIN_FILE:-}\"
  if [[ -z \"\${toolchain}\" || ! -f \"\${toolchain}\" ]]; then
    for candidate in \\
      /xcc/aarch64-unknown-linux-gnu/Toolchain.cmake \\
      /buildroot/aarch64-buildroot-linux-gnu/Toolchain.cmake \\
      /dockcross/Toolchain.cmake; do
      if [[ -f \"\${candidate}\" ]]; then
        toolchain=\"\${candidate}\"
        break
      fi
    done
  fi
  if [[ -z \"\${toolchain}\" || ! -f \"\${toolchain}\" ]]; then
    echo 'dockcross toolchain file not found (CMAKE_TOOLCHAIN_FILE unset and no default path)' >&2
    exit 1
  fi
  # JUCE runs a nested native CMake configure for juceaide. Dockcross exports CMAKE_TOOLCHAIN_FILE
  # in the environment; child CMake inherits it and cross-builds juceaide without host X11 headers.
  unset CMAKE_TOOLCHAIN_FILE
  cmake -B build-aarch64 \\
    -DCMAKE_TOOLCHAIN_FILE=\"\${toolchain}\" \\
    -DCMAKE_BUILD_TYPE=Release \\
    -DMPC_VST3_HEADLESS=ON \\
    -DCMAKE_CXX_FLAGS='-march=armv8-a' \\
    -DCMAKE_C_FLAGS='-march=armv8-a' \\
    -DCOPY_PLUGIN_AFTER_BUILD=FALSE
  # Target (aarch64) headers/libs for cross-compiling JUCE into the plugin .so.
  if ! dpkg --print-foreign-architectures | grep -q '^arm64$'; then
    dpkg --add-architecture arm64
    apt-get update -qq
  fi
  apt-get install -y -qq --no-install-recommends \\
    libasound2-dev:arm64 libfreetype6-dev:arm64 \\
    libx11-dev:arm64 libxrandr-dev:arm64 libxinerama-dev:arm64 libxcursor-dev:arm64 \\
    libxext-dev:arm64 libfontconfig1-dev:arm64 libgl-dev:arm64
  gcc_cross=/usr/xcc/aarch64-unknown-linux-gnu/bin/aarch64-unknown-linux-gnu-gcc
  sysroot=\"\$(\"\${gcc_cross}\" -print-sysroot 2>/dev/null || true)\"
  if [[ -n \"\${sysroot}\" && -d \"\${sysroot}\" ]]; then
    mkdir -p \"\${sysroot}/usr/include\" \"\${sysroot}/usr/lib/aarch64-linux-gnu\"
    for d in alsa X11 freetype2 fontconfig GL; do
      if [[ -d \"/usr/include/\${d}\" ]]; then
        cp -a \"/usr/include/\${d}\" \"\${sysroot}/usr/include/\"
      fi
    done
    if [[ -d /usr/aarch64-linux-gnu/include ]]; then
      cp -a /usr/aarch64-linux-gnu/include/. \"\${sysroot}/usr/include/\"
    fi
    if [[ -d /usr/lib/aarch64-linux-gnu ]]; then
      cp -a /usr/lib/aarch64-linux-gnu/. \"\${sysroot}/usr/lib/aarch64-linux-gnu/\"
    fi
  fi
  cross_cflags='-march=armv8-a'
  for inc_root in \"\${sysroot}/usr/include\" /usr/aarch64-linux-gnu/include /usr/include; do
    if [[ -f \"\${inc_root}/X11/Xlib.h\" ]]; then
      cross_cflags=\"\${cross_cflags} -isystem \${inc_root}\"
      break
    fi
  done
  if [[ -f \"\${sysroot}/usr/include/alsa/asoundlib.h\" ]]; then
    cross_cflags=\"\${cross_cflags} -isystem \${sysroot}/usr/include\"
  fi
  cross_ldflags=\"-L\${sysroot}/usr/lib/aarch64-linux-gnu -L/usr/lib/aarch64-linux-gnu -Wl,-rpath-link,\${sysroot}/usr/lib/aarch64-linux-gnu -Wl,-rpath-link,/usr/lib/aarch64-linux-gnu\"
  find_root=\"\${sysroot};/usr/aarch64-linux-gnu\"
  freetype_so=\"\$(ls /usr/lib/aarch64-linux-gnu/libfreetype.so 2>/dev/null | head -1)\"
  unset_cmake_keys=(
    FREETYPE_LIBRARY FREETYPE_LIBRARIES FREETYPE_INCLUDE_DIR FREETYPE_INCLUDE_DIRS
    FONTCONFIG_LIBRARY FONTCONFIG_LIBRARIES FONTCONFIG_INCLUDE_DIR
    ALSA_LIBRARY ALSA_LIBRARIES OPENGL_gl_LIBRARY OPENGL_glu_LIBRARY
  )
  unset_cmake_args=()
  for key in \"\${unset_cmake_keys[@]}\"; do
    unset_cmake_args+=(\"-U\" \"\${key}\")
  done
  cmake -B build-aarch64 \"\${unset_cmake_args[@]}\" \\
    -DCMAKE_TOOLCHAIN_FILE=\"\${toolchain}\" \\
    -DCMAKE_BUILD_TYPE=Release \\
    -DMPC_VST3_HEADLESS=ON \\
    -DCMAKE_FIND_ROOT_PATH=\"\${find_root}\" \\
    -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \\
    -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \\
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \\
    -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY \\
    -DCMAKE_IGNORE_PATH=/usr/lib/x86_64-linux-gnu \\
    -DCMAKE_CXX_FLAGS=\"\${cross_cflags}\" \\
    -DCMAKE_C_FLAGS=\"\${cross_cflags}\" \\
    -DCMAKE_SHARED_LINKER_FLAGS=\"\${cross_ldflags}\" \\
    -DCMAKE_MODULE_LINKER_FLAGS=\"\${cross_ldflags}\" \\
    -DFREETYPE_INCLUDE_DIRS=/usr/include/freetype2 \\
    -DFREETYPE_LIBRARIES=\"\${freetype_so}\" \\
    -DCOPY_PLUGIN_AFTER_BUILD=FALSE
  export PKG_CONFIG_PATH=/usr/lib/aarch64-linux-gnu/pkgconfig
  export PKG_CONFIG_LIBDIR=/usr/lib/aarch64-linux-gnu/pkgconfig
  if [[ -d build-aarch64/CMakeFiles ]]; then
    find build-aarch64/CMakeFiles \\( -name 'link.txt' -o -name 'flags.make' \\) -print0 | \\
      xargs -0 -r sed -i 's|/usr/lib/x86_64-linux-gnu|/usr/lib/aarch64-linux-gnu|g'
  fi
  cmake --build build-aarch64 --config Release -j\"\$(nproc)\" --target ${NAME}_VST3
"

ART="$(find "${VST}/build-aarch64" -name '*.vst3' -type d 2>/dev/null | head -1)"
if [[ -z "${ART}" ]]; then
  echo "Build finished but no .vst3 bundle found under ${VST}/build-aarch64" >&2
  exit 1
fi

echo "VST3: ${ART}"
if [[ -x "${ROOT}/scripts/vst/verify-mpc-sample-vst3.sh" ]]; then
  bash "${ROOT}/scripts/vst/verify-mpc-sample-vst3.sh" "${ART}"
fi

cat <<EOF

Melodee: copy the whole $(basename "${ART}") folder to microSD Melodee/Plugins/
  K1 Cutoff · K2 Resonance · K3 Res Bass (resBassToggle > 0.5)
EOF