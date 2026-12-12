#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build}"
OUT_DIR="${OUT_DIR:-$ROOT_DIR/dist}"
VERSION="$(sed -n 's/^#define DQ_COMPILER_VERSION[[:space:]]*"\([^"]*\)".*/\1/p' "$ROOT_DIR/compiler/src/version.h")"
ARCH="${DQ_LINUX_PACKAGE_ARCH:-$(uname -m)}"
FULL_RELEASE="${DQ_LINUX_PACKAGE_FULL:-0}"
TOOLCHAIN_ROOT="${DQ_LINUX_TOOLCHAIN_ROOT:-}"
RUNTIME_LIB_ROOT="${DQ_LINUX_RUNTIME_LIB_ROOT:-}"
SYSROOT_ROOT="${DQ_LINUX_SYSROOT_ROOT:-}"
LINUX_BASE_IMAGE="${DQ_LINUX_BASE_IMAGE:-ubuntu:24.04}"

if [[ -z "$VERSION" ]]; then
  echo "Can not read DQ compiler version from compiler/src/version.h" >&2
  exit 1
fi

PACKAGE_NAME="${PACKAGE_NAME:-dq-$VERSION-$ARCH-linux}"
PACKAGE_TAR="$OUT_DIR/$PACKAGE_NAME.tar.gz"
PACKAGE_TMP_TAR="$OUT_DIR/$PACKAGE_NAME.tar.gz.tmp.$$"
STAGE_PARENT="$OUT_DIR/.stage-$PACKAGE_NAME-$$"
STAGE="$STAGE_PARENT/$PACKAGE_NAME"

require_file() {
  local path="$1"
  if [[ ! -f "$path" ]]; then
    echo "Required file is missing: $path" >&2
    exit 1
  fi
}

require_dir() {
  local path="$1"
  if [[ ! -d "$path" ]]; then
    echo "Required directory is missing: $path" >&2
    exit 1
  fi
}

default_toolchain_root() {
  local clang_bin
  clang_bin="$(command -v clang++ || true)"
  if [[ -z "$clang_bin" ]]; then
    return 1
  fi

  clang_bin="$(readlink -f "$clang_bin")"
  dirname "$(dirname "$clang_bin")"
}

prepare_default_linux_release_roots() {
  local runtime_root="$ROOT_DIR/sysroots/ubuntu-24.04-runtime-root"
  local sysroot="$ROOT_DIR/sysroots/ubuntu-24.04-sysroot"
  local marker="$ROOT_DIR/sysroots/ubuntu-24.04-release-roots.ready"

  if [[ -n "$RUNTIME_LIB_ROOT" || -n "$SYSROOT_ROOT" ]]; then
    return
  fi

  if [[ -f "$marker" && -d "$runtime_root" && -d "$sysroot" ]]; then
    RUNTIME_LIB_ROOT="$runtime_root"
    SYSROOT_ROOT="$sysroot"
    return
  fi

  if ! command -v docker >/dev/null 2>&1; then
    echo "Docker is required to prepare the default Ubuntu 24.04 Linux full-release roots." >&2
    echo "Alternatively set DQ_LINUX_RUNTIME_LIB_ROOT and DQ_LINUX_SYSROOT_ROOT explicitly." >&2
    exit 1
  fi

  rm -rf "$runtime_root" "$sysroot" "$marker"
  mkdir -p "$runtime_root" "$sysroot"

  docker run --rm "$LINUX_BASE_IMAGE" bash -lc '
    set -euo pipefail
    apt-get update >&2
    DEBIAN_FRONTEND=noninteractive apt-get install -y \
      gcc-14 g++-14 libc6-dev libstdc++-14-dev libgcc-14-dev \
      libedit2 libtinfo6 libxml2 libzstd1 libbsd0 libmd0 libffi8 zlib1g >&2

    tar -C / -chf /tmp/runtime-root.tar \
      usr/lib/x86_64-linux-gnu/libedit.so.2 \
      usr/lib/x86_64-linux-gnu/libtinfo.so.6 \
      usr/lib/x86_64-linux-gnu/libzstd.so.1 \
      usr/lib/x86_64-linux-gnu/libbsd.so.0 \
      usr/lib/x86_64-linux-gnu/libmd.so.0 \
      usr/lib/x86_64-linux-gnu/libffi.so.8 \
      usr/lib/x86_64-linux-gnu/libz.so.1 \
      usr/lib/x86_64-linux-gnu/libstdc++.so.6 \
      usr/lib/x86_64-linux-gnu/libgcc_s.so.1

    cat /tmp/runtime-root.tar
  ' > "$runtime_root.tar"

  docker run --rm "$LINUX_BASE_IMAGE" bash -lc '
    set -euo pipefail
    apt-get update >&2
    DEBIAN_FRONTEND=noninteractive apt-get install -y \
      gcc-14 g++-14 libc6-dev libstdc++-14-dev libgcc-14-dev >&2
    tar -C / -chf - usr/lib/gcc/x86_64-linux-gnu/14 usr/lib/x86_64-linux-gnu usr/lib64
  ' > "$sysroot.tar"

  tar -C "$runtime_root" -xf "$runtime_root.tar"
  tar -C "$sysroot" -xf "$sysroot.tar"
  rm -f "$runtime_root.tar" "$sysroot.tar"
  touch "$marker"

  RUNTIME_LIB_ROOT="$runtime_root"
  SYSROOT_ROOT="$sysroot"
}

install_linux_toolchain() {
  local src="${TOOLCHAIN_ROOT:-}"
  local dst="$STAGE/toolchain"

  if [[ -z "$src" ]]; then
    if ! src="$(default_toolchain_root)"; then
      echo "Can not find clang++; set DQ_LINUX_TOOLCHAIN_ROOT for the full Linux release package." >&2
      exit 1
    fi
  fi

  require_dir "$src"
  require_file "$src/bin/clang++"

  mkdir -p "$(dirname "$dst")"
  cp -a "$src" "$dst"

  resolve_external_toolchain_symlinks "$src" "$dst"
  wrap_linux_toolchain_driver
  bundle_linux_toolchain_shared_deps
  install_linux_sysroot
  require_file "$dst/bin/clang++"
}

install_linux_sysroot() {
  local dst="$STAGE/toolchain/sysroot"

  if [[ -z "$SYSROOT_ROOT" ]]; then
    return
  fi

  require_dir "$SYSROOT_ROOT"
  cp -a "$SYSROOT_ROOT" "$dst"
  if [[ -d "$dst/usr/lib" && ! -e "$dst/lib" ]]; then
    ln -s usr/lib "$dst/lib"
  fi
  if [[ -d "$dst/usr/lib64" && ! -e "$dst/lib64" ]]; then
    ln -s usr/lib64 "$dst/lib64"
  fi
}

resolve_external_toolchain_symlinks() {
  local src="$1"
  local dst="$2"
  local link rel target dst_link

  while IFS= read -r -d '' link; do
    target="$(readlink -f "$link" || true)"
    if [[ -z "$target" || "$target" == "$src"/* ]]; then
      continue
    fi

    rel="${link#"$src"/}"
    dst_link="$dst/$rel"
    if [[ -d "$target" ]]; then
      rm -f "$dst_link"
      continue
    fi

    rm -f "$dst_link"
    cp -pL "$target" "$dst_link"
  done < <(find "$src" -type l -print0)
}

wrap_linux_toolchain_driver() {
  local bin_dir="$STAGE/toolchain/bin"

  require_file "$bin_dir/clang"
  mv "$bin_dir/clang" "$bin_dir/clang.real"
  cat > "$bin_dir/clang" <<'EOF'
#!/bin/sh
case "$0" in
  */*) tool_bin=${0%/*} ;;
  *) tool_bin=. ;;
esac

old_pwd=$(pwd)
cd "$tool_bin" || exit 1
tool_bin=$(pwd -P)
cd "$old_pwd" || exit 1
tool_root=${tool_bin%/*}
sysroot=$tool_root/sysroot

LD_LIBRARY_PATH="$tool_root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export LD_LIBRARY_PATH

if [ -d "$sysroot" ]; then
  set -- "--sysroot=$sysroot" "$@"
fi

prog=${0##*/}
case "$prog" in
  clang++*) exec "$tool_bin/clang.real" --driver-mode=g++ "$@" ;;
  *) exec "$tool_bin/clang.real" "$@" ;;
esac
EOF
  chmod +x "$bin_dir/clang"
}

is_glibc_runtime_dep() {
  case "$(basename "$1")" in
    ld-linux*.so*|libBrokenLocale.so*|libanl.so*|libc.so*|libdl.so*|libm.so*|libmvec.so*|libnsl.so*|libnss_*.so*|libpthread.so*|libresolv.so*|librt.so*|libthread_db.so*|libutil.so*)
      return 0
      ;;
    *)
      return 1
      ;;
  esac
}

