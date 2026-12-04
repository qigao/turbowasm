#!/usr/bin/env bash
set -euo pipefail

wasm_tools="$1"
wit_bindgen="$2"
clang="$3"
out="$4"
example="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
mkdir -p "$out/wit/deps/clocks"
cp "$example/../../guest/turbodb/wit/database.wit" "$out/wit/database.wit"
wasi_clocks_commit=71e486b1b44a49687dbe17d5b979d6da6112c7f2
wall_clock="$out/wit/deps/clocks/wall-clock.wit"
curl --fail --location --silent --show-error --output "$wall_clock" \
    "https://raw.githubusercontent.com/WebAssembly/wasi-clocks/$wasi_clocks_commit/wit/wall-clock.wit"
printf '%s  %s\n' c63feef78e2ffe115f193f3eae8f63efe698a34829ea8fd51155572569199bec \
    "$wall_clock" | sha256sum --check -
cat >> "$out/wit/database.wit" <<'WIT'

world database-c-client {
    include database-client;
    import wasi:clocks/wall-clock@0.2.8;
    export run: func() -> u32;
}
WIT

"$wit_bindgen" c --world database-c-client --out-dir "$out" "$out/wit"
"$clang" --target=wasm32-wasip1 -mexec-model=reactor -std=c11 -O2 -Wall -Wextra \
    -I "$out" "$example/database_inventory.c" "$out/database_c_client.c" \
    "$out/database_c_client_component_type.o" -o "$out/client.core.wasm"
"$wasm_tools" component new "$out/client.core.wasm" -o "$out/client.component.wasm"
"$wasm_tools" validate "$out/client.component.wasm"
"$wasm_tools" component targets --world database-c-client "$out/wit" "$out/client.component.wasm"
"$wasm_tools" component wit "$out/client.component.wasm" > "$out/client.component.wit"
"$wasm_tools" print "$out/client.component.wasm" > "$out/client.component.wat"
(
    cd "$out"
    sha256sum wit/database.wit wit/deps/clocks/wall-clock.wit database_c_client.c database_c_client.h \
        database_c_client_component_type.o client.core.wasm client.component.wasm > SHA256SUMS
)
{
    "$wasm_tools" --version
    "$wit_bindgen" --version
    "$clang" --version
    printf 'wasi_clocks_commit=%s\n' "$wasi_clocks_commit"
    printf 'source_commit=%s\n' "${GITHUB_SHA:-local}"
} > "$out/PROVENANCE.txt"
