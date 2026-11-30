# Native database capabilities for TurboWasm

Status: proposed, design review only. Tracking: #440. Baseline: TurboWasm v0.3.1
(`68df0b0b`), TurboDB v0.1.4 (`42f052a9`). No database adapter is implemented
or qualified by this document.

## 1. Goal and architecture

Untrusted application modules (including TurboP2P applications) can persist
local data, query relational services, and use Redis without raw host credentials,
file paths, driver modules, native pointers, or unrestricted sockets. The host
chooses capabilities; the guest never chooses native backends or connection URLs.

```text
WASM application -> guest SQL / Redis SDK -> core turbodb:db imports
                                      |-> future WIT component resources
  TurboWasm::Database (provider-neutral capability and owner)
                       -> native TurboDB adapter
                         |-> Orm::C + trusted SQLite driver (local file)
                         |-> Orm::C / MySQL driver (CNet + Crypto)
                         |-> TurboDB::Redis (TEDIS + NativeIO + CFlow)
                       -> existing host owner / scheduler / bounded worker lanes
```

Proposed implementation: a database capability module with public host header,
private resource/operation/policy code, guest C wrappers, and colocated formal
tests; a separate concrete adapter target composes the released TurboDB SDK.
The final package/target names are settled in #441/#442 after inspecting exports.
Runtime and Component remain database-neutral; no TurboDB transitive dependency
on TurboWasm::Runtime. The embedding host explicitly registers a capability.
Use existing resource/allocator/wait primitives, not duplicate OS, scheduler,
ORM, VFS or wire-protocol implementations. No feature-probe jobs or fallback
providers. Compose real modules in the native integration graph; use BUILD_TESTS
for formal tests.

Alternatives: SQLite compiled inside WASM needs a durable VFS (sync, truncate,
locking, recovery, WAL); existing WASI FS does not qualify these. Running database
protocol clients in WASM would duplicate driver/auth/TLS code and grant network
capabilities. Both remain possible separate projects, not this epic. PostgreSQL
may later reuse the SQL projection; Redis is not a relational SQL backend.

## 2. Verified upstream contracts

