#!/usr/bin/env bash
set -euo pipefail
# The same pinned release is used by the existing WASI02 corpus and the
# native WIT-derived database Component qualification.
version=1.260.0
digest=2112785b5cf397dc348002988ce65c4db48fea728543eb18e4df21f674c7fcdc
root="$1"
mkdir -p "$root"
archive="$root/wasm-tools.tar.gz"
url="https://github.com/bytecodealliance/wasm-tools/releases/download/v${version}/wasm-tools-${version}-x86_64-linux.tar.gz"
curl --fail --location --retry 3 --output "$archive" "$url"
echo "$digest  $archive" | sha256sum --check - >&2
tar -xzf "$archive" -C "$root"
tool="$root/wasm-tools-${version}-x86_64-linux/wasm-tools"
test -x "$tool"
"$tool" --version >&2
printf '%s\n' "$tool"
