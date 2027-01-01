#!/usr/bin/env bash

VSCODE_DIR="$ROOT_DIR/tools/vscode-dq"
VSIX_VERSION="$(python3 -c 'import json, sys; print(json.load(sys.stdin)["version"])' < "$VSCODE_DIR/package.json")"
VSIX="$VSCODE_DIR/dq-syntax-$VSIX_VERSION.vsix"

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

copy_tracked_paths() {
  local src="$1" dst="$2" path
  shift 2
  git -C "$src" ls-files -z -- "$@" |
    while IFS= read -r -d '' path; do
      mkdir -p "$dst/$(dirname "$path")"
      cp -p "$src/$path" "$dst/$path"
    done
}

copy_vscode_extension() {
  copy_tracked_paths "$VSCODE_DIR" "$STAGE/VSCode" . ':!*.vsix'
  cp -p "$VSIX" "$STAGE/VSCode/"
}
