# Native CI qualification

The workflow restores the locked compiler and SDKs, builds the full Slate
graph, runs native tests on the desktop runners, and stages `runtime,dev`.
Android x64 and ARM64 use NDK Clang on a Linux x64 host for API 26. Their
qualification covers the cross-build and SDK installation. [CI matrix](../.github/workflows/ci.yml)

The lock identifies Slate 0.1.26, vcpkg-cache 0.1.9, SaltsBase 0.1.17,
CMeta 0.1.15, SaltsUtils 0.1.16, SaltsCNet 0.1.29, CHttp 0.2.3 and
TurboDB 0.1.13. The restore action verifies each archive and release
manifest against its SHA-256 and size. It uses the shared vcpkg-cache
restore helper for installed ports and the Windows LLVM-MinGW compiler.
[SDK lock](../ci/sdk-lock.json)

Slate imports the foundation and service SDKs by their published package
names. The package manifests supply the link inputs, runtime files and
exact versions of transitive dependencies. The Windows and Android
toolchains stage their compiler runtimes from the locked SaltsBase SDK so
that Slate sees the same source paths as the imported SaltsBase packages.
[SDK imports](../third_party/module.json)

TurboDB supplies the `tedis` and `turbo_orm` package manifests. Those
manifests declare their Salts and CMeta dependencies by published package
name and exact version, so Slate stages each shared library from the SDK
that provides it. To roll back the migration, revert the consumer
manifests and lock together and use a fresh build directory.
[TurboDB targets](../third_party/turbodb.json)

Linux x64 and ARM64 use `littlefs`, Windows x64 and macOS ARM64 use
`tests`, and Windows ARM64 uses `windows-arm64-tests`. The internal
[MIR backend](../wasm/module.json) declares its `mir-jit` vcpkg dependency
and is qualified on profiles with a published MIR port. The macOS runner
uses Apple Clang and selects `llvm-ar` from its Homebrew LLVM 18 toolchain
through `TURBOWASM_MACOS_LLVM_AR`. Desktop jobs run
the `native` label. The Linux x64 job also runs the `mysql-live` and
`redis-live` labels against disposable loopback services. It builds a
separate `asan-ubsan` graph for the `database-sanitizer` label and the
instrumented Redis gate. The job saves Slate logs and generated database
Components as diagnostics. [Native workflow](../.github/workflows/native-build.yml)

Spec conformance and WASI 0.2 fixture regeneration use separate workflows.
Metallic guest tests have their own local preset. [Spec conformance](../.github/workflows/conformance.yml) · [Fixture regeneration](../.github/workflows/wasi02-fixture-generator.yml)

The two previous build descriptions had diverged on database source lists,
Component fixtures and platform test registration. The Slate graph now owns
the module lists, test selectors and installed SDK metadata. To roll back the
build tooling, use the previous revision with its matching dependency lock
and a separate build directory.