| Existing public contract | Design use / constraint |
| --- | --- |
| [TurboWasm link.h](https://github.com/qigao/turbowasm/blob/v0.3.1/wasm/include/link.h) | Host import registration, protected memory32/64 copies and resumable host waits; no guest pointer survives a native operation. |
| [execution.h](https://github.com/qigao/turbowasm/blob/v0.3.1/wasm/include/execution.h) | Owner-thread execution, pending wait identity, completion records status only, explicit resume; destruction interrupts retained callback. |
| [cflow.h](https://github.com/qigao/turbowasm/blob/v0.3.1/wasm/include/cflow.h) | Existing CFlow admission and deadline composition, not proof of a DB wait bridge. |
| [orm_runtime.h](https://github.com/qigao/turbodb/blob/v0.1.4/orm/include/orm/orm_runtime.h) | Explicit absolute driver module path, canonical manifest ID, bounded runtime, leased connections, checked close. |
| [orm.h](https://github.com/qigao/turbodb/blob/v0.1.4/orm/include/orm/orm.h) | Named-template raw query/bind; transactions; bounded materialized results; nontransactional typed async flows require a row shape and scheduler. |
| [SQLite async worker](https://github.com/qigao/turbodb/blob/v0.1.4/orm/backends/sqlite/async.c) | Serialized worker and interrupt; rejects active transaction/cursor. Cannot assume async transaction support. |
| [MySQL async source](https://github.com/qigao/turbodb/blob/v0.1.4/drivers/mysql/session_async.h) | CNet caller-driven progress; WAIT is not terminal, input borrow lasts until metadata or destroy; close must drain. |
| [MySQL transaction](https://github.com/qigao/turbodb/blob/v0.1.4/drivers/mysql/session_transaction.h) | Owner-affine transaction, destroy active result source before next command or terminal action. |
| [Redis pool](https://github.com/qigao/turbodb/blob/v0.1.4/drivers/redis/redis_pool.h) | Scheduler-affine fixed capacity, one lease per command stream, explicit waitable, cancel and destroy. |
| [Component Model](https://github.com/qigao/turbowasm/blob/v0.3.1/wasm/include/component.h) | Existing own/borrow and retained call contracts; generic DB host registration still needs verification; #404 tracks imported resource ownership. |

TurboDB v0.1.4 has matching release profiles for all seven current TurboWasm
platforms. Actual package exports, runtime libraries, plugin leases and upstream
dependency lock compatibility must be validated before integrating. MySQL links
CNet/Crypto; Redis links Core/CFlow and uses its NativeIO runtime. SQLite uses the
native engine and its own storage semantics.

## 3. Host policy, admission and quotas

Install one immutable capability configuration per instance before publication.
It is copied/retained by the capability owner, not read from guest memory after
admission. A shared host registry may own native drivers and pools, but instance
resource tables and policy are isolated. No global singleton.

Example (illustrative host configuration; not a released parser or ABI):

```json
{
  "aliases": {
    "local": {"driver": "sqlite", "host_file": "host-managed-app.db",
              "templates": ["item.get", "item.put"], "transactions": true},
    "orders": {"driver": "mysql", "credential_ref": "host:orders-read",
               "templates": ["order.by-id"], "transactions": false},
    "cache": {"driver": "redis", "credential_ref": "host:cache",
              "commands": ["get", "set", "del", "exists", "hget", "hset"]}
  },
  "limits": {
    "connections": 4, "transactions": 2, "cursors": 4, "operations": 8,
    "request_bytes": 65536, "result_bytes": 1048576, "total_host_bytes": 4194304,
    "columns": 32, "rows": 1024, "redis_arguments": 16,
    "transaction_deadline_ms": 10000, "operation_deadline_ms": 3000
  }
}
```

Values are illustrative defaults for review; every production policy has finite
positive limits for admitted resources and bounded aggregate work. Zero disables
a grant. Also cap queued work, parameters, each string/blob, Redis reply depth and
items, cursor idle time, connections per host, native DB work/time and file usage
where supported. Account before admission; keep charges until storage/lease is
actually released. Wasm instruction fuel does not bound native SQL CPU, disk or
network work. Apply driver/server role limits and statement deadlines, not
unrestricted native work. Do not claim hard cancellation for an uninterruptible
filesystem operation.

SQL policy: guest names a host-installed operation template, supplies typed
bound parameters, and optionally names its own transaction handle. Host owns
the SQL string, parameter/result schema, read/write class, permitted aliases,
transaction permission, and backend read-only identity. Do not concatenate
guest strings into SQL identifiers or use lexical SQL inspection as authorization.
Raw SQL, DDL, attach, arbitrary PRAGMA, dynamic plugin load and arbitrary DB paths
are not admitted in the initial scope. Trusted schema creation is host-only.

Redis policy: grant a small explicit command enumeration with exact argument
count/key positions, not an arbitrary command string. For single-key commands
construct keys using a host-assigned tenant/app/alias namespace with injective
length framing; field and value are counted bytes, not C strings. Deny AUTH,
SELECT, CONFIG, EVAL, KEYS, SCAN, arbitrary multi-key commands and scripts.
No credentials in logs, exceptions, guest payloads or config returned to guest.
Use host-side redacted audit IDs, backend status category and terminal outcome.

## 4. Proposed Core Wasm import contract

One shared import module `turbodb:db`; `db/sql.h`, `db/redis.h` and
`db/types.h` wrap these operations. These names/signatures are design targets,
not existing symbols. No version negotiation or parallel legacy ABI. Guest
memory index 0 in the first implementation; use i64 unsigned offsets (wasm32
wrappers widen) and checked lengths; qualify memory64 separately. Numeric
resource IDs are opaque unsigned i64, never addresses.

```text
submit(opcode:i32, owner:i64, request_addr:i64, request_len:i64)
  -> (status:i32, operation:i64)
poll(operation:i64) -> (status:i32, state:i32)
await(operation:i64) -> (status:i32, state:i32)
receipt(operation:i64) -> (status:i32, outcome:i32, byte_count:i64)
read(operation:i64, offset:i64, dst:i64, capacity:i64)
  -> (status:i32, copied:i64)
take_resource(operation:i64) -> (status:i32, resource:i64)
cancel(operation:i64) -> status:i32
drop(operation:i64) -> status:i32
```

Use multi-result scalars to avoid publishing handles through unchecked output
pointers. `submit` validates and copies the entire request, authorizes, reserves
operation/owner/result budget, and admits at most one native execution. On
rejection returns status and zero handle; never issues effects. Accepted work may
complete before await. `poll` never drives unbounded work. `await` checks
can_wait, parks through the existing host wait and returns state after resume;
no implicit execution restart. Non-resumable await returns UNSUPPORTED; it must
not re-submit. Host integration must guarantee admission can be serviced even
when a guest stops awaiting. `receipt` is terminal-only. `read` copies at most
capacity from immutable result storage after checking the entire actual range,
returns copied bytes and never changes a cursor or replays a command. A failed
copy leaves the result readable. Resource ownership transfer is scalar and
exactly once; an untaken result retains its resource. `cancel` requests
cancellation, not proof of rollback; `drop` only after terminal, and releases
untaken resources with checked drain. Explicit resource CLOSE is a submitted
operation; never block or free an active owner implicitly.

Operation families (opcode and status numeric assignments, exact structs and
golden byte fixtures finalized in #441 before public implementation):

| Operation | Owner | Request payload | Terminal result |
| --- | --- | --- | --- |
| OPEN_SQL / OPEN_REDIS | 0 | alias | connection/session handle |
| BEGIN | connection | requested isolation | transaction handle |
| EXECUTE | connection or transaction | template, typed parameters | affected rows |
| QUERY | connection or transaction | template, typed parameters | bounded cursor handle |
| FETCH | cursor | max rows | metadata/typed row batch, EOF |
| COMMIT / ROLLBACK | transaction | empty | terminal receipt |
| REDIS_COMMAND | Redis session | enumerated command, counted arguments | typed reply |
| CLOSE | resource | empty | terminal receipt |

Owner and opcode kinds are checked before provider invocation. One active
operation per connection/transaction/cursor unless provider explicitly supports
a different tested contract. A live cursor pins the query/connection/transaction.
In M2 materialize at most configured rows/bytes using ORM bounded result API;
cursor fetch slices the retained snapshot. FETCH failure after producing a batch
does not advance again; read the operation result or drop it explicitly. M3 may
add bounded incremental native cursors within the same guest contract.

Request/response encoding: little-endian fixed-width integers, length-prefixed
UTF-8 names/strings (validate UTF-8 and alias/template name grammar), arbitrary
counted blobs. Value sequence begins with u32 count followed by values encoded
as u8 kind + u32 payload byte length + payload. Proposed tags: null=0 (zero
bytes), bool=1 (one byte 0/1), i64=2, u64=3, f64=4 (eight bytes each), text=5,
blob=6; distinguish null and empty. Reject unknown tags, invalid fixed lengths,
overflow, excess counts, trailing bytes and unrepresentable native types.
SQL metadata is count + counted names/kinds; rows are count + value sequences.
Redis replies use bounded explicit nil/integer/blob/text/error/array kinds with
depth and item budgets, preserving binary values and nil/empty distinction;
unsupported reply types fail explicitly. No raw CMeta pointer, ABI layout,
C struct padding or provider pointer is serialized. #441 owns the complete
canonical layout and numeric table, and #442/#444 own backend-specific mappings.

API status (invalid handle, policy denied, limit, unsupported, pending, wrong
state, memory trap, etc.) is distinct from operation outcome. Pending states
include queued/running/waiting/cancel-requested; terminal outcomes distinguish
success, known failure/no effect, confirmed cancellation, and
OUTCOME_UNKNOWN (e.g. commit reply lost, mutation may have been applied).
Never report a write as failed-with-no-effect unless provider evidence supports
that statement; if effect uncertainty exists preserve it even on cancel.
No automatic retry. Connection failure can invalidate all dependent resources.
Use stable sanitized guest error categories, native detail host-side only.

## 5. Ownership, progress, and shutdown

Each host capability owner allocates non-reused resource/operation tokens within
its lifetime (checked counter, fail on exhaustion), records instance identity,
kind and parent lease, and checks the caller instance on every import. Lookup is
bounded by table limits. Same numeric values in unrelated capability domains
must never resolve to another instance's resource; identity validation is not
based on secrecy of a token. Completion identity includes owner + operation
generation, never a native pointer from guest memory. No resource publication
before admission succeeds. No reuse before drain, no callbacks while holding
table locks, no borrowed guest data in native I/O.

```text
FREE -> RESERVED -> ADMITTED -> RUNNING / WAITING -> TERMINAL -> DROPPED
                       |                |
                       +-- cancel requested -> cancel/drain -> terminal
```

Only the host owner mutates capability state. Copy input before native work;
worker completion returns owned bounded result and status to owner. If completion
arrives before wait registration, latch terminal state and consume it when
await starts; otherwise match the exact Runtime host-wait identity and use
execution_complete_host_wait, then resume on execution owner. Duplicate/late
completion cannot deliver into a retired operation. No native thread enters
Wasm or resumes its retained stack. Retained callback interruption requests
cancel; retain independent operation/lease until terminal drain. Do not free
provider storage just because guest execution was destroyed.

Use existing CFlow scheduler/executor and NativeIO progress. For SQLite use
a bounded serialized connection lane for synchronous connect/transaction/commands
and materialized queries; use the existing ORM async flow for appropriate
nontransactional typed queries only. MySQL nontransactional asynchronous typed
queries can reuse ORM flow with row shape; a native prepared async source is
an alternative if explicitly selected, not fallback. Its public WAIT contract
requires the caller to progress it; do not invent a NativeIO waitable not exposed
by the API. For synchronous transaction/control methods schedule on a bounded
owner lane without changing an active session's owner thread. If a required
upstream waitable/async control API is absent, track and qualify it in TurboDB
before relying on it. Redis pool operations and stream steps are scheduler-affine;
arm existing CFlow waitables and keep leases until terminal/destroy. No busy wait,
duplicate scheduler, implicit retries or raw blocking DB call on the Wasm owner.

Shutdown: stop admission; cancel/drain pending operations on their owners; release
retained results and cursors; roll back known-active transactions, resolve or
record uncertain terminal outcome; checked close/release connections and Redis
leases; release runtime/driver modules after dependents; retire capability.
On BUSY preserve owner/lease for retry by host teardown policy, do not discard
a live callback. Keep an explicit bounded quarantine for undrained operations;
do not publish capacity as free while native work is alive. Fail host shutdown
according to existing fail-fast contract if drain cannot be established.

## 6. Component projection and qualification

Core ABI first, with compiled real guest fixtures (not just C mock calls). Later
WIT uses application-owned SQL and Redis interfaces with own/borrow connection,
transaction, cursor and pending operation resources plus typed values; not a
standard WASI database interface. Verify public generic capability import
registration and per-exec nominal resource ownership (#404); do not make WIT a
second DB implementation. Metallic C11 guest SDK remains unqualified in v0.3.1;
use pinned compiled Wasm fixtures until separately verified.

| Stage | Issue | Acceptance gate |
| --- | --- | --- |
| M1 | #441 | deterministic provider + real guest; ABI, limits, policy, hostile memory, wait/cancel/drain |
| M2 | #442 | native SQLite file persistence, named queries, typed rows, transaction and isolation tests |
| M3 | #443 | MySQL parameterized requests, bounded cursors, transactions, real disposable server and lost reply |
| M4 | #444 | Redis allowlist and namespace, pool pressure, binary replies, real disposable server and cancellation |
| M5 | #445 | multi-instance lifecycle, mixed providers, faults and shutdown; sanitizers where supported |
| M6 | #446 | WIT projection, SDK package and full seven-profile gate |

Security and ownership are acceptance criteria in every slice, not deferred
until M5. Native desktops run formal CTest with real WASM and SQLite; real
MySQL/Redis service integration on Linux CI, with portable deterministic
transport/provider tests on other desktops. Run interpreter and supported MIR
variants; Windows ARM64 interpreter, Android x64/ARM64 cross-build/install only.
Linux x64/ARM64, Windows LLVM-MinGW x64/ARM64, macOS ARM64, Android x64/ARM64.
No Intel macOS, MSVC, Mono, installed-consumer or probe tests. Validate exact
release SDK locks/digests and driver module path/lease; do not ship native
credentials. Publish package manifest with source SHA, dependency family,
platform/compiler, actual CTest evidence and scope limitations. No performance
claim until measured; measure bounded row transfer, native vs guest overhead,
queue delay and cancellation drain. Benchmarks separate from BUILD_TESTS.

Rollback: keep the embedding host on the preceding qualified release and omit
the capability registration; guests importing it fail link/admission, not
silently use another database. Do not change Runtime ABI or native database
storage format for this adapter.

## 7. M1a private wire admission slice (#441)

The private implementation `wasm/src/database_wire.{h,c}` pins request opcode
and value numbers, checks canonical little-endian requests and performs
allocation-free admission against host policy. It is not installed; no
production `turbodb:db` import or provider operation exists yet.

| Opcode | Value | Exact payload (u32 and all lengths little-endian) |
| --- | ---: | --- |
| OPEN_SQL | 1 | counted name |
| OPEN_REDIS | 2 | counted name |
| BEGIN | 3 | u32 isolation: default=0, read-uncommitted=1, read-committed=2, repeatable-read=3, serializable=4 |
| EXECUTE | 4 | counted template name, u32 count, typed values |
| QUERY | 5 | same as EXECUTE |
| FETCH | 6 | u32 nonzero row count |
| COMMIT | 7 | empty |
| ROLLBACK | 8 | empty |
| REDIS_COMMAND | 9 | u32 command, u32 argument count, counted byte arguments |
| CLOSE | 10 | empty |

Counted bytes are u32 length then bytes. Names must match
`[a-z][a-z0-9_-]*(\.[a-z][a-z0-9_-]*)*`; nonempty, exact match, no NUL.
Value tags are null=0, bool=1, i64=2, u64=3, f64=4, text=5, blob=6;
fixed sizes are enforced, UTF-8 is strict, NUL in counted text is not a
terminator. Redis commands GET=1, SET=2, DEL=3, EXISTS=4, HGET=5, HSET=6
have exact arity 1,2,1,1,2,3 respectively; first argument is a nonempty
logical key. Host owns the namespace transformation (later M4).

Status: OK=0, INVALID_REQUEST=1, DENIED=2, INVALID_HANDLE=3, LIMIT=4,
UNSUPPORTED=5, PENDING=6, WRONG_STATE=7, BUSY=8, OUT_OF_MEMORY=9.
Outcome: SUCCESS=1, FAILED_NO_EFFECT=2, CANCELLED_NO_EFFECT=3,
OUTCOME_UNKNOWN=4 (terminal receipt implementation pending). The decoder
does not allocate, invoke a provider, or publish a partial request. OOB
guest-memory errors propagate Runtime trap status, never a fake database
success. Limits and authorization precede external effects. Each SQL template
has an explicit operation mask and parameter tag masks; no implicit casts.
The guest copy boundary compares the live opaque instance identity, because
the Runtime host call exposes a transient facade, not the original C handle.

Formal tests use a checked-in 129-byte freestanding guest compiled from
`wasm/tests/fixtures/database_admission.c`, actual import calls plus direct
golden byte tests. The import module `fixture:db` exists only in the test;
its resolved owner identities are fixture data, not a production handle table.
M1b must copy and validate policy ownership, reserve resource/operation
capacity, own staged bytes, implement generation-safe handles, actual submit,
terminal receipts, await/cancel/drain and resource transfer. Do not connect
native TurboDB providers or claim #441 complete before those tests pass.

## 8. M1b1 private lifecycle core (#441)

The manager preallocates resource and operation tables, copies policy names,
templates and parameter masks, and reserves fixed request/result bytes per
operation within one aggregate logical host-byte budget. All resource capacity
counts include reserved, held, live and quarantined resources. The owner thread
is the only mutator; there is no scheduler or provider invocation in this slice.

- Submit accepts a host-owned snapshot, validates it, and reserves its operation
  plus prospective resource before dispatch. Start is a one-time transition
  from ADMITTED to RUNNING and returns a private provider work view.
- IDs are monotonically allocated in the capability domain, not slot indexes;
  an old completion cannot target a reused slot. Cross-instance checks belong
  to the later import bridge, which must authenticate every operation.
- A transaction or cursor pins its parent. A connection with a live child or
  pending operation rejects conflicting work. Successful begin/query reserves
  a held resource that transfers exactly once.
- Cancellation before start is known no-effect. Cancellation after start only
  requests provider notification once; no quota or owner is released until
  terminal completion. An unknown outcome quarantines owner and ancestors;
  only explicit cleanup remains admissible. Successful commit/rollback/close
  consumes the owner only with provider drain proof.
- A terminal result is immutable and bounded. Reads are repeatable and never
  replay provider work. A terminal operation holding an untaken resource cannot
  be dropped until the host drains it and confirms disposal. The guest must
  never be able to invoke that confirmation directly.
- Stop closes business admission but allows cleanup CLOSE; destroy returns BUSY
  while any resource or operation remains. All hot-path allocations are made
  during initialization. Tests inject initialization allocation faults and
  assert that no later allocation is required.

The private lifecycle test exercises deterministic provider transition inputs,
including reservation exhaustion, copied request and policy, duplicate/stale
completion, transaction/cursor dependency, uncertain outcome, cleanup and
allocation failures. This does not yet qualify provider dispatch, native driver
cancellation, actual guest submit/await/read/drop imports or owner-affine
completion routing. Those are M1b2 and later native backend slices.

## 9. M1b2 private Core import bridge (#441)

`database_bridge.{h,c}` composes the existing admission and lifecycle core
with the eight proposed Core imports. The adapter is internal, not installed.
An owner initializes it with immutable copied policy and nonblocking
provider start/cancel callbacks. Registration precedes instantiation; the
owner explicitly binds the resulting live instance. Before binding (including
module start) and after stop, all imports deny access. Every import checks the
live opaque instance identity before reading memory, looking up handles or
dispatching. The embedding host must preserve the bridge, provider and instance
lifetime contract; a new instance requires a new bridge.

Submit copies protected guest memory into precharged scratch, then transfers
a snapshot into reserved manager storage. It dispatches exactly once. The
provider may complete inline or post a terminal receipt to the same owner.
No provider callback may block the Wasm owner, reenter guest code or retain
a guest pointer. The bridge charges its scratch and metadata against the same
host budget. Read copies immutable result data through the protected runtime
memory API; a trap cannot replay or consume a result.

Pending await is allowed only in an execution resumed through the bridge
owner entry point. The exact execution identity and Runtime generation-tagged
wait are retained until resume/unwind. Owner completion records a receipt;
wake verifies the matching execution/wait and records the Runtime completion
without running guest instructions. A completion before await returns
immediately. Destroying a suspended execution sends one cancellation
notification and unwinds its callback; native operation storage remains
owned until terminal drain. Stop denies guest work; after executions,
instances and linkers are destroyed, detach gives trusted host cleanup access
to the manager. Destroy remains BUSY until resources are drained. A complete
automatic shutdown enumerator, scheduler integration, native providers and
installed guest SDK are follow-up gates.

A Core Wasm fixture implements all eight exact multi-result signatures plus
memory read/write instructions. The deterministic provider test covers
unbound and wrong-instance denial, copied requests, missing imports,
completion before and after await, exact wake, repeat/invalid completions,
cancellation, guest output OOB followed by successful retry, quarantine
and explicit close, suspended execution destruction and late terminal drain.
Register interpreter and actual MIR variants in the normal formal CTest graph.
Native driver effects remain outside this slice.

## 10. M1b3 checked discard and owner-driven shutdown (#441)

Guest drop of a terminal operation with an untaken resource now relinquishes
the original result and starts a separate asynchronous native CLOSE in the
same preallocated operation slot. It never requires spare operation capacity.
The guest keeps its operation token; the provider receives a fresh dispatch
token. A late business completion cannot finish disposal. Poll/receipt now
refer to cleanup; repeat drop returns PENDING until a terminal receipt, then
OK consumes a successful cleanup. Failed/unknown cleanup returns WRONG_STATE
and retains its receipt and unpublished resource. Take and cancellation of
discard are forbidden; interruption may unwind await but cannot cancel cleanup.
Uncertain disposal quarantines ancestors without publishing the held resource.

The host stops admission, destroys any retained execution and guest instance
and linker, then detaches. One call to shutdown_step makes at most one
provider start/cancel action. CANCEL requests cancellation once; WAIT means
drive the existing provider/scheduler and deliver terminal completion on the
owner, not spin. After all admitted business drains, terminal receipts are
retired with their outcome (the host records uncertainty), held results are
disposed, and native resources close leaf-first. A transaction CLOSE must
roll back known-active work and drain its native identity; never retry an
unknown COMMIT. CLOSE failure preserves its cleanup identity and receipt.
BLOCKED stops automatic cleanup, including repeated steps; explicit trusted
host recovery may confirm an independently drained held resource or failed
shutdown close. It cannot forge success or retry business work. Checked
destroy remains BUSY until every operation and resource is retired.

No new scheduler, public header, driver API, or host-path allocation is
introduced. The existing Core WASM fixture tests one-slot discard, inline and
deferred disposal, stale business completion, forbidden take/cancel, unknown
disposal, shutdown with live connection/transaction/cursor and held result,
one-shot cancellation, child-before-parent close, sticky failed close, explicit
host drain proof and late completion. Interpreter/MIR tests use the same
formal CTest graph. Native providers must still supply actual cancellation,
rollback, deadline and drain guarantees; CFlow integration and the released
database SDK are later gates.

## 11. M1c1 native serial worker and owner completion mailbox (#441)

`database_worker.{h,c}` is the private dispatch adapter for synchronous,
thread-affine native database operations. It uses the released CMeta CFlow
serial Executor and its bounded typed event Mailbox; it introduces no custom
thread pool or scheduler. One dedicated lane per adapter retains native
connection/transaction/cursor affinity. This is the blocking-native backend
path (e.g. SQLite and synchronous transaction control), not a replacement
for the existing asynchronous MySQL/Redis progress APIs.

The worker has fixed operation slots and result reservations; its own
logical byte budget and CFlow fixed queue/mailbox capacities are charged
separately from the bridge/manager budget. Each slot owns one completion
mailbox position. Submit copies the work descriptor, not guest memory:
the manager pins its request snapshot through terminal receipt. Executor
admission failure means the provider was never entered and becomes
FAILED_NO_EFFECT, not a retry. The serial callback returns an outcome,
native resource and byte count into its reserved storage. Finalize publishes
the slot index through the CFlow mailbox and makes no further slot accesses.
The owner receives the synchronized record and completes the manager;
the worker never touches the bridge or guest execution during native work.
A malformed provider receipt stops progress and preserves the occupied slot
and native ownership instead of fabricating success. An impossible mailbox
publication failure is fail-fast.

A borrowed single-consumer CFlow waitable signals completion; the host may
arm its existing nonblocking wake and call progress on the owner, one record
per step. It separately calls bridge wake/resume for the exact execution.
Cancellation is an atomic cooperative signal. A queued call interrupted
before entering the provider is known no-effect; an entered call must
classify its own outcome, even after cancellation. The monotonic deadline
includes queue delay and is exposed to the provider. It is not a guarantee
that an uninterruptible native call has stopped. Worker storage survives
guest teardown until terminal drain. Destroy requires all slots retired,
waker disarmed, and joins the executor before freeing the mailbox or
provider callback state.

Formal real-WASM interpreter/MIR tests use a deterministic native callback
on an actual CFlow worker, with owner-thread completion, thread affinity,
bounded result copy, blocked running cancellation with unknown outcome,
queued cancellation before native dispatch, and ordered shutdown/drain.
Native SQLite durability and driver lifecycle are still M2 (#442);
nonblocking MySQL/Redis integration is separately tracked in #443/#444.

## 12. M2a native SQLite command slice (#442)

Pin TurboDB v0.1.4 (source 42f052a958ffac29e93b47cf63956fcb255762e3,
producer 45235859548) in the existing SDK lock and curl restoration path.
The producer's CI records the exact same cache 0.1.9, Base 0.1.11,
CMeta 0.1.11, Utils 0.1.10 and CNet 0.1.20 inputs; all seven target archives
and manifest are bound by their published sizes and SHA-256 digests.
The new private target links Orm::C; TurboWasm::Runtime does not link it.
The driver module is explicitly loaded from the host's absolute path, using
canonical driver ID sqlite. No new download mechanism or consumer probe.

This initial provider admits only OPEN_SQL, EXECUTE and CLOSE with host
immutable configuration: absolute pre-existing database file, read-only or
read-write mode, and one-to-one trusted single-statement DML templates
matching the copied policy ordinals. Paths and SQL templates are borrowed
host configuration through worker join; no guest path or SQL crosses the
boundary. Initialization rejects grants for Redis, queries or transactions,
rather than advertising incomplete operations. Host prepares its schema;
SQLite open does not create files implicitly. Read-only aliases admit no
write templates and use native open_mode=read_only. The serial worker owns
the ORM runtime and fixed native connection slots, loads the driver explicitly,
binds typed counted values through orm_raw/orm_query_bind, and closes/releases
leases and runtime on that same lane. Successful EXECUTE returns an unsigned
little-endian 64-bit affected-row count. Failure before entering query execution
is known no-effect; any failure after entry is conservatively unknown and
quarantines the owner. The synchronous ORM API cannot guarantee hard
interruption once entered; no fake cancellation or rollback claim.

Formal interpreter/MIR tests use the real Core Wasm imports, CFlow worker,
released SQLite plugin and a native file. Host-only schema setup precedes
guest work; the guest inserts a parameterized binary value including NUL,
reads the affected-row receipt, opens a read-only alias and observes policy
denial, then tests a duplicate-key failure and owner quarantine. Shutdown
closes the remaining native connection. A new host ORM connection after
worker join verifies the persisted row and exact blob; it is not an installed
consumer test or guest query. Query/FETCH result codec and transaction
commit/rollback are subsequent M2 slices; no native query-from-WASM or
transaction support claimed here. Android remains cross-build only.

### Windows explicit-path plugin loading (M2a CI #930)

CMeta v0.1.11 loads absolute plugin paths with
`LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS`.
The ordinary Windows PATH used to start the test executable is not sufficient
to admit dependencies of a separately installed plugin. The Windows embedding
host must explicitly register its trusted SDK DLL directories before loading
the driver. The native SQLite test registers the selected TurboDB, SaltsBase, SaltsUtils,
SaltsCNet and exact vcpkg target triplet bin directories with AddDllDirectory,
retains their cookies across setup, worker execution and final reopen, and
removes the directories only after all runtime/plugin leases are unloaded. No global
loader-policy change, implicit discovery, DLL copying or fallback loader.
Print the ORM error category/detail if driver admission fails; do not treat
an OS loader failure as a database query failure. This fix targets the
Windows-only driver-load failure observed before SQL execution in CI #930.

CI #931 confirmed ORM_STATUS_DRIVER_LOAD_ERROR (21, load driver Plugin:
load_failed) on both Windows architectures after the initial three SDK bin
directories were admitted. The producer CI 45235859548 deploys runtime DLLs
from the selected vcpkg triplet/bin and Salts SDKs before running formal
plugin tests. Both locked LLVM-MinGW triplets in vcpkg-cache v0.1.9 declare
VCPKG_LIBRARY_LINKAGE dynamic. The first fix omitted this runtime closure.
Extend the explicit test host registration to the matching vcpkg triplet/bin
and SaltsCNet/bin (CMeta's static SDK has no bin requirement). This does not
alter the loader, use PATH as a plugin search policy, copy DLLs or disable
tests. The exact missing PE import is not reported by the released loader;
the corrected closure still requires the actual Windows CTest result.

## 13. M2b native SQLite queries and bounded result cursors (#442)

The SQLite provider adds trusted named QUERY templates, FETCH and cursor
CLOSE. A read-only alias grants QUERY only and still opens the native database
with read_only mode. Host-installed QUERY SQL must be a single side-effect-free
SELECT (no mutating functions, RETURNING or other state-changing statements);
there is no guest SQL text and no string-based guest SQL authorization.
Transaction and Redis grants remain rejected. Connection and cursor slots
are separate, worker-owned and bounded. Each cursor retains one immutable
TurboDB ORM materialized result, with native row, column and payload-byte
limits. Native allocator overhead is separate from the preallocated slot
and result-transfer budgets.

The exact private result encoding is now:
- EXECUTE: u64 affected rows (unchanged).
- QUERY: u32 columns, u32 flags (bit 0 names present; all other bits zero),
  u64 total rows, followed when flag is set by u32 length and counted UTF-8
  column names in native order. In this ORM version an empty result provides
  a column count but no materialized names; return flag=0 without inventing
  labels. SQLite storage types are dynamic, so cell kinds are carried with
  each row value, not inferred from the column declaration.
- FETCH: u32 row count, u32 EOF (0/1), then rows of u32 column count followed
  by existing canonical tagged values (u8 kind, u32 payload length, bytes).
  All integer fields and binary64 bits are little-endian. Counted UTF-8
  text, BLOB and NULL remain distinct, including empty payloads.

Preflight every materialized row against the worker's precharged result
capacity and max-value limit before publishing a cursor. Reject an
unrepresentable/oversized result rather than returning an unusable handle.
FETCH encodes as many complete rows as fit up to the requested count; it
advances only after successful batch creation. Re-reading the terminal
operation (including after a guest OOB trap) does not fetch again. An empty
page at end is stable. The existing parent pins and same-slot discard
ensure native result storage is released before its connection closes.
The native ORM result is materialized, not an unbounded streaming SQL
cursor. Native execution errors remain conservative; a projection failure
after a successful trusted read-only SELECT is known no-effect.
 
The existing interpreter/MIR native tests now cover actual SELECT through a
read-only alias, seven dynamic typed columns (integer, binary, NULL, empty
BLOB, empty TEXT, float, UTF-8), exact metadata, byte-bounded pagination,
repeat EOF, output trap/re-read, parent/limit admission, stale cursor tokens,
empty result metadata, oversize row rejection, and real untaken cursor
disposal. Transaction execution is still M2c; the adapter is still private.

## 14. M2c worker-owned native SQLite transactions (#442)

The provider adds a bounded transaction slot table. The guest's resource
manager reserves a transaction and pins the connection before dispatch.
The worker reserves the native slot before BEGIN and retains the actual
ORM transaction and its parent connection index on the same CFlow serial
lane. Named EXECUTE and QUERY route through orm_query_execute_in_transaction;
the same canonical result cursor can be parented by a transaction. A live
cursor prevents terminal transaction control until it is closed.

SQLite v0.1.4 advertises ORM_DRIVER_CAP_TRANSACTION but no named isolation
flags. Its implementation issues ordinary BEGIN for every valid ORM
isolation enum. Admit only TW_DB_ISOLATION_DEFAULT on a writable alias;
ORM_ISOLATION_SERIALIZABLE is the API carrier for native BEGIN, not a
separate guest promise of a selectable isolation level. Reject explicit
isolation and read-only transaction grants at initialization, and deny
ungranted BEGIN before dispatch. Savepoints are not exposed.

Successful COMMIT or ROLLBACK consumes the transaction only after checked
orm_transaction_close and release. CLOSE of a known-active transaction
rolls it back; this includes automatic untaken-result disposal and
detached shutdown. A failed COMMIT returns OUTCOME_UNKNOWN conservatively,
retaining the transaction and quarantining its parent. Do not retry COMMIT.
If ORM specifically reports COMMIT_UNKNOWN, its checked close contract
allows release without another commit or rollback. Otherwise CLOSE
attempts rollback on the retained active transaction. Failed rollback or
checked close is sticky, preserves native ownership and requires explicit
host recovery or fail-fast shutdown; no legacy destroy/implicit retry.
The host's monotonic operation deadline and cooperative cancellation do
not guarantee interruption of an already entered synchronous SQLite call.
A hard transaction-duration watchdog is not supplied by this slice.

Extend real WASM/ORM interpreter and MIR CTests with default isolation,
read-only and unsupported isolation denial; in-transaction write/read and
cursor pin; visibility on a second native connection before/after commit;
explicit rollback; stale transaction rejection; untaken BEGIN rollback;
actual deferred foreign-key constraint failure at COMMIT, no replay,
checked rollback/close; and detached shutdown of an active transaction
with a live cursor. After all leases and workers drain, reopen the native
file and verify only the original and committed rows survive, with exact
binary values. No new CI profile or test project. The adapter remains
private; MySQL/Redis, hard interruption, full fault qualification and
installed guest/host SDK remain separate gates.

### M2 remaining acceptance review

The v0.4.0 contract, using TurboDB v0.1.9, bounds admission, retained
operations, connections, transactions, cursors and materialized results.
The SQLite worker serializes synchronous ORM calls off the Wasm owner.
Guest work checks the operation deadline and cancellation flag before
entering synchronous execution. Once a synchronous call has entered ORM,
its worker must wait for it to return before publishing a receipt or
draining the lane.
`busy_timeout_ms` limits SQLite lock waits. It cannot bound the execution
of a statement or the wall-clock duration of shutdown. A hard interruption
guarantee is outside the released contract. It would need an upstream ORM
ownership and interruption contract that covers races with completion and
close and preserves the effects reported by the driver.

A successful BEGIN holds a transaction slot until commit, rollback or
checked cleanup. An idle transaction has no active worker operation whose
deadline could retire it, so transaction age and lock retention can exceed
any single operation deadline. A maximum transaction lifetime is outside
the released contract. Adding one would require host-owned expiry on the
database lane, ordering with cursor closure and in-flight work, and explicit
guest-visible outcomes when expiry races with COMMIT. A released host
should assume that rollback on teardown depends on the lane returning.

The SQLite interpreter and MIR CTests exercise two simultaneous Core
instances with independent grants, workers and actual database files. They
check mutual alias denial, the rejection of foreign handle values absent
from the local table, file isolation, connection capacity and real native
open failure against an absent file. After the host creates the file, an
explicit new open reuses the capacity and a fresh trusted connection
verifies the committed rows in each file. Core token numbers are local to
their bridge and can coincide across instances. Existing SQLite tests
cover duplicate-key failure, deferred foreign-key failure at COMMIT,
no replay and shutdown rollback. The shared worker tests cover queued
cancellation and drain. Entered-call preemption, a hard transaction
watchdog and injection of OS-level I/O or rollback failure remain outside
this qualification. Keep Android qualification at cross-build/install.

## 15. M3a common native ORM provider and real MySQL TLS qualification (#443)

Replace the private SQLite-only provider with database_orm.{h,c}; no legacy
wrapper or duplicate SQL execution engine. Select exactly one driver per
provider/instance: SQLite canonical ID sqlite or MySQL canonical ID
drivers/mysql. Both share typed request binding, bounded materialized
result projection, CFlow serial worker, resource slots, transaction and
checked cleanup logic. Both use the same released Orm::C / TurboDB v0.1.5
SDKs; MySQL's driver implements CNet/Crypto transport and binary prepared
parameters. Runtime remains independent of the database link interface.

M3a requires the v0.1.5 SDK fix from TurboDB #229: BINARY/VARBINARY
results retain byte semantics instead of being emitted as UTF-8 text.
The release is qualified by TurboDB CI #13 (46168951719); the native
MySQL interpreter/MIR tests and persistence oracle remain required
for downstream acceptance.

MySQL host aliases carry host, port, user, password, database, absolute CA
path and expected server name. Require all fields except that an explicitly
empty password is allowed; the underlying driver always verifies TLS.
No raw guest connection settings, plaintext downgrade or driver fallback.
MySQL read-only aliases require a host-provisioned server account with
SELECT-only privileges and only QUERY templates. No unsupported claim that
client-side metadata verifies server privileges. SQLite retains its native
read-only mode. MySQL accepts explicitly granted READ_COMMITTED,
REPEATABLE_READ and SERIALIZABLE after checking driver capability bits;
SQLite continues to expose only its default isolation. MySQL's ORM
connection is a logical admitted endpoint, not a permanently connected
socket: ordinary commands and materialized reads open dedicated authenticated
native sessions; an active transaction owns one native session on the lane.
There is no new MySQL wire protocol, retry or session-pooling claim.

M3a intentionally selects the released synchronous prepared ORM path on the
bounded serial worker (including transactions). CFlow asynchronous guest
delivery remains; hard cancellation of already-entered native network I/O
and owner-scheduler native async query progress are not yet qualified.
Native driver timeout is configured explicitly. Failed/unknown outcomes
retain the existing no-replay and checked cleanup contract.

Real MySQL Core Wasm interpreter/MIR CTests on Linux x64 use the Ubuntu 24.04
runner's preinstalled MySQL 8.0 service, bound to loopback with required TLS,
a short-lived generated P-256 CA/server certificate, separate restricted
writer and SELECT-only accounts, and isolated fixture tables for the two
executors. No external database installer or production credentials. Tests
require correct server identity, reject a wrong TLS identity, verify
prepared binary insert, exact typed SELECT metadata/row bytes, read-only
denial, transaction-local visibility, independent connection visibility,
commit, rollback, duplicate-key quarantine, stale tokens, and abandoned
transaction/cursor shutdown. Independently check the final committed rows
using the local MySQL client. Missing fixture/service configuration fails
rather than skips. Other desktop profiles run the unchanged SQLite
qualification and compile the common native SQL provider; Android
cross-builds it. The runner controls the installed server patch version;
the TurboDB SDK is still digest-pinned. No cross-platform MySQL live
qualification or lost-COMMIT fault injection is claimed by this slice.

## 16. M3b.1 real MySQL cancellation boundary qualification (#443)

M3a selected blocking native ORM on the existing CFlow serial worker. The
worker observes cancellation/deadlines before entry; after entry, only
actual provider evidence may determine the receipt. Do not reinterpret
a successful commit as no-effect merely because the guest cancelled while
the receipt was in flight.

Extend the existing interpreter and MIR MySQL live tests, using test-local
condition-variable barriers around the real ORM provider callback (not
mocked receipts, native driver changes, or a separate scheduler). Cancel
COMMIT before native entry, after the worker has entered its callback:
expect CANCELLED_NO_EFFECT, transaction-local visibility, independent
reader invisibility, explicit rollback, and no persisted row. Then hold a
successful native COMMIT receipt before mailbox publication, enqueue a
write on a separate logical writer, and cancel both. Expect the real
COMMIT success, invalidation of the consumed transaction, no native
EXECUTE entry for the cancelled queued write, and continued usability of
the other writer. Require an independent SQL oracle for committed row
IDs 7, 11, 15, 17 and absence of every rolled-back, cancelled or abandoned
row, including IDs 14 and 16. Keep TLS, released SDK v0.1.5, worker and
resource budgets, and seven existing CI profiles unchanged.

This slice is cancellation timing/receipt and native cleanup qualification,
not lost-COMMIT acknowledgement fault injection. The upstream
MYSQL_ENABLE_FAULT_INJECTION drop-COMMIT-ack hook is test-build-only,
not available from the released production driver. M3b subsequent gates
must prove real native timeout, transport loss/COMMIT_UNKNOWN, checked
cleanup and no replay; native asynchronous query progress is also open.

## 17. M3b.2 native MySQL delayed-response timeout qualification (#443)

Use a host-installed read-only named SELECT with two bounded I64 parameters
(the fixture row ID and server-side SLEEP duration) on the existing restricted
TLS reader alias. A zero-delay invocation must return the same typed row
before and after the failure. Request a 20-second server delay while the
released driver's I/O timeout is 4 seconds and the worker deadline is 30
seconds. No test callback pause, guest cancellation, artificial transport
error, or alternate provider is used for the timed invocation.

Require OUTCOME_UNKNOWN with zero bytes and no cursor, exactly one native
query entry, no worker interruption, and a measured provider duration between
1 and 12 seconds (the existing owner wait watchdog is still 10 seconds).
The timing window is a behavioral deadline gate, not a guarantee of exact
wall-clock precision or a distinct MySQL-native error code: TurboDB maps
session timeout and other transport failures to ORM connection errors. Reject
instant failures and successful delayed results; the identical zero-delay
control is mandatory. Keep the conservative result classification, explicit
quarantine and no replay. An independent connection must still query the
known row. Checked close must retire the failed logical connection, make
its token stale, and allow a fresh connection to the same alias with a
successful zero-delay query.

Both existing mysql-live CTests (interpreter and MIR) initially exercised this
with the released v0.1.5 driver on Linux x64. CI #944 failed both delayed SELECT
cases during native cleanup; ordinary CTest passed 249/249. The release set
below replaces the original dependency closure for requalification. The
independent committed-row oracle and the timeout tests are unchanged. No additional CI workflow, dependency, or production timeout
policy is introduced. This does not qualify a write whose acknowledgement
is lost, in-transaction transport failure, server-side query cancellation,
or a hard end-to-end worker deadline. Those require separate evidence.

### M3b.2 matched TLS shutdown release requalification

SaltsCNet #307 established an independent bounded TLS close-notify wait
instead of inheriting the application read deadline. The published 0.1.22
SDK includes that fix; TurboDB 0.1.6 and CHttp 0.1.7 were rebuilt against the
same release. The prior CI failure is consistent with incomplete native
drain, but no abort stack was captured: only passing the original live
MySQL regression on the matched release set can establish downstream
recovery.

The exact locked releases are SaltsCNet 0.1.22 (producer CI #526,
46210069245), TurboDB 0.1.6 (CI #16, 46212091159) and CHttp 0.1.7
(CI #128, 46212921516). The published tag and qualified producer source
trees agree for each package. All seven production profiles use the
canonical release asset URLs, manifest sizes and SHA-256 digests from the
release metadata. The existing restore path verifies downloaded bytes.
Base 0.1.11, CMeta 0.1.11, SaltsUtils 0.1.10 and vcpkg-cache 0.1.9 remain
unchanged. No test skip, timeout adjustment, alternate provider, or
production change is part of this requalification. Acceptance remains open
until the new native CI and the real interpreter/MIR timeout and persistence
oracle pass.

## 18. M3b.3 actual lost COMMIT acknowledgement (#443)

Extend both existing MySQL live CTests with a disposable, byte-transparent
loopback TCP relay controlled by the native test host over a private Unix
socket. It does not terminate TLS, parse SQL, modify the driver, or create
synthetic receipts. The released production driver verifies the same
MySQL certificate through the relay. A dedicated restricted writer account
and named host-only alias identify the affected native sessions.

Stage row 18 in a real transaction; prove transaction visibility and
independent reader invisibility. Arm the relay on the sole active
transaction connection before COMMIT. Forward client traffic unchanged
and discard server traffic on that connection until checked close.
Require positive forwarded and discarded byte counts, no new relay
connections while armed, and retirement of the targeted socket. The
guest must observe OUTCOME_UNKNOWN (zero bytes), reject replay, rollback
and query on the quarantined transaction, and close transaction then
connection successfully. Old handles become invalid; the direct reader
must see the durable committed row and a new writer must remain usable.
No guest cancellation or synthetic network receipt is involved.

The independent direct MySQL oracle must see exactly committed IDs
7, 11, 15, 17, 18 and no abandoned/cancelled/rolled-back IDs in both
tables. The disposable server's general log independently records
exactly two COMMIT queries on distinct fault-account native sessions
and zero ROLLBACK queries from that account. The relay is a test fixture
within the existing live CTest step, with no dependency install,
production fault injection, extra workflow, or plaintext interception.
It proves the committed-but-reply-lost case; failure before a command
reaches the server and other in-transaction loss cases remain separate.

## 19. M3b.4 COMMIT request lost before server execution (#443)

Keep M3b.3 reply loss unchanged (row 18 persists). Add the complementary
case on a second real transaction with staged row 19, visible to its
transaction and invisible to the independent direct reader. The existing
opaque TCP relay is armed in the other direction: it accepts native client
TCP bytes, but discards all client-to-server bytes until retirement. No
TLS termination or production driver modification. The server-to-client
direction remains transparent. Client-local send completion is not proof
that MySQL received a command.

Require the same OUTCOME_UNKNOWN, zero receipt bytes, quarantined handles,
no guest replay/rollback, and checked close. Relay evidence must record
positive discarded client bytes and zero forwarded client bytes after
arming, no reconnect, and retired session. The direct reader and reopened
writer must see row 19 absent. Then an independent real transaction must
successfully insert the same primary key, proving the abandoned server
transaction's key lock is released, and roll back without persisting it.

The existing independent server oracle continues to require exactly two
COMMIT commands on distinct fault-account sessions (one reply-loss case
per interpreter/MIR executor), zero explicit ROLLBACK commands from that
account, and exactly the previous committed rows, excluding row 19. Both
loss directions must qualify in both existing live CTests. No timeout
changes or new production policy. This is loss before *server execution*
after client-local send, not evidence about a transport failure before
CNet accepts or completes the write.

## 20. M3c.4 released native async ORM results (#443)

TurboDB 0.1.7 publishes the bounded dynamic materialization operation
(`orm_query_start_async_result`, `orm_async_result_progress`,
`orm_async_result_close`), sharing the existing row accumulator and native
async cursor. Upstream #234/#235/#236 and release #237 qualified the source;
producer CI #24 (46236560995) succeeded, including the real MySQL TLS CTest
with concurrent progress, cancel/drain, dynamic metadata and deadline
quarantine. Tag `deb8fa3cd84c4871859e4cde499e274e4e4bd1de` and producer
`a591c70962d328a5088f619657fc7f233161d402` share tree
`f050f95c33aa702268140a0dc04440b799badcf8`. All seven archive sizes/digests
and the release manifest digest are locked from the published release API.
The existing restore path verifies downloaded bytes. Other SDKs are unchanged.

This dependency cutover requalifies the existing synchronous SQL provider
and all M3b timeout/loss/cancellation regressions against 0.1.7; it does not
yet claim native async execution from a Wasm guest. M3c.5 requires a
production delayed single-owner CFlow scheduler (qigao/cmeta#1360) and a
bounded owner composition that retains the same native query/connection
thread through start, WAIT progress, cancellation and potentially blocking
close. Never move an active native session across threads or call its drain
from the Wasm execution owner. No private scheduler, virtual test clock,
parallel public guest API, automatic retry, or synchronous fallback. Once
qualified, migrate the selected nontransactional MySQL QUERY path directly;
transaction control retains its distinct serialized ownership contract.

## 21. M3c.5 matched production owner SDK cutover (#443)

CMeta 0.1.12 publishes the monotonic delayed owner Scheduler
(qigao/cmeta#1362/#1363, producer CI #135). SaltsUtils 0.1.11 was rebuilt
against the same CMeta source (qigao/salts-utils#760, CI #1045).
TurboDB 0.1.8 replaces the virtual clock in the existing real dynamic
MySQL TLS E2E with the published production owner Scheduler
(qigao/turbodb#238, CI #26: 87 ordinary CTests and the real MySQL test,
4.71 s). CHttp 0.1.8 qualifies the same dependency composition
(qigao/chttp#313, CI #130: 124 Linux CTests).

The four official releases have matching source trees with their
successful producer runs, seven matching production SDK profiles and
release manifest/checksum assets. The lock records the canonical asset
URLs, sizes and SHA-256 digests from release metadata. The existing
restore verifies the actual downloaded bytes. Base 0.1.11, cache 0.1.9
and CNet 0.1.22 remain unchanged. This cutover requalifies existing
Wasm execution and MySQL regressions without changing production SQL
execution yet. Android cross-build does not establish device behavior.

## 22. M3c.5b database owner execution cutover (#443)

Replace the worker's internally threaded serial Executor with exactly one
explicit database owner thread, the CFlow Owner Executor and the released
delayed owner Scheduler. Both CFlow handles are initialized and destroyed
on that thread. The Wasm owner submits a bounded descriptor to the same
Executor FIFO and sets the cancellation flag; a latched condition wake
prevents lost notifications before sleep. The database owner drives one
Scheduler quantum, observes its monotonic next deadline, and sleeps
without a periodic polling thread. A ready descriptor selects exactly
one existing worker slot; native execution and potentially blocking
cleanup run on the same database owner, outside Scheduler callbacks.
There is no second ready queue or migrated native resource. Completion
uses the existing bounded mailbox and is published only after native
work and the dispatch callback have returned. The Wasm owner alone
consumes receipts and resumes execution. Shutdown joins the database
owner after all accepted receipts have drained.

This intermediate cutover deliberately preserves the existing synchronous
provider execution contract and all guest wire/receipt semantics. The
existing worker, SQLite and real MySQL interpreter/MIR regressions
qualify unchanged behavior; no added test executable or job. The next
slice replaces the provider's selected nontransactional MySQL QUERY
execution with bounded start/progress/WAIT/close, retaining one canonical
SQL binding and snapshot projection path. The existence of the production
Scheduler here is not yet evidence of overlapping native guest queries.

## 23. M3c.5c native asynchronous MySQL QUERY (#443)

Replace the private provider callback's run-to-completion result with one
START/RESUME/WAIT_FAILED lifecycle returning DONE, AGAIN or WAIT. Existing
worker slots own all continuation state and one borrowed waitable; no
second task queue, executor or public guest API. The database owner drives
one shared Scheduler descriptor and one round-robin runnable continuation
per loop. WAIT is armed once; its owner-affine wake marks readiness only.
Cancellation or host deadline disarms outstanding WAIT before native
cleanup. Failed arm enters the same provider's checked cleanup step, not
a repeated registration or synchronous fallback. The next sleep is bounded
by both the real Scheduler deadline and active operation deadlines.

Nontransactional MySQL QUERY now requires the driver's native WAIT model
and uses TurboDB's dynamic result start/progress/close exclusively. A
connection owns one admitted async operation and its pre-reserved cursor
credit; only DONE plus checked native close transfers the materialized
snapshot. Failed start/progress, cancellation after native admission, arm
failure and failed native drain do not establish no effect; the existing
UNKNOWN receipt quarantines the resource, without replay. Before native
admission cancellation remains CANCELLED_NO_EFFECT. The timeout is bounded
by both the configured native query deadline and the remaining worker
budget. Transactional SQL, SQLite, commands and controls retain their
distinct synchronous execution contract on the same owner. All SQL paths
share the existing parameter binding and checked result projection.
Native close stays outside Scheduler callbacks and may block the database
owner; it never blocks the Wasm execution owner.

The existing worker, SQLite and real MySQL interpreter/MIR tests now use
the one provider lifecycle and count each logical query at START, not
each continuation. Actual independent guest overlap and cancellation
during a dispatched WAIT still require the separate M3c.5d server oracle.

## 24. M3c.5d concurrent guest QUERY and dispatched cancellation (#443)

Extend both existing MySQL TLS interpreter/MIR CTests, not the CI matrix.
Use two independent connections to the existing restricted SELECT-only
account; it can observe its own server sessions without PROCESS privilege.
Reserve two cursors in the existing fixture. Submit the marked delayed
SELECT on one connection (20 s server delay, unchanged 4 s native timeout).
On the other connection, issue the host-installed read-only observation
template returning the known data row only if the first statement appears
in MySQL PROCESSLIST in User sleep. Bound the observation loop to two
seconds. Require the real fast QUERY receipt, exact metadata and FETCH
bytes (including blob and NULL), while the original operation remains
RUNNING with no mailbox completion. Same-connection QUERY/CLOSE must be
BUSY during admission. No provider gates, injected receipts, privileged
server account or timing-only inference.

Cancel the dispatched slow operation before its configured timeout, twice
through the same guest cancel API. Require exactly one drained UNKNOWN
receipt, no transferable snapshot and a quarantined connection permitting
only checked CLOSE. Reopen explicitly; the fast observer snapshot remains
live, so successful QUERY/FETCH on the reopened connection proves both the
manager reservation and native cursor credit were reclaimed. Fetch the
observer's EOF, close and reuse its connection. Require no duplicate
completion and restore the writer connection for the unchanged timeout,
COMMIT-loss and persistence cases. The observation SQL is confined to
this disposable fixture's trusted templates; no production policy or
provider change, added test executable, permission, workflow or timeout
adjustment. Existing native close may block the database owner during
drain; this test proves overlap during native WAIT, not uninterrupted
progress through arbitrary synchronous commands or close.

## 25. M4a native I/O wake handoff (#444)

TurboDB 0.1.8 Redis provides a bounded scheduler-affine pool
(`redis_pool_init/connect_next/command_open/stream_next/stream_destroy`)
and a separately bounded NativeIO runtime. Native I/O publisher wakers
may execute on the Redis runtime's producer thread, unlike the MySQL
timer wake driven by the database owner. The existing worker WAIT
contract must admit both without cross-thread provider execution.

Use the existing owner condition gate for the slot readiness bit and
notification latch. Wake is a signal-only callback on any thread,
including immediate delivery during arm. Only the database owner
consumes it and advances the original provider operation; do not enqueue
a second continuation or enter the driver from a producer. Never cancel
a delivered wait just to clear it: a Timer would lose its value and an
I/O Publisher could close a live actor. Disarm an outstanding wait
outside the gate so a native cancellation can fence in-flight wakers.
Provider DONE requires all retained native callback tails to be fenced
before slot reuse or worker destruction. The existing worker CTest
exercises a real CFlow mailbox wake from a foreign producer, independent
work while WAIT is armed, cancel/disarm, and completion before rearm.
No additional test target or scheduler.

Next M4b uses the released TEDIS pool/NativeIO runtime directly, with
host-only endpoint/auth configuration, fixed pool/native-buffer budgets,
one logical Redis resource per admitted owner and a canonical injective
key encoding from length-counted host tenant/application/instance/alias
identity plus the admitted logical key. No raw guest prefix, string
command or RESP parser. GET/HGET accept only nil/bulk; SET only status OK;
DEL/EXISTS/HSET integer results are bounded by the one-key command
contract. Canonical guest values use the existing counted value encoding,
preserving nil versus empty. Publish only after authoritative terminal
stream and checked destroy. Map NOT_SENT and explicitly qualified
no-effect server errors separately from SEND_UNCERTAIN/REPLY_UNKNOWN;
cancelled or failed drain may not create a false receipt or automatically
repair/replay a command. Keep AUTH/SELECT preparation host-only and
restrict transport to a trusted deployment (the released Redis API
exposes no TLS option). Actual Redis provider and server qualification
remain separate gates.

## 26. M4b private native Redis provider (#444)

The provider links the released TurboDB::Redis target only in the private
database adapter, never Runtime. One logical Redis handle owns one fixed
TEDIS pool slot; all admitted handles of an instance share its bounded
NativeIO runtime. The manager already serializes work per handle; distinct
handles can progress independently through the same database owner. OPEN
prepares the host ACL connection, WAIT borrows the native I/O waitable,
CLOSE drains/destroys the pool. No hidden reconnect, command replay, new
driver, executor or protocol parser. Initial transport is explicitly
127.0.0.1 with host-only port and ACL credentials, DB 0; no TLS or remote
network claim. Host supplies immutable unique tenant/application/instance
identity. A shared bounded scratch key is six LE u32-counted fields:
domain TWDBRED1, tenant, application, instance, alias name, logical key.
This is injective for arbitrary counted bytes; no guest prefix, delimiter
escaping, hash collision or raw command string. TEDIS copies argv on
admission. Wrapper storage, native pool capacities and native byte
budgets are explicit.

The existing six command grants map directly to binary-safe TEDIS
GET/SET/DEL/EXISTS/HGET/HSET. Each successful receipt contains one canonical
counted value: GET/HGET NULL or BLOB (nil is distinct from empty bytes),
SET TEXT OK, DEL/EXISTS/HSET I64 zero or one. Check fixed reply capacity
before admission, bound native reply and buffer independently, preserve
known read-only projection failure without claiming a write failed.
Only terminal REPLIED plus checked stream destroy publishes success.
NOT_SENT and known WRONG_TYPE/NO_AUTH errors establish no command effect;
other errors conservatively produce UNKNOWN. Cancel before native send
is no-effect; after native entry it is UNKNOWN unless a known reply is
already obtained. Retire invalid or ambiguous pools before publishing
the receipt; the logical handle remains for explicit close. Never repair
a pool implicitly. Failed drain without a safe terminal proof fails fast;
published CLOSE failure retains a blocked resource instead of retrying.
No guest credentials or server error text. The existing Linux x64 job now provisions one disposable loopback Redis with a restricted ACL account and runs actual guest interpreter/MIR CTests for all six commands, wrong authentication/type, nil/empty/binary replies, independent alias/instance namespaces, capacity and explicit/shutdown close. No fake server or new job. Exact CI remains required; cancellation during native WAIT and ambiguous writes remain M4e.

## 27. M4e.1 real Redis native WAIT and lost-SET qualification (#444)

Reuse the existing real MySQL opaque TCP loss relay as one shared database
fixture; both suites retain their existing interpreter/MIR CTests and
Linux x64 job. No second proxy, RESP parser, fake server reply or added
CI job. MySQL's four COMMIT-loss gates and server audit remain unchanged.
The Redis fixture supplies a dedicated host-installed relay alias and
keeps one direct connection on the same database owner. Only the trusted
test host can arm the relay; the guest has no control socket or endpoint
selection. Arm after actual AUTH and a known nil GET.

For reply loss, forward exactly one binary SET and discard its real five
byte server reply. For request loss, discard exactly one full SET frame
and forward zero command bytes. Require observed loss before proceeding;
while the fault operation is RUNNING, the independent direct GET must
return its actual known binary value. Same-handle QUERY/CLOSE admission
is busy and a third connection is denied by capacity. Cancel the reply
loss twice; for request loss force actual EOF after the oracle confirms
the whole frame was withheld. Both settle UNKNOWN without a result,
quarantine the logical handle, and retire its native transport before
publication. Relay verifies exact bytes/no reconnect and one retired
session; guest-side provider start count and empty completion mailbox
exclude extra dispatch/receipt. After checked CLOSE the stale token is
invalid. Reopen the fault alias explicitly and use actual GET to verify
the SET value is present in the first case and absent in the second,
without reinterpreting the original UNKNOWN. Verify the independent
direct handle stays usable and capacity is reclaimed. This slice does
not change production command/cancellation semantics; new CI evidence
is required. Deadline-driven and shutdown-during-WAIT coverage remain
subsequent gates.

## 28. M4e.2 deadline and detached shutdown with live Redis WAIT (#444)

Extend the same real Redis interpreter/MIR tests and shared opaque relay.
Keep the existing cancel and forced-EOF cases, and add two reply-loss
cases per engine. The fixture uses a five-second worker deadline and
three-second native drain timeout. Observe the exact forwarded SET and
discarded real reply, and complete a direct independent GET while the
fault operation remains RUNNING. For the deadline case, do not send
guest cancel or relay disconnect; require the actual recorded monotonic
deadline to elapse, interruption, UNKNOWN, drained transport and no
duplicate dispatch. Explicit CLOSE/reopen verifies the stored bytes.

For shutdown, leave the dispatched SET pending, stop guest admission,
destroy guest instance/linker/module, detach, and require busy early
bridge/worker destruction. The host shutdown state machine must emit
one CANCEL, WAIT, and the original UNKNOWN RETIRED audit receipt before
it dispatches either of the two checked logical CLOSE operations.
Verify the real relay is retired before resource closes, no late mailbox
receipt, both CLOSE receipts and final DONE, then join/destroy the worker
and native provider. Only after all storage and the original identity
have retired, explicitly reopen its persistent namespace in a fresh
fixture and verify both the lost-reply SET and independent cache value.
No effect replay, speculative recovery, virtual time, extra test target,
job, or production API. The relay requires six reply-loss and two
request-loss retirements across the two Redis engines; MySQL retains
two of each. Actual new CI is required before claiming M4 complete.

## 29. M4e.2 released TEDIS ownership correction (#444)

Native CI #967 failed both actual Redis tests before the new deadline:
interpreter op 38 returned FAILED_NO_EFFECT instead of successful OPEN;
MIR op 4 returned UNKNOWN instead of a successful nil GET. Six other
platforms, Linux 249 ordinary CTests, both MySQL cases and Spec #567 passed.
The old logs do not establish the precise upstream native status.

TurboDB #239/#240 fixes a source-proven VALUE-before-ACK handoff defect
in TEDIS while preserving the CMeta 0.1.12 sequential Publisher contract.
Stage the next native descriptor once; transfer only at prepare after
the previous ACK/release. Runtime capacity follows prepare/release,
rather than early encoding or driver tails. No retry, idle wait, public
API or parallel driver. Released TurboDB 0.1.9 (tag 31732b2dfed59fd4cc2bf7c41a55ea14fea8ccd7,
producer CI #28, source tree 0d144535e284d1a209f960f787f895af8d684424)
passed all nine qualification jobs, 87 Linux CTests including the real
waitable-driven pool test, and the existing live MySQL TLS test (4.73 s).

Replace only the TurboDB package and its seven archive entries with
official v0.1.9 release metadata. The existing SDK restore verifies the
actual downloaded bytes. All other dependency pins and the #469 deadline,
shutdown, native WAIT, loss and persistence assertions remain unchanged.
Exact downstream CI must pass to confirm that this correction resolves
#967; upstream success alone is not that evidence.

## 30. M5a one native composition and mixed SQLite/Redis (#445)

M4 is qualified: #469 merged after native CI #968 8/8, Spec #568
13/13, Linux ordinary 249/249, real MySQL interpreter/MIR 15.28/15.27 s
and real Redis interpreter/MIR 5.02 s each. All eight Redis relay
retirements passed with the published TurboDB 0.1.9 ownership correction.

Replace separate host-facing ORM/Redis provider compositions with one
private native composition, one static build target and one Worker step.
Each global policy alias index must have exactly one explicit binding
in the SQLite, MySQL or Redis backend group, with matching grant kind.
Reject missing, multiply bound, wrong-kind, or unused backend groups
at host initialization. SQL and Redis adapters consume the same global
alias indices; NULL bindings are not grants and are never selected.
The configuration is immutable for the whole owner lifetime. No remapped
guest token, copied policy view, provider fallback or parallel worker.
The alias selects a backend even when independent native slot numbers
coincide. The manager remains authoritative for global handle identity,
aggregate resource limits, child relationships and receipt delivery.
Each backend retains its separately bounded native resources and its
existing single production implementation. SQLite and MySQL can be
configured simultaneously, with one ORM runtime per explicitly selected
driver group; Redis retains its bounded NativeIO runtime.

Migrate every real SQLite/MySQL/Redis guest fixture to the unified
composition; replace the two separate CMake/Slate provider targets.
Keep provider-neutral Runtime and synthetic core/worker fixtures unchanged.
Extend existing Linux live Redis interpreter/MIR tests with actual SQLite
on the same guest/bridge/worker. Verify aggregate two-connection pressure,
wrong-kind rejection before native entry, SQL BEGIN/INSERT/QUERY/FETCH,
Redis SET/GET during a live SQL transaction, COMMIT and ROLLBACK, stale
handle rejection, independent close and post-join SQLite persistence.
Use a host-created disposable SQLite file and existing released ORM
driver, no guest paths, separate test executable or CI job. These are
independent database operations, not a distributed transaction or a
cache-coherence contract. Actual cross-provider WAIT overlap, live mixed
shutdown, three-backend MySQL/SQLite/Redis execution and parked guest
interruption remain next M5 gates. No new CI result claimed here.

## 31. M5b.1 actual cross-backend WAIT and mixed detached shutdown (#445)

M5a #470 merged after exact-head Native CI #971 8/8 and Spec #570
13/13, ordinary Linux 249/249, real MySQL interpreter/MIR 15.26/15.40 s,
and mixed SQLite/Redis interpreter/MIR 5.12/5.03 s.

Extend the existing two live Redis CTests, without a new target or job.
Reuse the one opaque loss relay and the existing fault admission,
settlement and explicit reopen helpers. While the host-observed Redis
SET has executed and its real response is withheld, require the same
guest/bridge/worker to perform actual SQLite QUERY/FETCH, COMMIT and
another QUERY/FETCH of the committed binary row, with the original
Redis receipt still RUNNING. Cancel twice, drain UNKNOWN, explicitly
close/reopen the Redis alias, verify its persisted value and the
unchanged SQLite commit. Retain the existing rollback and independent
backend capacity tests. This proves progress during Redis WAIT, not
preemption of synchronous SQL or native close.

Replace the final detached-shutdown fixture's second Redis handle
with a SQLite connection, active transaction and retained child cursor
on an uncommitted row. During the same real Redis WAIT, fetch that
row through the guest, verify both SQL parent CLOSE requests are BUSY,
stop/detach the guest, retire the single cancelled UNKNOWN before
dispatching any resource CLOSE. Exactly one Redis handle and the SQL
cursor, transaction and connection must retire successfully; enforce
SQL child-before-parent order without imposing order on independent
Redis close. Destroy the worker/provider only after DONE, explicitly
reopen and verify the Redis effects and SQL rollback of row 9. The
host post-join SQLite persistence oracle still requires only row 7.
Across both engines the relay requires eight reply-loss and two
request-loss retirements; MySQL keeps its four original gates.
No production code, dependency or CI workflow change. Actual CI is
required. MySQL+SQLite+Redis concurrent integration and parked guest
execution interruption remain later gates.

## 32. M5b.2 three actual backends on one guest owner (#445)

M5b.1 #471 merged after Native CI #973 8/8, Spec #571 13/13,
Linux 249/249, real MySQL interpreter/MIR 15.30/15.29 s and Redis
interpreter/MIR 5.02/5.03 s. Ten real Redis fault gates passed.
Keep the existing disposable MySQL TLS service running through the
Redis CTests; no new service, account privilege, test target or job.
Use its already verified persisted row 7 through the existing SELECT-only
account, with the same CA and hostname checks. All existing fixtures
retain their original two-connection limits and five-second worker
deadline. The additional three-backend scenario uses four aggregate
connections, three cursor credits, one transaction, four operations and
a bounded twelve-second worker deadline. MySQL's native timeout remains
four seconds. Both ORM groups and Redis share one admitted policy,
manager, Worker and completion mailbox; their native slots can overlap
numerically without altering the alias-based route.

A second TLS MySQL reader observes the slow host-installed SELECT in
the actual server PROCESSLIST (same account, no PROCESS grant), retaining
its known binary snapshot. While that query is still RUNNING, the
existing relay observes and discards the actual Redis SET response.
Complete SQLite BEGIN/INSERT/QUERY/FETCH/ROLLBACK and verify the known
committed row while both network operations remain RUNNING. Cancel the
MySQL query twice and require UNKNOWN, no cursor, quarantined handle,
while Redis remains pending; then cancel Redis twice using its original
checked loss/reopen helper. Verify both transports retire, Redis's
actual stored value, the re-opened MySQL read and reclaimed cursor credit,
the retained observer snapshot's EOF, and SQLite's unchanged persisted
row (including rollback of row 10). Explicitly close all SQL handles and
drain the remaining Redis handle through shutdown. No effect replay,
fallback, arbitrary SQL, synthetic server response or distributed
transaction. Twelve real Redis gates (ten reply loss, two request loss)
are required across interpreter and MIR; MySQL COMMIT audit is unchanged.
The new gate qualifies independent native WAIT progress, not preemption
of arbitrary synchronous database calls. Guest execution interruption
and hostile instance isolation remain separate gates. No new CI result
claimed.

## 33. M5c.1 real parked execution interruption and caller isolation (#445)

M5b.2 #472 merged after Native CI #975 8/8 and Spec #572 13/13,
Linux 249/249, real MySQL 15.56/15.54 s and triple-backend Redis
interpreter/MIR 5.87/5.89 s. All twelve SET fault gates retired.

Extend the existing mixed shutdown gate rather than add another CTest,
provider or fault session. The genuine Redis SET response is withheld
and the mixed SQLite cursor/transaction remain live. Park a real WASM
AWAIT on the bound instance, verify HOST_WAIT and pending wake. A peer
linked to that exact capability must be denied every database import,
including guessed operation/resource handles and deliberately invalid
memory offsets before guest-memory access. It cannot rebind the bridge,
resume/wake/destroy the bound execution, or cause native start/cancel.
Guest tokens are local to a manager, not global secrets; the verified
boundary is the actual calling instance and its installed grants.

While the execution is parked, a separately bound instance completes
real Redis SET/GET in its own namespace, then the first bridge stops.
Early detach/destroy must remain BUSY until the parked execution is
destroyed via the canonical bridge entry. The retained host callback
unwinds with INTERRUPTED, requesting exactly one native cancellation;
a test-only dispatch observer delegates unchanged work to the real
worker and counts notifications. After detach, shutdown must WAIT
rather than send another CANCEL; the original UNKNOWN receipt,
native relay retirement, mixed SQL child-first rollback and checked
resource CLOSE order remain required. No late wake can target the
destroyed execution. The separately bound instance still reads and
deletes its own actual value after the first worker/bridge/provider
are destroyed. Reopening the first namespace verifies its independent
Redis persistence and SQLite rollback as before. No global token
namespace, shared-worker optimization, cross-instance SQL ACL claim,
new API, compatibility layer, CI job or fault gate. Exact-head CI
must qualify both interpreter and MIR. M5c.2 will address any remaining
instance-specific authorization and capacity lifecycle gaps.

## 34. M5c.2 distinct instance grants, quota and untaken native resources (#445)

M5c.1 #473 merged after native CI #977 8/8, Linux 249/249,
MySQL interpreter/MIR 15.29 s each and mixed Redis interpreter/MIR
5.82/5.83 s. No spec run was required for its test/doc-only changes.

Extend the same real interpreter/MIR fixture. Instance B is now an
explicit Redis-only capability: one cache alias (GET/SET/DEL/HGET),
one native/guest connection, two operation credits, no SQL, cursors
or transactions. The full instance retains its original policy.
Both first cache handles are intentionally numerically equal. Verify
denial of aliases and commands absent from B's policy before dispatch,
real binary/empty/nil isolation under the same logical key and handle
number, and no effect on A when B fills its operation table with two
retained receipts. Dropping one receipt permits fresh work; the other
snapshot remains unchanged across a real DEL. Continue B's actual
SET/GET and shutdown independence from M5c.1.

A successful but untaken Redis OPEN counts against connection capacity
and its guessed resource token cannot be used. DROP issues a single
checked CLOSE with fresh native dispatch identity; repeated DROP,
CANCEL and TAKE cannot replay or expose it. Reject stale original
and duplicate cleanup completion identities through the real manager;
the actual native receipt alone reclaims the resource. Reopen to prove
capacity reuse. Apply the same discard path to an actual untaken SQL
QUERY snapshot: the parent remains pinned until the checked close;
subsequent QUERY/FETCH verifies credit reuse and original SQL data.
No synthetic native success, second queue, production changes, new
job or extra fault gate. This is capability-local authorization and
quota, not global token secrecy or a database row-level ACL. Actual
new CI is required; audit guest-memory growth/shared memory and
supported sanitizers before closing the M5 parent gate.

## 35. M5d host-memory growth and shared backing (#445)

M5c.2 #474 merged after Native CI #979 8/8, Linux 249/249,
MySQL interpreter/MIR 15.28/15.27 s and mixed Redis interpreter/MIR
5.81/5.83 s; all twelve SET-loss gates retired.

Bridge input is copied using protected memory_read64 into bounded
scratch and copied to charged manager operation storage before
dispatch. Results are copied from immutable receipt storage using
protected memory_write64. No native operation retains a guest span.
The existing host_memory_copy_test covers shared imported memory32/64
and growth. Guest threads must synchronize their own message buffers.

The canonical guest fixture grows from one to two pages; append
memory.grow without changing existing function indices. Instance B uses
the same fixture with the shared limits bit set. Extend actual Redis
SET in both ordinary and shared memory: a host test barrier holds one
accepted descriptor before the existing native worker receives it.
Grow and overwrite the original request, then forward exactly once.
GET verifies the original binary/empty data; read immutable receipt
into the new page, require crossing-end trap with no partial write and
unchanged receipt. No new target, mock success, production API or relay
gate. Actual native CI required. Sanitizer qualification is separate:
current release matrix is not an instrumented build.

## 36. M5d sanitizer qualification

In the existing Linux x64 native job, reuse llvm-native-asan-ubsan-user
for the actual host-memory-copy, database admission/lifecycle/bridge,
worker and SQLite CTests, and build the existing Redis interpreter/MIR
executables under the same instrumentation. Run release and instrumented
mixed Redis CTests against the same explicitly provisioned disposable
Redis and TLS MySQL services, with a fresh instance of the existing loss
relay per run. Require leak detection and halt-on-error; retain the
independent relay evidence and diagnostics from both builds. Release
SDK staging still uses only the original release preset. No new CI job,
probe, consumer target, or SDK profile. TurboDB/CMeta/Base published
binaries and generated MIR machine code are not fully instrumented;
this qualifies the compiled TurboWasm host and adapters, not full
upstream sanitizer coverage. TSan is not a release gate. No new CI
result is claimed until both real mixed runs and formal tests pass.

## 37. M6a provider-neutral Core database SDK boundary (#446)

M5d #475 merged at `d47533b38a1e1c7a4afbbae0cc8efeab80e50bc7` after exact HEAD `9b4c0087f3184e890efc88c90f4f77ec74c85073`: Native CI #982 8/8, Spec #573 13/13, Linux formal CTests 249/249, ASan/UBSan 10/10, real MySQL interpreter/MIR 2/2, mixed Redis/SQLite/MySQL release and ASan/UBSan 2/2 each. M5 #445 completed; upstream SDK binaries and generated MIR machine code are not fully instrumented, Android is build-only.

Promote the existing provider-neutral static library as the exported `TurboWasm::Database` target. Move the single canonical host wire, lifecycle and bridge headers into the existing public include directory; no duplicate header or wrapper, no new guest import, no ABI-number change. CMake links the database library to Runtime, never the reverse. Existing real database CTests use the same formal target; the interpreter admission and bridge tests no longer receive the private source include directory. Policy-copy internals, native worker and concrete TurboDB provider remain private in this slice. The installed host target has no transitive TurboDB dependency. Host-only manager/bridge functions are trusted embedding APIs, not guest imports. Do not install a second implementation or add an installed consumer/probe CI.

M6a is not a released SDK or a Component database implementation. Native provider packaging and guest-side C bindings still need qualification; the actual multi-result Core import ABI cannot be replaced by ordinary C aggregate-return lowering. Component nominal resource binding remains a blocker tracked by #404 (simultaneously live heterogeneous type graphs), and public typed host registration must be qualified before WIT projection. Require fresh exact-head native CI and the ordinary release SDK staging operation.

## 38. M6b concrete native host SDK (#446)

M6a #476 merged at `98ba31704393dc2d0fcee899137245edf9452f58`, exact HEAD `30a350f9de97ba8c3f50586deece28d57252b71e`, Native CI #984 8/8, Spec #574 13/13, Linux 249/249, ASan/UBSan 10/10 and both live database engines. Actual release staging installed the Core static archive, public headers and CMake export.

M6b exports the existing worker as `TurboWasm::DatabaseWorker` (provider-neutral CFlow) and the single concrete composition as `TurboWasm::DatabaseNative`. Both are static, and Runtime never links either. The native component is resolved explicitly:

```cmake
find_package(TurboWasm CONFIG REQUIRED COMPONENTS DatabaseNative)
target_link_libraries(host PRIVATE TurboWasm::DatabaseNative)
```

Set the SDK roots as required by the existing split SDK package config, including `TURBODB_ROOT` for DatabaseNative. Use the matching locked SDK family in `cmake/ci/sdk-lock.json` (currently TurboDB 0.1.9). Runtime and Core/Worker-only consumers do not resolve TurboDB through TurboWasmConfig. The native static archive links released Orm::C and TurboDB::Redis. Deploy their matched shared-library runtime dependencies and explicit SQLite/MySQL driver modules from that TurboDB SDK; use actual absolute driver module paths from the host configuration (Windows driver modules in bin/turbodb/drivers, Unix in lib/turbodb/drivers). Do not bundle credentials or guess a driver location. No new DB engine, fallback, or loader is introduced.

Move the canonical worker and native headers to wasm/include; the ORM/Redis configuration types become part of database_native.h, while their independent backend handles and dispatch functions remain private. There is one native composition and one worker implementation. The host initializes its immutable policy/native config, initializes the native provider and worker with tw_db_native_step, initializes and defines the bridge, then links/binds the guest. Progress is owner-driven; stop admission, destroy parked execution, detach and drain the bridge, disarm the worker waitable, join/destroy the worker, then destroy the native provider and bridge according to the checked lifecycle. No synchronous destructor in guest code, implicit retry or raw credentials. All existing native and worker interpreter tests now use the public header path and formal CMake targets; MIR tests retain private JIT access only for engine qualification. Existing CTests and SDK staging are the gate, no new installed-consumer test or probe.

M6b is host SDK packaging, not a new Core ABI or a release. Guest C bindings and WIT resource ownership remain separate gates. Redis remains IPv4 loopback-only, DB 0, with explicit ACL credentials; this change does not widen network capabilities. Android remains build-only.

## 39. M6c.1 freestanding C guest import binding (#446)

M6b #477 merged at `a1a8fad46396df3cbafd46f286938254e3c67271`, exact HEAD `beabd8066f68804e8f86e09e6caf0a233b0e3f5f`, Native #986 8/8 and Spec #575 13/13; Linux 249/249, ASan/UBSan 10/10, both live engines. Native SDK staging installed worker/native libraries, public headers and separate CMake export.

Use one canonical numeric database_types.h for host and guest. Install a separate freestanding wasm32 source SDK at share/turbowasm/database-guest (CMake TurboWasm_DATABASE_GUEST_SDK_DIR), independent of Metallic. Compile only database_imports.c with Clang -mmultivalue -Xclang -target-abi -Xclang experimental-mv, -fno-lto and ordinary wasm32 target. Its private aggregate returns lower to the existing exact eight multi-result/scalar imports, while public C entry points use scalar results and output pointers to valid guest objects. Compile business C with the ordinary C ABI, link the binding object. No new host import or duplicate database protocol. No host pointers or credentials in guest memory. The guest is responsible for valid writable C output objects, and uses the same byte encoding and bounds; cancel and uncertain outcomes stay explicit. Memory64 and high-level typed request construction are not covered in this slice.

Linux x64 existing real SQLite interpreter/MIR tests compile the actual C source with Clang/LLD, link a no-CRT guest, execute it using the existing owner-driven bridge and worker against the committed real SQLite rows. Require five native parks, denied alias, stale cancel, query/fetch, receipt and partial binary copy, exact resource drop and clean shutdown. MIR requires compiled submit/await/read wrappers. Existing raw multi-result fixtures remain for all other native profiles; Android build-only. No new CTest target, CI job, consumer or probe. Local Clang 17/Node verified source compilation and import module/name/submit return transport; native database execution is CI-required, not yet claimed.

## 40. M6c.2 shared typed database codec and C requests (#446)

M6c.1 #478 merged at `fa9b505ea92bcb8f0859d7e766263e733962ed6b`, exact HEAD `6892f54f3a89ab8db4ed250c9e317600e51304b8`, Native #988 8/8, Spec #576 13/13, Linux 249/249 and ASan/UBSan 10/10. The ordinary compiled C guest executed actual SQLite with interpreter and MIR under both builds; SDK staging installed the source binding.

Move the existing reader/writer/UTF-8/tag implementation out of database_wire.c into the single freestanding database_codec.c/header, built into the native Core library and installed as the same source for wasm32. Native SQL input/output and Redis reply projection use the common typed scalar conversion; no native struct layout is serialized. Typed SQL parameters hold C scalars or counted byte views, Redis arguments are counted binary views. Keep one host authorization boundary and existing multi-value imports. Named typed guest submission functions encode into caller scratch, submit once and return the exact operation token/status. An invalid local encoding (including insufficient scratch) returns INVALID_REQUEST with zero token, without issuing a host call. Host still owns quotas, admission, cancellation, receipt and resource lifetime. No implicit await/drop/commit/retry, no second SQL or RESP engine.

For the freestanding source SDK compile database_codec.c and database_requests.c with the ordinary wasm32 C ABI; only database_imports.c uses experimental-mv. All three source files are installed with db.h, database_types.h and database_codec.h. Existing native admission golden tests verify exact historical OPEN/SQL/Redis SET bytes, logical position on failure and signed/unsigned/f64/bool scalar round trips. The existing actual C SQLite guest uses the typed OPEN/QUERY/FETCH/CLOSE API, decodes metadata and the full row (binary with NUL, null, empty blob/text, f64, UTF-8), and retains the five real owner waits, partial result reads and MIR checks. Existing raw Core fixtures and real mixed databases remain unchanged; actual typed C Redis execution is a later slice, not claimed by the golden encoding checks. No new CTest, consumer or probe CI. New exact native CI required; no full local build claimed.

## 41. M6c.3 actual typed C guest with three native databases (#446)

M6c.2 #479 merged at `5150d85202e5e510662797058ee41281850934f0`, exact HEAD `9b22d46fe189c9e872310d78f354e1fc7d315c4d`, Native #990 8/8, Spec #577 13/13, Linux 249/249, ASan/UBSan 10/10, typed SQLite C guest interpreter/MIR, actual MySQL/Redis native tests and shared source SDK staging passed.

Extend the existing compiled C guest with a second entry, qualify_mixed_database, not another guest module, import protocol or test executable. Reuse the existing live mixed native provider configuration and existing C guest test runner, extracted from the SQLite CTest into the shared test header. Both Redis interpreter/MIR executables depend on the same generated Wasm as SQLite. The mixed entry opens SQLite, MySQL TLS SELECT-only and Redis with one bridge/worker. It submits an actual SQLite transaction INSERT/COMMIT for id 17, reads back the binary row, then INSERT/ROLLBACK for id 18 and fetches an empty snapshot. Read the existing real committed MySQL id 7 via the identical typed query API, deny a write on its read-only alias and reject cross-kind handles. Real Redis GET/SET/GET/SET(empty)/GET/DEL/GET distinguish nil, binary and empty, with a distinct instance namespace. Retire all operation receipts and resources; stale tokens fail. Require exactly 28 actual owner-side host waits, compiled MIR submit/await/read wrappers, clean bridge drain without implicit close, and native SQLite post-join persistence containing exactly ids 7 and 17. Keep all existing raw Core transport loss, cancellation, isolation and lifecycle tests and relay evidence unchanged. This slice exercises transactions on SQLite and actual read-only MySQL; MySQL write/commit/cancel still use the existing raw fixtures. No production API, dependency or CI changes, no new test registration or consumer probe. New exact-head CI and real service execution required.

## 42. M6d.1 explicit Component resource routing (#404, #446)

M6c.3 #480 merged at `a3eaa6e552bfe4a8ebc2289bddc409800a34c78c`, exact HEAD `1b7a76d07d151834383c1d60d4aade3677e94074`, Native #992 8/8, Linux 249/249 and ASan/UBSan 10/10. The existing mixed live CTests (release and sanitizer, interpreter/MIR) passed the compiled C guest's 28 host waits, SQLite transaction persistence, TLS MySQL read-only query and actual Redis typed commands.

First remove trial execution from synchronous Component resource routing. The private capability descriptor supplies a pure nominal ownership predicate together with its lower/lift/drop callbacks. All four are required together. Select exactly one owner before examining a handle or invoking any operation; reject absent or ambiguous claims with TYPE_MISMATCH. Return the selected provider's status directly, including TYPE_MISMATCH and TRAPPED. No attempt to recover by probing a different resource table or destructor. Filesystem, poll, streams and sockets (including UDP/address-resolution families) use their existing nominal identity classifiers. Existing multi-import test now uses a valid own-resource type, verifies no operation on nonowners, duplicate ownership rejection and terminal failure propagation. The existing stream/poll bridge test checks that the nominal ownership claim selects Poll. No new CTest registration, public ABI, provider implementation, workflow or compatibility routing.

This is the first routing slice, not closure of #404. WASI02 nominal identity fields are still shared across executions. Next replace those fields and sequential reset with exec-local declarations mapped to canonical capability resource kinds; preserve shared provider tables, cross-interface aliases, stale generations and async resource ownership. Qualify simultaneous heterogeneous graphs and real socket corpus before WIT database resource projection. Fresh native/spec CI required; no complete local build claimed.

## 43. M6d.2 execution-local host nominal bindings (#404, #446)

M6d.1 #481 merged at `f31a21fb31d384607f5bf2bd5612da2b84f2341c`, exact HEAD `128df3557a2e2a8254306cc3c777409cd70123e6`, Native #994 8/8 and Spec #578 13/13.

Reuse the existing instantiated Component type view and its exact-size identity records. Each record has one host owner pointer and nonzero provider-local resource kind; nested interface graphs borrow the same view. Synchronous host resource imports also instantiate a view, preserving their existing declaration equality semantics; async generative keys remain unchanged. Link-time signature binding records one declaration-to-owner/kind correspondence, rejects conflicting declarations/kinds, and is sealed before Core instantiation. Runtime shape checks can only confirm existing bindings. The existing pure claim/lower/lift/drop router now receives the current graph scope. Filesystem descriptors, stream input/output/error, pollables, TCP/network/UDP/resolve resources all use this single binding store; cross-interface references use the actual attached owning capability. Remove shared nominal fields, network identity arrays, lazy per-capability binding helpers and the sequential-reset/quiescence workaround. Native provider tables, generation checks and shared runtime state remain unchanged; no public API or ABI change.

Existing private direct adapter tests create the actual type view explicitly rather than relying on mutable provider identity fields. The type-view regression checks two simultaneous scopes using the same declaration for distinct host resource kinds, nested aliases, conflict rejection, sealing, untouched decoded source and destruction independence. Preserve all existing WASI resource and Component suites. This is a production binding migration, not closure of #404; the next gate must execute two heterogeneous decoded Components simultaneously against one WASI02 context and qualify the real socket corpus, including exact drop and stale-handle behavior. No new workflow, CTest registration, compatibility path or local complete build claimed.

## 44. M6d.3 simultaneous heterogeneous Component execution (#404, #446)

M6d.2 #482 merged at `0985251a32de1188e235146de4d271af2d021128`, exact HEAD `90e127ceff1688f74b1a00c18f15f9efcd843334`, Native #996 8/8 and Spec #579 13/13.

Replace the sequential stream-poll-block and socket-create-tcp invocations in the existing WASI02 toolchain corpus CTest with one interleaved execution against one actual WASI02 context. Both pinned wasm-tools Component binaries are decoded unchanged; their type/alias/export section counts produce overlapping resource declaration 12 (pollable versus TCP socket). Assert an actual overlapping declaration in the exec-local sealed views and different owning capability pointers. Park the stream call with its input-stream and pollable live; create the TCP Component, execute the original indirect result<own<tcp-socket>, error-code> import and canonical drop exactly once; verify the TCP canonical table is empty, destroy the peer, and check the still-live stream table and unchanged host wait. Complete the original wait and require exact one-time stream/poll/TCP provider destructor counts and empty canonical tables. Provider callbacks are controlled test fixtures, not actual OS sockets. Existing independent resume, generation, canonical memory, filesystem, stream and poll suites remain unchanged. No production or public ABI change, no new workflow, test executable, fixture generation or consumer/probe. Exact-head native CI required before closing #404; no new pass claimed.

## 45. M6e.1 public typed Component host import registration (#446)

M6d.3 #483 merged at `0f9a28b93d24f18983b63c902a14aa502c2f3502`, exact HEAD `d54478a80eed3b411c2144962c77934928d7dd08`, Native #998 8/8, Linux 249/249 and DB ASan/UBSan 10/10. Actual simultaneous heterogeneous Component resource/canonical memory/host-wait tests passed; #404 closed.

M6e.1 adds the installed component_import.h and turbowasm_component_instance_create_with_host_imports for arbitrary synchronous **resource-free** application interfaces. The existing private can_bind/invoke callback typedefs and canonical type references/kinds become the public declarations (one definition); graph and canonical value layouts stay opaque. Expose signature/type/child reflection including named record/variant/enum/flags members, borrowed canonical value access, and a checked deep-copy result setter reusing existing public-to-canonical conversion and canonical validation. Host registration adapts descriptors into the existing disjoint import router and common retained constructor; descriptors are copied and contexts remain borrowed. Unknown or duplicate claims fail link; resource/endpoint signatures are not admitted. Resumable callbacks may use the existing host_call wait contract. No new provider tables, protocol, duplicate codec or WIT DB API yet.

Migrate the existing wide indirect-lowering test provider to these public reflection/value APIs; qualify a real application-named host.wide import with 17 typed parameters and tuple result on memory32/memory64, existing interpreter/MIR targets, exact shape and duplicate rejection, descriptor snapshot/retained source lifetime, and constructor allocation failures. Reject an imported own/borrow fixture until its public resource boundary is implemented. Existing canonical OOM/invalid-memory cases keep using that same callback. No added test executable or CI workflow; exact native/spec CI required. M6e.2 must add nominal owner/kind registration and safe own result publication/rollback and destructor qualification; actual database WIT projection and release remain open. No complete local build claimed.

## 46. M6e.2a public nominal resource imports and owned result publication (#446)

M6e.1 #484 merged at `c8c35a06fa1ce976928c202b3e4910cca4225ae9`, exact HEAD `a8169984aae6f9ef9c169b6ff118599222f24610`, Native #1000 8/8 and Spec #580 13/13.

Extend the same installed component_import.h descriptor with resource_kind, resource_check and resource_drop (all or none). The existing retained import descriptor array owns the copied public descriptor and is itself the stable per-exec nominal owner. Resolve exact imported interface/resource export names in the existing resource-import initialization; reject duplicate claims or conflicting owner/kind bindings before Core start. No second resource table, no database-specific Runtime import. The public constructor keeps one canonical import router; ordinary resource-free functions still use the same callbacks. Top-level borrow parameters and direct own or result<own<T>,E> outputs (resource-free E) are admitted only for the matching resource provider. The checked borrow accessor exposes an opaque provider-local generation token; no native pointers. Own parameters and arbitrary nested resource aggregates remain gated.

The own-result setter validates the actual named type and live provider token. Successful setter transfers the unique destructor obligation; failure leaves it with the provider. Reuse the existing component_import_resource_loan and staging/commit/rollback logic for host and local owned results. Lowering failure removes any staged canonical handle and consumes the provider obligation once. Ordinary result_set can encode a resource-free error arm without fabricating an own. Synchronous final instance teardown retires remaining bound imported owns through the canonical table and selected provider. Explicit drop and internal destruction report errors; the existing void public instance destructor has no status channel. No compatibility layer or resource engine.

Existing component_wasi_resources_test now executes the original stream/poll fixture through the generic public registration: duplicate declaration rejection, own results, checked cross-kind borrow rejection, retained host wait, independent owner destruction and stale generation check. The original wasm-tools TCP result<own<resource>,enum> fixture verifies the actual indirect result path, forced canonical allocation failure after successful own setter, exactly once rollback/drop, error arm and subsequent fresh generation. Existing WASI and Component suites remain; no added CI job or CTest executable. This is M6e.2a, not full WIT database support. Actual execution on the new HEAD is CI-required; no complete local build claimed. Remaining M6e.2 gates include own arguments and richer nested resource publication only if needed by WIT, as well as public composition with WASI02. M6e.3 defines and implements SQL/Redis projection on the existing manager/worker.

## 47. M6e.2b WASI02 and application host import composition (#446)

M6e.2a #485 merged at `44b43226e9ffe0b965aac6c62097a4ad108afd8d`, exact HEAD `023ed88037a63ef34257a974b813471304e2f27f`, Native #1002 8/8, Spec #581 13/13, Linux 249/249 including public resource tests, DB ASan/UBSan 10/10 and live databases.

Add synchronous turbowasm_wasi02_component_instance_create_with_host_imports. The ordinary WASI02 public constructor now delegates to the same retained constructor with an empty application descriptor array; delete its duplicate allocation/retention/exec construction. Native and public descriptors enter one existing import router and one sealed nominal binding view. Pin WASI02 before constructor allocation/link callbacks and release on failure or final retained-instance destruction. Explicit namespace policy: wasi: belongs to the native capability set in composed instances; an application function/resource claim there fails link, including a disabled capability. No fallback or registration-order override. Standalone public imports retain their existing contract. No new execution engine or resource table.

Extend the existing WASI02 corpus CTest with an explicitly encoded Component binary (not a wasm-tools-generated corpus fixture): one real native clock import and an application resource open/read/drop, both executed by the same Core module; verify typed result and exact provider drops. Reject missing application import, attempted native function override and attempted native resource claim using the existing TCP fixture. A second export traps after publishing an application own; final instance teardown must drain it once and reject its stale provider generation. Existing pinned corpus and shared-context regressions remain. No new CI job or CTest executable. Exact-head native/spec qualification required; no local full build or new pass claimed. WIT DB can use top-level borrow and own results plus canonical drop; own arguments/arbitrary nested resource ownership are not required by the planned projection and remain gated. Next define the application-owned SQL/Redis WIT and adapt to the same manager/worker, not a new provider engine.

M6e.2b CI correction: exact Native #1004 failed on all five desktop profiles at the new manually encoded fixture's Component load assertion; Android builds and Spec #582 passed. The final Core export-alias section encoded sort/core-sort/alias-kind/name, omitting the required Core instance index in both run/trap entries. Insert the actual relay instance index 1 for both entries and update the section length (16 -> 18). No production change; retain the full mixed execution and trap cleanup assertions. Emit the actual load status on a future failure. Corrected alias payload was independently decoded to its two complete records; fresh exact-head CI must still qualify the entire Component.

## 48. M6e.3a WIT contract and deferred resource relinquishment (#446)

M6e.2b #486 merged at `e8d117437a11df7057eab45416b7dc8a2363edb3`, exact HEAD `c5b2dd6bc556d4a6fd7b33deb1f1796302e962ed`, Native #1005 8/8 and Spec #583 13/13. The mixed native WASI/application resource execution and trap drain passed after correcting the fixture's two Core alias instance indices.

Define the application-owned `turbodb:database@0.1.0` WIT contract in `guest/wit/database.wit`, staged with the guest source SDK. The shared resources interface owns operation, SQL connection, Redis connection, transaction and cursor types; sql/redis interfaces open only approved aliases. Methods borrow self, return typed values or result<own, error>; no raw SQL/addresses/credentials, no arbitrary nested resource transfer. Admission statuses and execution outcomes are distinct. Typed operation accessors project existing bounded receipt bytes (SQL affected rows, query metadata, pages, Redis value); take only the matching successful resource opcode once. Null and empty byte/string values remain distinct. Explicit commit/rollback/close return operations and require their real terminal receipts; closing a resource makes its native identity unavailable, and later canonical destructor must not replay it. WIT is a new interface definition, not a claim that the Component adapter is already implemented or validated by wasm-tools.

Canonical drop cannot suspend or promise immediate native close. Extend the existing manager slots with relinquished bits, no queue, extra native owner or allocation. A valid drop revokes new submissions or take but preserves the actual in-flight operation, parent pins, native owner and receipt. Generalize the existing shutdown loop into one cleanup engine: while live, select only relinquished obligations; after stop/detach select all remaining obligations. CANCEL/DISPATCH are single owner actions; WAIT requires completion; PINNED indicates a live guest dependency or full operation quota and must not spin; RETIRED exposes the real receipt; automatic CLOSE failure remains sticky BLOCKED across final shutdown and requires explicit trusted drain proof. A live running explicit CLOSE is not cancelled by its abandoned receipt. No automatic replay of an automatic cleanup close. The existing host-only receipt/cleanup APIs still inspect relinquished records; the future Component adapter must retire guest handles immediately and authenticate every borrow before using the manager. Core ABI admission/discard/shutdown stays the same when no live relinquishment is used.

Extend the existing lifecycle CTest: drop parents before descendants, continue a child fetch, revoke stale/wrong-kind tokens, cancel abandoned work once, preserve UNKNOWN and close cursor/transaction/connection in dependency order, dispose an untaken late successful open in the same operation slot and retain a failed automatic close through shutdown without replay. No new workflow, test executable or separate provider. M6e.3b will connect the common bridge dispatch/await and owner cleanup progress to this manager API, map opaque i32 Component reps to full manager IDs without truncation, authenticate per-exec provider context and qualify WIT shape/result decoding. WIT text and new native code have not been compiled or executed locally; native CI required.

## 49. M6e.3b.1 shared bridge operations and bounded Component tokens (#446)

M6e.3a #487 merged at `cf7e3a5b2f88a32c73ef811a89bede886b7fddc6`, exact HEAD `8a847d6854d6f08ac894729d87de66483970830c`, Native #1007 8/8, Spec #584 13/13, Linux 249/249, database ASan/UBSan 10/10 and live MySQL/Redis interpreter/MIR. WIT file staged; parser and Component WIT execution not yet qualified.

Reuse the existing manager's monotonic IDs: a fresh Component manager selects a nonzero u32 guest-token ceiling before first admission. Both operation and prospective resource IDs are reserved in range before dispatch; no translation table, truncation or generation reuse. Core retains its u64 namespace. Private cleanup CLOSE/discard identities retain the full u64 range even after guest admission is exhausted. Successful explicit COMMIT/ROLLBACK/CLOSE in Component mode consumes the native identity and parent pin immediately but retains the logical kind/token in the original bounded slot until canonical drop. New work on that token is rejected; drop of a consumed logical owner retires the slot without a second native call. This intentionally charges the logical owner against its original resource quota until drop. Trusted provider lookup checks kind/nonrelinquished token and operation opcode; internal cleanup operations are not exposed. The new Component mode is a private manager prerequisite, not yet selected by a public constructor.

Factor Core import submit/start/dispatch, cancel and host-wait logic into shared private bridge operations. Core caller authentication and existing ABI are unchanged. Add owner-side live cleanup entry point using the same dispatch of CANCEL/DISPATCH as final shutdown. No second worker, queue, manager or receipt format. Existing lifecycle and bridge tests exercise small real token budgets, consumed transaction owner vs native owner, internal cleanup after guest ID exhaustion, and live abandonment through actual Core import + dispatch and subsequent shutdown. No new test executable or workflow. Next M6e.3b.2 binds the Component frontend to the same bridge with exact instance provenance and typed callbacks; actual WIT adapter/receipt projection still not implemented. New HEAD not locally built; native/spec CI required.

## 50. M6e.3b.2a executable Component database binding and operation methods (#446)

M6e.3b.1 #488 merged at `525a7e828f98577b86629e1e2d15753ac1ff364c`, exact HEAD `de7f90c628b70b0b4302a96398f8ba5533532e93`, Native #1009 8/8, Spec #585 13/13, Linux 249/249 including bridge interpreter/MIR, database ASan/UBSan 10/10 and live MySQL/Redis.

Add provider-neutral `TurboWasm::DatabaseComponent` and installed `database_component.h`, when Component is enabled. No driver dependency: the same bridge manager and Worker/Dispatch serve both frontends, but each bridge selects exactly one frontend before registration. The public host descriptor is copied by the ordinary Component or WASI02 composition constructor. No guest effects before binding. Bind verifies the exact copied DB descriptor, retains the Component instance and authenticates each invocation by its exec-local graph, not its Core module identity or numeric handle. Owner resume/wake/destroy use the exact bound retained Component call and common host-wait checks. Stop, release all public instance/call/value owners, then detach only when the bridge is the last instance owner; canonical destructor cleanup runs while the bridge is live. Owner then uses existing shutdown/worker drain. Core bind/define/resume/wake/destroy paths reject Component mode.

The typed callback table matches actual names, parameter/result shapes, nominal resource kinds and enum/variant/record member names. Support SQL/Redis open; operation poll/await/cancel/receipt and opcode-checked typed take; begin/fetch/commit/rollback/close. Encode approved alias and scalar requests through shared codec and policy admission; no SQL or credentials from guest. Typed admission errors separate from execution outcomes. Ownership publication failure relinquishes the manager token; successful result setter transfers the cleanup obligation to canonical rollback/drop. Canonical drop only marks relinquishment. Native explicit close consumes its native identity once, logical owner remains until drop. The rest of WIT (execute/query/Redis command, affected rows, metadata, page and Redis value) remains unclaimed until the next slice, not a silent fallback.

Existing database bridge interpreter/MIR CTests additionally execute an explicitly encoded Component subset of the WIT contract: actual resources and cross-interface aliases, SQL open, await, take and close with shared canonical memory; unbound, foreign graph/call and denied alias checks; two genuine host waits, duplicate wake rejection, explicit close and drop with no replay; abandon pending open via actual canonical drop, late success and owner-driven discard; strict retained detach. Controlled provider, not a live database qualification. No new workflow or CTest executable. Fixture is manually encoded, not wasm-tools-generated; WIT parser and complete database Component fixture validation remain open. New HEAD has not been locally built/executed. Native/spec CI required.

## 51. M6e.3b.2b typed WIT requests and data receipts (#446)

M6e.3b.2a #489 merged at `7e45b3c42c9bf7b826deb18e8806dbf4724a095f`, exact HEAD `c5ff3c7d9a41add3c73bfdcb236b591c012b772c`, Native #1011 8/8, Spec #586 13/13, Linux 249/249 and database ASan/UBSan 10/10. The actual Component binding and wait tests passed; DatabaseComponent SDK installed.

Complete the remaining WIT method table: SQL connection/transaction execute/query, Redis command, operation affected-rows/metadata/page/redis-value. Link only exact signatures, field/case names and nominal types. The existing WIT value tags map to tw_db_parameter, using the shared tw_db_write_sql_request / tw_db_write_redis_request and manager policy; no new wire grammar, raw SQL or provider dispatch. Bounded temporary descriptor and byte storage uses the active Runtime allocator, with input counts limited by the existing request buffer's minimum wire size and total binary scratch by request capacity. Manager still owns the single admission policy and operation snapshot.

Typed receipts require matching opcode and terminal success; preserve admission versus execution error variants. Decode the existing bounded native receipt bytes using the shared reader/value codec. SQL metadata and pages preserve UTF-8 strings, all scalar tags, null versus empty text/blob; Redis preserves binary and nil. Structural counts are bounded by receipt bytes before allocation; use temporary public value views and release all nodes immediately after the existing canonical result setter copies them. No persistent output table. Truncated/malformed/trailing native receipt data returns a Runtime error, not a fabricated database outcome. Temporary conversion allocations are Runtime allocations in addition to the bridge's persistent host-byte budget.

Extend existing database bridge interpreter/MIR CTests with a manually encoded Component data fixture, actual shared canonical memory/realloc and resource calls. Controlled provider verifies nine SQL argument values via the existing reader and returns affected rows, metadata, typed page and Redis HSET/GET replies. Guest verifies typed data, wrong-opcode rejection, failure outcome, malformed-success receipt rejection, and owner-side drop order. No additional CTest executable, CI job or database engine. The new fixture is not generated/validated by wasm-tools, and the complete WIT source toolchain/live SQLite/MySQL/Redis Component qualification remains M6e.4. New native CI required; no local full build claimed.

## 52. M6e.4a live SQLite Component qualification (#446)

M6e.3b.2b #490 merged at `475bbae4a746c7c8c744457949ce2252f864db93`, exact HEAD `1dadbec0d8799884448dcffd9ad78e798c218796`, Native #1013 8/8, Spec #587 13/13, Linux 249/249, database ASan/UBSan 10/10, bridge interpreter/MIR and live Core database tests all passed.

Extend the existing native SQLite interpreter/MIR tests, not a new test executable or workflow. Use the exact existing SQLite database file, ORM driver, approved statement templates, read-only policy, bounded 4-operation table and 112-byte result pages. The actual Component binary imports the WIT resource method subset; canonical lower/lift, shared guest memory/realloc, real database Component adapter, original Manager, Dispatch, Worker and native SQLite provider. It must park 17 times, each completed only by native Worker progress and owner wake. Between resumes retire only relinquished success receipts; never silently dispatch an implicit close in this explicit-cleanup test. All 17 receipts and the canonical resource table must drain, then the checked detach/shutdown must report DONE and the worker joins.

The guest commits id17 and rolls back id18 through resource methods, checks affected rows, rejects a write on readonly, queries id17, validates metadata and two pages (integer, binary, null, empty blob/text, f64, UTF-8), verifies id18 query is empty/EOF, and explicitly closes both cursors and connections. After the worker and provider join, trusted independent SQLite read verifies exactly rows 7, 11, 17 (payload bytes exact), so rollback and persistence are not inferred from guest receipts. Existing Core and compiled C guest tests remain. MIR qualification attaches real backends and requires the relay export compiled. No production change. The new fixture is explicitly encoded and is not a wasm-tools-generated WIT client. Actual WIT parser/toolchain provenance and real MySQL/Redis Component qualification are subsequent gates; fresh CI is required.

## 53. M6e.4b live TLS MySQL and ACL Redis Component qualification (#446)

M6e.4a #491 merged at `e7960cb9d485da7465bc442c16fc48508c38b793`, exact HEAD `87ecba40a552622a2fe74826af5d453054324142`, Native #1015 8/8, Linux 249/249, DB ASan/UBSan 10/10, including live SQLite Component interpreter/MIR and independent persisted rows. Master CI required on merged HEAD.

Extend the existing Linux x64 MySQL and Redis interpreter/MIR tests, using the same Component owner runner, manager, bounded operation tables, native worker and actual service credentials. No production code, driver, CI workflow or CTest executable change. The runner now explicitly counts expected failed-no-effect receipts (zero for SQLite); no UNKNOWN or unaccounted failures accepted, and all canonical handles must be explicitly dropped with no implicit close in this gate.

MySQL Component imports the SQL/operation/transaction/cursor subset. Require wrong TLS hostname rejection, then 17 real host waits including one failed-no-effect receipt, approved read-committed transactions commit id27 and rollback id28, affected rows, writer close, SELECT-only connection denies INSERT, typed metadata/row page with binary payload and NULL, absent id28 and EOF, explicit cursor/connection close. Reuse the independent server-side persistence oracle `cmake/ci/mysql-live-verify.sh`, adding id27 to the exact expected committed rows in both tables, rejecting id28 and all other unexpected rows. Existing fault-account COMMIT/ROLLBACK assertions unchanged.

Redis Component imports operation/redis connection subset: bad ACL credentials produce failed-no-effect; 24 real host waits including that one failure, all six admitted commands, binary key/hash field/value, SET text OK, integer results, nil versus empty blob, close/reopen persisted key, delete and verify absence, read-only alias denies SET before dispatch. Uses independent instance-component namespace and removes test keys. Existing Core mixed, fault, namespace and compiled C client acceptance remains. Both fixtures are manually encoded Component binaries with shared memory and realloc, not generated from the WIT source. The full WIT parser/toolchain-produced client is still an outstanding gate. New tests have not run locally against live services; exact native CI required before claiming qualification.

## 54. M6e.4c WIT-derived standard Component qualification (#446)

M6e.4b #492 merged at `bb66f0ce1ae5b201cbb78f22bbe032e5797dc8d5`, exact HEAD `7d97938232155f88f4fb8846854dc8b171c19448`, Native #1017 8/8 and Spec #588 13/13. Live SQLite, TLS MySQL and ACL Redis Component acceptance completed on the existing native test matrix.

Standard componentization must not be inferred from the hand-encoded fixtures. Use the already pinned wasm-tools 1.260.0 release and digest from the WASI02 corpus, factoring one download helper. In the existing Linux x64 native job, parse the actual shipped database.wit package, append only a test export world, parse the Core WAT client, embed WIT and run `component new`, validate the emitted Component and check its target world. Archive the unmodified generated binary, printed WIT/WAT, hashes and provenance with diagnostics. Existing SQLite interpreter/MIR and sanitizer CTests execute that exact artifact against the real provider, no new CTest executable or workflow. Read-only query for persisted id17, typed metadata and pages, explicit close/drop, six actual host waits and all six receipts retired, independent persistence unchanged. All MIR qualification resolves the actual lifted export rather than assuming fixture-specific instance indices.

Pinned wit-component uses ordinary Core shim functions in inline instance exports and an imported table for fixup when a lower needs guest memory. Extend the existing named-function linker entries to represent either a native host callback or an exact borrowed Core function provider/index. Bind both namespace exports and named aliases through one existing guest function signature/store validation path. No host trampoline, special shim recognizer, synthetic Component transformation or fallback. Core table import continues through existing define_instance and existing table linkage.

The guest Core program is handwritten WAT, not generated C/Rust bindings. The Component itself is generated directly from shipped WIT by standard wasm-tools; this is not a claim of general language-bindgen compatibility. Pinned tool download is unavailable in the local environment, so actual generation, linker build and runtime qualification await exact-head CI.

## 55. M7 C Component toolchain and SQLite inventory application (#440)

The [inventory guest](../examples/guest/database_inventory.c) uses C bindings
generated from [the shipped WIT](../guest/wit/database.wit) and the pinned
[WASI 0.2 wall-clock WIT](https://github.com/WebAssembly/wasi-clocks/blob/71e486b1b44a49687dbe17d5b979d6da6112c7f2/wit/wall-clock.wit).
It reads the host clock, opens the granted `inventory` alias, writes the
timestamp and binary payload through `item.record`, and reads both typed
values back in two bounded pages through `item.get`. It then closes the
cursor, commits and releases the connection. A fresh native connection
verifies the persisted seconds, nanoseconds and exact blob.

The host installs the file path, SQL templates and quotas. The fixture in
[`database_sqlite_test.c`](../wasm/tests/database_sqlite_test.c) shows that
configuration. The [host call loop](../wasm/tests/database_guest_test.h)
binds the Component imports, advances the worker between waits, retires
receipts and drains before destroying the provider. The application traps
on a failed import or unexpected result. The host can then detach and
drain through the existing shutdown path without replaying a write or
COMMIT.

Build from the repository root with the verified releases of
[wit-bindgen 0.63.0](https://github.com/bytecodealliance/wit-bindgen/releases/tag/v0.63.0),
[WASI SDK 34](https://github.com/WebAssembly/wasi-sdk/releases/tag/wasi-sdk-34)
and [wasm-tools 1.260.0](https://github.com/bytecodealliance/wasm-tools/releases/tag/v1.260.0).
The script generates an application world that includes the shipped
database interfaces, imports the official wall clock and adds the `run`
export. It verifies the upstream clock WIT digest, compiles a WASI SDK
reactor and validates the Component against that world.

```bash
bash examples/guest/build_database_inventory.sh \
  /path/to/wasm-tools /path/to/wit-bindgen /path/to/wasi-sdk/bin/clang \
  "$PWD/build/database-inventory"
export TW_DB_COMPONENT_C_PATH="$PWD/build/database-inventory/client.component.wasm"
preset=llvm-native-release-user
cmake --preset "$preset" -DBUILD_TESTS=ON -DTURBOWASM_ENABLE_MIR_JIT=ON
cmake --build --preset "$preset"
ctest --preset "$preset" -R '^turbowasm_database_sqlite(_mir)?_test$' --output-on-failure --no-tests=error
```

Use the native preset with the locked SDK environment and `BUILD_TESTS=ON`.
Use `TURBOWASM_ENABLE_MIR_JIT=ON` to include the MIR test. The existing
Linux x64 native job builds the example and archives the bindings, exact
Component, digests and provenance. Its existing interpreter/MIR tests use
the generated artifact and require nine host waits, nine retired receipts
and an empty resource table. The build tools are test and example inputs
with pinned versions and digests. The Runtime and Database SDKs retain
their existing dependencies and API. The separate WAT coverage still
qualifies the minimal componentizer path. Rust toolchain qualification
remains open for M7.

### M7c and M7e composition and inventory grants

The Component is instantiated through
`turbowasm_wasi02_component_instance_create_with_host_imports`. The
WASI 0.2 context owns the clock callback. The per-instance database bridge
owns guest receipts and handles. Its worker owns all native SQLite
connections and publishes completions back to the Wasm owner. The
inventory CTests reject instantiation with either import set missing,
check WASI context retention, and require one clock call and nine
database waits on the same guest invocation. Destroy the call and
instance, detach and drain database resources, then destroy the WASI
context. No guest pointer is retained across the database wait.

The inventory host grants one writable alias and two named parameterized
statements. One connection, transaction and cursor can be live. Two
operation slots let the next admitted call overlap retirement of the
previous receipt. The grant caps a request at 96 bytes, a result page at
80 bytes, a materialized result at two rows, and a request at four SQL
parameters. The native ORM snapshot has a separate 1 KiB budget. It needs
a five-column SQLite limit for the underlying table schema even though
the guest query projects four columns. This is a property of the locked
[TurboDB SQLite driver](https://github.com/qigao/turbodb/blob/v0.1.9/orm/backends/sqlite/backend.c).

The application verifies `DENIED` for another alias and a statement
outside the grant. It verifies `LIMIT` for a second connection and an
oversized fetch, then completes the original transaction. These denials
produce no extra native dispatch. The host sets 128 KiB module and 1 MiB
linear memory limits and verifies module rejection just below the
artifact's size before instantiation. These are application-host limits.
The inventory run does not cover asynchronous WASI I/O or downstream
process-level execution.