bundle_linux_toolchain_shared_deps() {
  local toolchain="$STAGE/toolchain"
  local dep dep_base dst_dep pass file
  local -a scan_roots

  for pass in 1 2 3; do
    mapfile -d '' scan_roots < <(
      find "$toolchain/bin" -maxdepth 1 -type f -perm -111 -print0
      find "$toolchain/lib" -maxdepth 1 -type f \( -name '*.so' -o -name '*.so.*' \) -print0
    )

    for file in "${scan_roots[@]}"; do
      while IFS= read -r dep; do
        [[ -n "$dep" && -f "$dep" ]] || continue
        [[ "$dep" != "$toolchain"/* ]] || continue
        is_glibc_runtime_dep "$dep" && continue

        if [[ -n "$RUNTIME_LIB_ROOT" && -e "$RUNTIME_LIB_ROOT/$dep" ]]; then
          dep="$RUNTIME_LIB_ROOT/$dep"
        fi

        dep_base="$(basename "$dep")"
        dst_dep="$toolchain/lib/$dep_base"
        [[ -e "$dst_dep" ]] && continue
        cp -pL "$dep" "$dst_dep"
      done < <(LD_LIBRARY_PATH="$toolchain/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ldd "$file" 2>/dev/null |
                 awk '/=> \// { print $3 } /^\// { print $1 }')
    done
  done
}

copy_tracked_paths() {
  local path
  git -C "$ROOT_DIR" ls-files -z -- "$@" |
    while IFS= read -r -d '' path; do
      mkdir -p "$STAGE/$(dirname "$path")"
      cp -p "$ROOT_DIR/$path" "$STAGE/$path"
    done
}

copy_vscode_extension() {
  local path rel
  git -C "$ROOT_DIR" ls-files -z -- tools/vscode-dq |
    while IFS= read -r -d '' path; do
      rel="${path#tools/vscode-dq/}"
      mkdir -p "$STAGE/VSCode/$(dirname "$rel")"
      cp -p "$ROOT_DIR/$path" "$STAGE/VSCode/$rel"
    done
}

TOOLS=(dq-comp dq-run dq-atrun dq-pkg)
TEST_TOOLS=(dq-inline-asm-test dq-projectfile-test)
for tool in "${TOOLS[@]}" "${TEST_TOOLS[@]}"; do
  require_file "$BUILD_DIR/$tool"
done
require_file "$ROOT_DIR/LICENSE"
require_file "$ROOT_DIR/README.md"
require_file "$ROOT_DIR/install.sh"
require_file "$ROOT_DIR/tools/vscode-dq/dq-syntax-0.0.1.vsix"

if [[ -e "$STAGE_PARENT" ]]; then
  echo "Temporary staging path already exists: $STAGE_PARENT" >&2
  exit 1
fi

cleanup() {
  rm -rf "$STAGE_PARENT"
  rm -f "$PACKAGE_TMP_TAR"
}
trap cleanup EXIT

mkdir -p "$STAGE/bin" "$STAGE/autotest/bin" "$OUT_DIR"

for tool in "${TOOLS[@]}"; do
  cp -p "$BUILD_DIR/$tool" "$STAGE/bin/"
done
for tool in "${TEST_TOOLS[@]}"; do
  cp -p "$BUILD_DIR/$tool" "$STAGE/autotest/bin/"
done
cp -p "$ROOT_DIR/LICENSE" "$STAGE/LICENSE.txt"
cp -p "$ROOT_DIR/README.md" "$STAGE/README.md"
install -m 755 "$ROOT_DIR/install.sh" "$STAGE/install.sh"

copy_tracked_paths stdpkg gcclibs examples docs autotest/tests autotest/packages \
  compiler/test/project_linkobject.cpp mkdocs.yml
copy_vscode_extension

if [[ "$FULL_RELEASE" == "1" ]]; then
  prepare_default_linux_release_roots
  install_linux_toolchain
fi

if [[ "$FULL_RELEASE" == "1" ]]; then
  cat > "$STAGE/dq-env.sh" <<'EOF'
#!/usr/bin/env bash
DQ_ENV_FILE="${BASH_SOURCE[0]}"
DQ_ROOT="$(cd "$(dirname "$DQ_ENV_FILE")" && pwd)"
export DQ_ROOT
export PATH="$DQ_ROOT/bin:$DQ_ROOT/toolchain/bin:$PATH"
export LD_LIBRARY_PATH="$DQ_ROOT/toolchain/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export DQ_LINKER_DRIVER="$DQ_ROOT/toolchain/bin/clang++"
echo "DQ environment ready."
echo "  dq-comp: $DQ_ROOT/bin/dq-comp"
echo "  clang++: $DQ_LINKER_DRIVER"
EOF
  chmod +x "$STAGE/dq-env.sh"
fi

cat > "$STAGE/README-LINUX.txt" <<EOF
DQ Compiler $VERSION for $ARCH Linux$(if [[ "$FULL_RELEASE" == "1" ]]; then printf " full release"; fi)

Quick start:
  1. Extract this archive.
  2. Add the package bin directory to PATH, or run tools directly from bin/.
  3. Run:
       bin/dq-comp --version

Install system-wide (optional):
  sudo ./install.sh
  dq-comp --version

Install for the current user instead:
  ./install.sh --prefix "\$HOME/.local"
  Add \$HOME/.local/bin to PATH if needed.

The installer uses <prefix>/lib/dq with relative command symlinks in <prefix>/bin.
Run ./install.sh --help for staging and custom-prefix options.

Autotests (run from this directory):
  bin/dq-atrun --clean -c bin/dq-comp -r autotest/tests
  Driver tests also need c++, nm, llvm-readobj, and wasm-objdump on PATH.
  For versioned LLVM packages, add their bin directory to PATH.
  The linklib test needs the zlib development library.
  WASI tests require wasi-libc and the matching Clang wasm32 builtins.
$(if [[ "$FULL_RELEASE" == "1" ]]; then cat <<'EOREADME'

For the bundled LLVM/Clang toolchain environment:
  . ./dq-env.sh
  dq-comp --version
EOREADME
fi)

Included:
  install.sh
$(printf '  bin/%s\n' "${TOOLS[@]}")
$(if [[ "$FULL_RELEASE" == "1" ]]; then printf "  toolchain/\n  dq-env.sh\n"; fi)
  stdpkg/
  gcclibs/
  examples/
  docs/
  VSCode/
  autotest/bin/
  autotest/packages/
  autotest/tests/
  compiler/test/project_linkobject.cpp
EOF

(
  cd "$STAGE_PARENT"
  tar -czf "$PACKAGE_TMP_TAR" "$PACKAGE_NAME"
)
mv -f "$PACKAGE_TMP_TAR" "$PACKAGE_TAR"

echo "$PACKAGE_TAR"
