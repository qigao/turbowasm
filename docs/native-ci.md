# Native CI qualification

The native workflow builds the complete configured graph, runs formal CTest on
native desktop runners, and installs the SDK. Android x86_64 and arm64-v8a are
cross-built and installed; no device execution is claimed. Windows uses
LLVM-MinGW, Linux/macOS use the runner Clang. MIR is selected only for the
desktop platforms covered by its published port contract; Windows ARM64 and
Android use the interpreter profile. No installed-consumer project is run.

SDKs are restored from the immutable stable-release asset inventory in
`cmake/ci/sdk-lock.json`: SaltsBase 0.1.11, CMeta 0.1.12, SaltsUtils 0.1.11,
SaltsCNet 0.1.22, CHttp 0.1.8, TurboDB 0.1.8; vcpkg-cache 0.1.9. The shared curl transport
verifies the exact archive and producer manifest bytes against the lock's
SHA-256 and size. Lock creation independently verifies the published release
asset metadata, release target commit and successful producer run; the
consumer does not impose a common JSON schema on different SDK publishers.
Native toolchain selection is architecture-specific. No Mono or floating Salts packages.

The required CI matrix is Linux x64/ARM64, Windows LLVM-MinGW x64/ARM64,
macOS ARM64, and Android x64/ARM64 (seven profiles). Intel macOS is outside
the required CI and release qualification scope; no Intel support is claimed.
No ARM64 SDK substitution or continue-on-error.
Android device tests and the previously optional Metallic guest qualification
are separate work; this native CI does not claim their execution.

WASI02 fixture generation and Core 3.0/spec conformance remain separate
workflows. The source relocation changed the fixture input to
`wasm/tests/wasi02/fixtures/src`.

The Android command runner uses `clock_gettime(CLOCK_REALTIME)` at API 26;
other hosts retain `timespec_get(TIME_UTC)`. Both preserve the existing WASI
realtime nanosecond conversion and error contract.
