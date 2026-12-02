# Build troubleshooting

## Slate 0.1.21 build and installation

- Use the compiler and SDKs in `ci/sdk-lock.json`. The previous local TurboDB
  root pointed at a package without the Redis headers. With the locked SDK
  roots in `.env`, `slate doctor --preset tests` resolves the matching
  LLVM-MinGW triplet and native test dependencies. The Windows SDK and guest
  SDK were staged with `slate install --components runtime,dev`.
- With Slate 0.1.21, an executable's `runtimeDeps` stages shared libraries.
  A filtered test that needs generated Wasm files uses a `header_only` test
  target with the executable in `test.program` and fixture producers in
  `runtimeDeps`. This adds the producer aliases to the test's Ninja target.
  Verify from a fresh directory with `slate test --preset guest-tests --label guest`.
- The locked LLVM-MinGW compiler builds the Windows host. Use
  `TURBOWASM_GUEST_LLVM_ROOT` for a separate LLVM with the Wasm backend
  and SJLJ support. LLVM 21.1.1 passed the 15 Metallic guest tests.
- The Linux MIR port needs `<stdarg.h>` before the MIR headers declare
  `va_list`. On macOS, Slate passes response files to the archiver. Set
  `TURBOWASM_MACOS_LLVM_AR` to `llvm-ar` and use Apple Clang for compilation.
- The database Component generator in `ci/` resolves its repository root
  one directory above the script. It reads the shipped WIT and fixture WAT
  from that checkout.
- The Windows MIR conformance runner exited with `0xc00000fd` in
  `br_table.wast` at the default process stack size. The spec runners
  reserve 8 MiB on Windows. `slate test --preset conformance --label conformance`
  passed all 12 tests with the pinned WABT and spec checkout. The Core 3.0
  MIR replay covered 63,970 commands with zero mismatches.
- Chttp 0.1.8 exposes the public Application lifecycle. The optional
  `http-guest-tests` fixture still calls the old engine lifecycle and fails
  compilation. The `guests` preset builds and stages the HTTP client example.

## Windows x64 locked SDK and database Component verification

The split-SDK restore can finish downloading packages and still fail at
vcpkg-cache release resolution if its process lacks `GH_TOKEN` or
`GITHUB_TOKEN`. With GitHub CLI already authenticated, use
`$env:GH_TOKEN = gh auth token` in the restore process without printing
the value. Use the locked restore in a fresh build location and load the
SDK and compiler roots written to `GITHUB_ENV` and `GITHUB_PATH` before the
build. The matching Windows x64 SDKs qualify the generated WAT and C Components
with `slate test --preset tests --filter turbowasm_database_sqlite`. Set
`TW_DB_COMPONENT_TOOLCHAIN_PATH` and `TW_DB_COMPONENT_C_PATH` in the parent
environment to run both generated fixtures.

The TurboDB 0.1.9 SQLite driver uses the ORM `max_columns` setting for
`SQLITE_LIMIT_COLUMN` during schema parsing. The inventory Component's
four-column query opened a five-column table and the lower setting
returned `OUTCOME_UNKNOWN` on the first write. Set the native limit to
cover the actual schema, then keep the guest result bounded by its
named projection, page bytes and row policy. The composed inventory
passes both SQLite tests with the native limit set to five.

## Slate 0.1.14 and the split SDKs

- The Windows LLVM-MinGW preset reads SDK paths from `.env`. The candidate's
  `vcpkgTriplet` is a literal identifier in Slate 0.1.14. An environment reference
  there is treated as a directory name. Keep the ABI triplet in
  `slates/Platforms.json` and select the restored payload with
  `VCPKG_INSTALLED_DIR`. Check the result with `slate doctor --preset release`.
- SaltsBase publishes `simd.h` and `native_io.h` at its include root.
  TurboWasm exposes headers with the same names. The third-party manifest
  declares Ninja copy tasks for the `salts/` include paths, with the installed
  SDK headers as inputs. TurboWasm's umbrella and WASINativeIO headers locate
  their adjacent TurboWasm headers before including Salts headers. The Release
  and Debug test presets exercise this layout.
