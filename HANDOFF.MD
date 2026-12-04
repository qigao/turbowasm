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

The browser workflow also builds with CMeta v0.1.13 from the published
source archive. All 81 CMeta source and header files under `cmeta/src` and
`cmeta/include` matched the commit recorded by the SDK lock. Released Slate
0.1.23 ran `web-wasm-example`. The resulting module had zero imports and
passed the field reflection and typed distance checks through JavaScript
`WebAssembly.instantiate`.

## Composing independently published Slate SDKs

Windows x64 direct import of the six v0.1.14-era upstream SDKs failed with
`runtime staging collision` at `libsalts.dll`. The manifests listed six
origins for the same filename with three distinct SHA-256 digests. The
release locks identify the archive bytes independently of their names.

Import producer manifests for SaltsBase SIMD, TinyTest and CSerde and use
Slate's vcpkg provider for MIR. The remaining cutover depends on upstream
packages built with Slate's `install.packageDeps` support. Those packages
retain exact dependency names and versions, publish each runtime at its
owner, and leave LLVM compiler runtime staging to the consumer toolchain.
Keep the published lock in use until the replacement SDKs have verified
release assets for the whole matrix. [CI details](docs/native-ci.md)

With the published lock and Slate 0.1.23 on Windows x64 LLVM-MinGW,
`slate build --preset tests`, `slate test --preset tests --label native`,
`slate install --preset tests --components runtime,dev` and
`slate test --preset guest-tests --label guest` passed. The native and
guest selections reported 248 and 15 passing targets. The separate
`http-guest-tests` fixture still requires the server-engine declarations
omitted by the locked Chttp 0.2.0 SDK.

Use a short checkout or restore root for Windows SDK qualification. The
vcpkg archive extraction under a deeply nested `out` directory failed while
writing a PostgreSQL Snowball header. The same locked restore completed
under `C:/wt/tw-sdk-014-pub` with the released vcpkg-cache helper.

When self-hosting Slate with SaltsUtils 0.1.14, link the released
`libjinja` and stage `libunicode` from the matching SaltsBase 0.1.15
SDK. Windows built and installed the first Slate stage successfully, then
the installed executable exited with `0xc0000135`. Reading the Jinja
DLL's imports identified `libunicode.dll`. With that runtime staged,
Windows x64 completed the second self-host stage and Slate's native
qualification, and the repacked CLI built the SaltsBase SDK.

## Using linked release packages with Slate 0.1.26

The foundation and service declarations follow TurboMedia's `provider.path`
layout and import the upstream names directly. CNet's shared package exposes
NativeIO headers, but the WASI CNet adapter calls NativeIO functions and
declares `native_io` as a link dependency. SaltsBase 0.1.17 supplies the
coroutine implementation in `salts` and declares it in `coro/coro.h`.

The Windows and Android toolchains stage compiler runtimes from the locked
SaltsBase SDK. The regex package names those same files, and Slate rejects a
second staging origin for their destination. TurboDB 0.1.12 retains custom
root providers for ORM and Tedis because its published metadata still
lists bundled Salts runtimes.

Verified all seven native lock profiles and their 28 imported manifests
per profile. On Windows LLVM-MinGW, the complete `tests` build, 248 native
tests, 15 guest tests and the runtime and dev installation passed.
`slate exec web-wasm-example` built with the CMeta 0.1.15 source; Node
instantiated the resulting module with zero imports and verified reflection
and typed invocation.

## TurboDB 0.1.13 package imports

The TurboDB release manifest and successful producer run 47243639108 match
the archives locked for all seven TurboWasm profiles. The archives export
`tedis` and `turbo_orm` as shared Slate packages. Their metadata uses exact
Salts and CMeta package versions and keeps the database runtime files with
their respective packages.

Windows x64 restored the SDKs through `ci/restore-sdk.py`. Published Slate
0.1.26 passed the full `tests` build, 248 native tests, and the runtime and
dev installation. The `guest-tests` preset passed its 15 guest tests.
Slate commit `449a14a` generated the `tests` graph with strict provider
validation. The installed Tedis, ORM, Salts, DataBind and compiler runtime
DLLs matched the digests of the SDKs that provide them.
