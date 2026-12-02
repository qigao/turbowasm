# TurboWasm portability and embedding boundary

TurboWasm keeps the installed Runtime core independent of direct desktop OS
APIs. The portable baseline is C11 plus the explicitly linked Salts SDK
capabilities.

## Runtime baseline

`turbowasm` requires:

- a C11 compiler and standard integer/size types;
- the hosted C memory/string subset currently used by Runtime
  (`malloc`, `calloc`, `realloc`, `free`, `memcpy`, `memmove`,
  `memset`, `memcmp`);
- `Salts::CMeta` and `Salts::SIMD` as public semantic/SIMD dependencies;
- `Salts::Coroutine` and `Salts::Platform` only as private Runtime
  implementation dependencies;
- `libm` on Unix-like targets where the toolchain separates it.

The Runtime source does not directly include Win32, pthread, POSIX file, socket,
`mmap`, or `VirtualAlloc` APIs. Platform-heavy services are carried by Salts
or by optional TurboWasm adapter targets.

Runtime heap allocation is centralized behind `turbowasm_runtime_config`.
The default allocator delegates to the hosted C heap, while embedded callers
may provide allocate/reallocate/deallocate callbacks. Policies can cap borrowed
module size, any single Runtime allocation, each owned linear memory, and each
owned table. Aggregate budgets can be implemented by state held in the caller
allocator context. Module-derived instances and restartable executions inherit
the module policy; imported memories/tables retain their provider policy.

## Optional target boundary

| Target | Extra host dependency | Runtime required? |
| --- | --- | --- |
| `turbowasm` | Salts CMeta/SIMD; private Coroutine/Platform | yes |
| `turbowasm_wasi` | Runtime only | no |
| `turbowasm_wasi_host_fs` | private `Salts::Core` root-relative filesystem capability | no |
| `turbowasm_wasi_littlefs` | externally supplied littlefs source | no |
| `turbowasm_cflow` | `Salts::CFlow` | no |
| `turbowasm_native_io` | `Salts::NativeIO` | no |
| `turbowasm_wasi_native_io` | WASI + NativeIO adapters | no |
| `turbowasm_wasi_threads` | `Salts::CFlow` + private Platform | no |
| MIR backend | external MIR package/cache | no; not exported by Runtime |

No native fd/HANDLE, MIR type, littlefs type, or NativeIO/CFlow implementation
type enters the public `turbowasm` ABI.

## Interpreter-first embedded profile

The Android Slate presets build the interpreter, host adapters and command-line
tools with NDK Clang. The CI jobs cross-build and stage both ARM64 and x64 at
API 26. MIR, littlefs and target test executables are outside these presets.
Android device execution requires a separate run. [Native CI](native-ci.md)

## Tools and tests

Developer tools and conformance tests may use host stdio, filesystem or OS
setup APIs. The runtime target keeps those dependencies in host adapters.

The DataBind CMeta adapter-plan generator is also tooling-only. The checked
Preview1 plan is plain C11 data; normal Runtime/WASI consumers do not link
SaltsUtils/DataBind.

## Host services and unsupported scope

Host services are capability opt-ins. A build that omits an adapter does not
implicitly gain that host service.

- filesystem access requires a WASI filesystem provider; the generic WASI
  target has no ambient host filesystem access;
- async host I/O requires the optional NativeIO bridge;
- WASI threads require the optional threads adapter;
- MIR is optional and restartable execution remains interpreter-based;
- memory64, WebAssembly GC, and the Component Model are not part of the current
  completed Runtime surface.

## Dependency acquisition

Slate consumes ABI-matched installed SDKs. CI verifies every required
archive against the locked release metadata. Driver, target platform and
vcpkg triplet come from the selected toolchain. [SDK lock](../ci/sdk-lock.json)