- Chttp 0.1.6 exposes Application lifecycle and omits the engine lifecycle
  and route declarations from `http_server/http.h`.
  The opt-in `http-guest-tests` preset exposes that compile failure without
  binding to private symbols. The Chttp guest example uses the public client
  API. Migrating the server fixture requires a public Application-based
  fixture that preserves the existing timeout, drain, and no-replay checks.
- With SaltsCNet 0.1.20, Windows exit status `0xC0000135` on CNet tests
  indicated a missing DLL. The SDK's `cnet.dll` imports `salts_crypto.dll`.
  Stage both DLLs from the same `SALTSCORE_ROOT` through the CNet target's
  `runtimeBins`. The guest sockets, Preview1 CNet and WASI 0.2 CNet tests
  exercise loading from the staged paths.
- The Metallic build task takes its vendor source list from the same
  manifest that declares its Ninja inputs. Update `guest/module.json` when
  the local Metallic checkout changes. `slate test --preset guest-tests
  --label guest` verifies the command and Reactor paths plus the threaded
  CRT, filesystem, and sockets fixtures.

## CMeta 0.1.11 with Metallic C11

The published CMeta source revision compiles its existing 19-unit guest
subset with `guest/build_guest.py` in single- and multi-threaded profiles.
The source-based fixture uses the CMeta headers from the matching checkout.
Clang C11 syntax checks on all 21 units passed for 20 in both guest profiles.
The failing unit was `core_data.c`. The `-H` trace runs from
`cmeta/core_data.h` through `core/tstr.h`, `core/vstr.h`,
`memory/buffer.h`, and `threads/threads.h` to `threads/threads_types.h`.
That header includes `pthread.h` whenever `_WIN32` is absent.

The SaltsBase 0.1.11 buffer header declares only buffer types and operations.
Its implementation already includes the thread header for the native pool
locks. In an isolated header copy, replacing the public thread include with
`core/api.h` passed standalone native C11 and C++17 syntax checks. Removing
the public thread include also let Clang compile `core_data.c` to a Wasm
object. Its SaltsBase link requirements are `tstr_cmp`, `tstr_freep`,
`tstr_len`, and `tstr_new_len`. Linking the full guest target still requires
a guest-compatible string implementation.

SaltsBase `v0.1.11` did not configure for Metallic with Clang targeting
`wasm32-unknown-unknown` and CMake `Generic`. The required `FindThreads`
check failed its pthread probes before the `salts` target (`Salts::Core`)
could build. Core's default source selection includes its POSIX thread
backend. Independent C11 object builds against Metallic failed at
`pthread.h` for `core/src/tstr.c` and at `strings.h` for `core/sds/sds.c`.
Removing the public thread include alone does not provide the string
implementation needed by `core_data.c`.

Metallic's shared-memory profile supplies its own C11 thread API. The
existing `wasm/tests/guest/c11_threads.c` fixture compiled with Clang
using `-matomics` and `__METALLIC_THREADS__=1` without a `pthread.h`
dependency. The `guest` Slate suite passed all 15 targets. The SaltsBase
0.1.11 thread header also declares its own `thrd_t` and `mtx_t`, with
layouts different from Metallic's. A Core Wasm backend must select one
C11 provider and implement the remaining `sync_*` operations.
With only the buffer include corrected in a temporary header copy,
compiling `tstr.c` proceeded to the SDS dependency on `sys/types.h`.
The SDS declarations require `size_t` and signed `ssize_t`. Replacing
`sys/types.h` with `stddef.h` in a syntax-only probe left `ssize_t`
undefined. Adding Metallic's `stdio.h` made the declarations compile
and verified that its `ssize_t` is a signed 32-bit `ptrdiff_t` on wasm32.
The separate Core filesystem implementations use POSIX calls and also
consume `off_t` and `mode_t`.

