#!/usr/bin/env bash
set -euo pipefail
tool="$1"
out="$2"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mkdir -p "$out/wit"
# Use the actual shipped WIT definitions, not a second fixture interface.
# Add only a test export world to the copied package.
cp "$root/guest/turbodb/wit/database.wit" "$out/wit/database.wit"
cat >> "$out/wit/database.wit" <<'WIT'

world database-toolchain-client {
    include database-client;
    export run: func() -> u32;
}
WIT
"$tool" parse "$root/wasm/tests/fixtures/database_toolchain_client.wat" -o "$out/client.core.wasm"
"$tool" component embed --world database-toolchain-client "$out/wit" "$out/client.core.wasm" -o "$out/client.typed.wasm"
"$tool" component new "$out/client.typed.wasm" -o "$out/client.component.wasm"
"$tool" validate "$out/client.component.wasm"
"$tool" component targets --world database-toolchain-client "$out/wit" "$out/client.component.wasm"
"$tool" component wit "$out/client.component.wasm" > "$out/client.component.wit"
"$tool" print "$out/client.component.wasm" > "$out/client.component.wat"
(
    cd "$out"
    sha256sum wit/database.wit client.core.wasm client.typed.wasm client.component.wasm > SHA256SUMS
)
"$tool" --version > "$out/PROVENANCE.txt"
printf 'source_commit=%s\n' "${GITHUB_SHA:-local}" >> "$out/PROVENANCE.txt"