The SaltsBase source refactor replaces SDS's private `ssize_t` with
`ptrdiff_t` from `stddef.h`. `tstr_split` now checks `PTRDIFF_MAX` before
converting the input length. The edited SDS header passes wasm32 C11
syntax checks with Metallic. The `debug-mingw` Slate formatting suites
pass against the edited Core. TurboWasm's selected SaltsBase 0.1.11 SDK
predates this change.

SDS uses `tolower` on unsigned bytes for Wasm case comparisons. Both
Wasm `tstr` comparison functions now delegate to SDS. The native paths
retain their CRT calls. The existing guest builder linked both SDS and
`tstr` comparison exports with the Metallic archive. Direct Wasm calls
verified case folding, ordering, bounded input, NUL and high-byte
handling. The `tstr.c` build used a temporary buffer header copy with
the pthread dependency removed. Metallic malloc's unrelated `strings.h`
include is inside its disabled `USE_BUILTIN_FFS` branch.

The SaltsBase source now includes `core/api.h` directly from `buffer.h`.
`buffer.c` retains the thread include for its pool locks and one-time
initialization. The native `debug-mingw` Slate suite passed all 121
targets. Using the updated Core headers and `tstr.c`/`sds.c` sources,
Metallic built all 21 CMeta 0.1.11 units and linked the existing command
fixture with `cmeta_tstr_cmeta_data` retained in both profiles. The
single-threaded fixture exited successfully via `turbowasm-run`.

Metallic's threaded header can be used from Clang C11 and C++17. Its
condition sequence uses Clang's named 64-bit atomic type so C++17 can
parse the declaration with `-pedantic-errors`, while the wasm32 C11
type matches the previous sequence representation. The four
Core-compatible fixed-width time entry points share the existing
Metallic wait paths. The guest suite covers invalid nanoseconds,
duration overflow and mutex reacquisition after a condition timeout.

## CMeta 0.1.12 and Metallic in a browser

Clang 21.1.1 accepted the 19 portable CMeta `v0.1.12` source files and both
guest fixture files with `--target=wasm32-unknown-unknown -std=c11
-pedantic-errors`. Build that subset from source with the Metallic headers.
The two remaining units, `core_data.c` and `fast_key.c`, require SaltsBase.

The single-threaded Reactor linked with `crt1-reactor.o`, the Wasm CMeta
archive and `metallic.a` has zero imports when it exports
`cmeta_metadata`, `cmeta_calls`, and the three `cmeta_object_*` functions
from [the existing fixture](wasm/tests/guest/cmeta.c). Call `_initialize()`
once per instance. Chrome loaded the module from an offline HTML page with
`WebAssembly.instantiate(bytes, {})` and passed cross-translation-unit
reflection, checked invocation, and ObjectRef open, read and release.

Adding the fixture's `cmeta_alignment` export retains the failure path in
`cmeta_data_temp_close`. That calls Metallic's `abort`, which imports
`wasi_snapshot_preview1.proc_exit`. Node instantiated this build with a
JavaScript import that throws with the exit status and verified the
512 aligned temporary allocations. Check the final module with
`WebAssembly.Module.imports` when changing the export list.

The [web build workflow](README.md#build-with-metallic-and-cmeta) builds this
profile. With the two source and LLVM paths configured, the zero-import
fixture can be built through the same command that builds application modules.

```powershell
slate exec web-wasm-sdk
slate exec web-wasm -- `
    --source wasm/tests/guest/cmeta.c --source wasm/tests/guest/cmeta_peer.c `
    --export cmeta_metadata --export cmeta_calls --export cmeta_object_open `
    --export cmeta_object_read --export cmeta_object_close --output out/web/cmeta.wasm
```

The web linker rejects an import section before replacing the requested output.
A build that exported `cmeta_alignment` failed at that check and preserved the
previous artifact byte for byte. On Windows, compiling the SDK while
`wasm-ld` was reading the old archive produced `WinError 5` during archive
replacement. Complete `web-wasm-sdk` before linking modules from the same
output directory. Slate 0.1.21 resolves `web-wasm-sdk` directly as a named
step in `web-wasm-example` and finishes it before linking the example.
