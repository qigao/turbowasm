#ifndef TURBOWASM_COMPONENT_EXEC_H
#define TURBOWASM_COMPONENT_EXEC_H

#include "component_binary.h"
#include "component_type_view.h"
#include "component_core_call.h"
#include "component_resource_binding.h"
#include "component_task_builtin.h"
#include "component_endpoint.h"
#include "component_exec_async_resource.h"

#include <instance.h>
#include <link.h>
#include <module.h>
#include <status.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum turbowasm_component_exec_core_function_kind {
    TURBOWASM_COMPONENT_EXEC_CORE_FUNCTION_INVALID = 0,
    TURBOWASM_COMPONENT_EXEC_CORE_FUNCTION_INSTANCE,
    TURBOWASM_COMPONENT_EXEC_CORE_FUNCTION_RESOURCE_BUILTIN,
    TURBOWASM_COMPONENT_EXEC_CORE_FUNCTION_CANON_LOWER,
    TURBOWASM_COMPONENT_EXEC_CORE_FUNCTION_ASYNC_BUILTIN
} turbowasm_component_exec_core_function_kind;

typedef struct turbowasm_component_exec_core_function {
    turbowasm_component_exec_core_function_kind kind;
    uint32_t instance_index;
    uint32_t function_index;
    uint32_t resource_builtin_index;
    uint32_t canon_lower_index;
    uint32_t async_builtin_index;
} turbowasm_component_exec_core_function;

typedef struct turbowasm_component_exec_core_memory {
    uint32_t instance_index;
    uint32_t memory_index;
} turbowasm_component_exec_core_memory;

typedef struct turbowasm_component_exec_realloc_context {
    turbowasm_instance *instance;
    uint32_t function_index;
    turbowasm_component_pointer_type pointer_type;
    bool *may_leave;
    turbowasm_host_call *call;
    turbowasm_trap *trap;
    turbowasm_component_task_domain *domain;
    /* Retained cross-instance result conversion runs on this task's Core stack. */
    turbowasm_component_task *progress_task;
} turbowasm_component_exec_realloc_context;

typedef struct turbowasm_component_exec_async_builtin {
    turbowasm_component_task_builtin binding;
    turbowasm_component_exec_realloc_context realloc_context;
} turbowasm_component_exec_async_builtin;

typedef struct turbowasm_component_exec_async_limits {
    uint32_t tasks;
    uint32_t handles;
} turbowasm_component_exec_async_limits;

typedef struct turbowasm_component_exec_resource_context {
    struct turbowasm_component_exec *exec;
    uint32_t resource_type;
    turbowasm_host_call *call;
    turbowasm_trap *trap;
    turbowasm_component_task *progress_task;
} turbowasm_component_exec_resource_context;

typedef struct turbowasm_component_exec_resource_builtin_context {
    struct turbowasm_component_exec *exec;
    turbowasm_component_resource_binding *binding;
    turbowasm_component_resource_builtin_kind kind;
    uint32_t resource_type;
    bool external;
} turbowasm_component_exec_resource_builtin_context;

/*
 * Internal typed Component-import execution boundary.
 *
 * The generic Component layer owns import/index-space and canonical-ABI
 * semantics. Capability layers such as WASI 0.2 supply callbacks here without
 * teaching Core Runtime or the Component parser any capability-specific name.
 */
typedef bool (*turbowasm_component_import_can_bind_fn)(
    void *context,
    turbowasm_component_name instance_name,
    turbowasm_component_name function_name,
    const turbowasm_component_type_graph *graph,
    turbowasm_component_type_id function_type);

typedef turbowasm_status (*turbowasm_component_import_invoke_fn)(
    void *context,
    turbowasm_host_call *call,
    turbowasm_component_name instance_name,
    turbowasm_component_name function_name,
    const turbowasm_component_type_graph *graph,
    turbowasm_component_type_id function_type,
    const turbowasm_component_value *arguments,
    size_t argument_count,
    turbowasm_component_value *out_result,
    turbowasm_trap *trap);

typedef turbowasm_status
(*turbowasm_component_import_resource_drop_fn)(
    void *context,
    const turbowasm_component_type_graph *graph,
    uint64_t resource_identity,
    uint32_t handle);

/* Private stackful async host boundary. The capability owns context through exec
 * teardown. Arguments belong to the call until terminal delivery; clear cells
 * when moving values and stop accessing them before task.return/task.cancel.
 * The callback may wait, must explicitly resolve/cancel, and unwinds on forced
 * interruption. A bare YIELDED return does not preserve its stack and is invalid. */
typedef turbowasm_status (*turbowasm_component_import_async_invoke_fn)(void *context,
    turbowasm_component_task *task, turbowasm_host_call *call,
    turbowasm_component_name instance_name, turbowasm_component_name function_name,
    const turbowasm_component_type_graph *graph, turbowasm_component_type_id function_type,
    turbowasm_component_value *arguments, size_t argument_count);

typedef struct turbowasm_component_exec_imports {
    void *context;
    turbowasm_component_import_can_bind_fn can_bind;
    turbowasm_component_import_invoke_fn invoke;

    /* Optional imported-resource canonical boundary. Values contain provider
     * handles; Core sees only this exec's canonical table handles. resource_drop
     * consumes the provider's logical handle even when its destructor fails. */
    turbowasm_component_resource_lower_fn resource_lower;
    turbowasm_component_resource_lift_fn resource_lift;
    turbowasm_component_import_resource_drop_fn resource_drop;
    /* Private async resolver; no guest execution. Provider must already be
     * initialized. The consumer retains it after validating the selected lift. */
    turbowasm_status (*async_target)(void *context,
        turbowasm_component_name instance_name, turbowasm_component_name function_name,
        const turbowasm_component_type_graph *graph, turbowasm_component_type_id function_type,
        struct turbowasm_component_exec **provider, uint32_t *adapter_index);
    /* Optional private resource resolver. TYPE_MISMATCH means not claimed;
     * success returns a root resource type in an initialized async provider. */
    turbowasm_status (*resource_target)(void *context,
        turbowasm_component_name instance_name, turbowasm_component_name resource_name,
        struct turbowasm_component_exec **provider, uint32_t *resource_type);
    /* Mutually exclusive with async_target in one capability set. */
    turbowasm_component_import_async_invoke_fn async_invoke;

    /* Required for synchronous resource adapters. Pure nominal ownership
     * query: no handle lookup, allocation, mutation or destructor. The
     * router selects one owner before calling any resource operation. */
    bool (*resource_claim)(void *context, const turbowasm_component_type_graph *graph,
        uint64_t resource_identity);
} turbowasm_component_exec_imports;

typedef struct turbowasm_component_exec_canon_lower_context {
    struct turbowasm_component_exec *exec;
    turbowasm_component_name instance_name;
    turbowasm_component_name function_name;
    const turbowasm_component_type_graph *graph;
    turbowasm_component_type_id function_type;
    uint32_t local_adapter_index;
    struct turbowasm_component_exec *async_provider;
    uint32_t async_adapter_index;
    turbowasm_component_import_async_invoke_fn async_host;
    void *async_host_context;
    bool is_async;

    turbowasm_component_flat_signature flat_signature;
    turbowasm_host_function_type host_type;
    turbowasm_value_kind
        params[TURBOWASM_COMPONENT_MAX_LOWERED_PARAMS];
    turbowasm_value_kind
        results[TURBOWASM_COMPONENT_MAX_FLAT_RESULTS];

    bool uses_memory;
    turbowasm_component_canonical_memory memory;
    turbowasm_component_exec_realloc_context realloc_context;
} turbowasm_component_exec_canon_lower_context;

typedef struct turbowasm_component_exec {
    const turbowasm_component_binary *binary;
    turbowasm_component_type_view *type_view;

    turbowasm_module *core_modules;
    uint32_t core_module_count;

    turbowasm_instance *core_instances;
    uint32_t core_instance_count;

    turbowasm_component_exec_core_function *core_functions;
    uint32_t core_function_count;

    turbowasm_component_exec_core_memory *core_memories;
    uint32_t core_memory_count;

    turbowasm_component_exec_realloc_context *realloc_contexts;

    turbowasm_component_resource_table resource_table;
    turbowasm_component_resource_binding *resource_bindings;
    turbowasm_component_exec_resource_context *resource_contexts;
    uint32_t resource_binding_count;

    turbowasm_component_exec_resource_builtin_context
        *resource_builtin_contexts;

    /*
     * imports is the synthetic router used by existing execution paths.
     * import_sets is a shallow owned copy of capability descriptors; each
     * descriptor context remains caller-owned and borrowed.
     */
    turbowasm_component_exec_imports imports;
    turbowasm_component_exec_imports *import_sets;
    uint32_t import_set_count;

    turbowasm_component_exec_canon_lower_context
        *canon_lower_contexts;

    turbowasm_component_core_call_adapter *functions;
    uint32_t adapter_count;

    uint32_t *function_adapter_indices;
    uint32_t function_count;

    turbowasm_component_task_domain task_domain;
    /* Lift-only codec: no shared lower reservations across retained calls. */
    turbowasm_component_endpoint_codec async_endpoint_lift;
    turbowasm_component_exec_resource_codec async_resource_lift;
    uint32_t async_resource_owners, async_buffer_owners;
    turbowasm_component_task_binding *async_functions;
    turbowasm_component_exec_async_builtin *async_builtins;
    struct turbowasm_component_exec_async_call *async_calls, *async_calls_tail;
    uint32_t async_call_count;
    uint32_t async_import_owners;
    bool async_driving;

    bool may_leave;
    bool initialized;
} turbowasm_component_exec;

/*
 * Instantiate the supported synchronous Component graph using the shared Core
 * linker and alias resolver. Capability imports use the typed entries below.
 * Async metadata requires the explicit private async entry; public admission
 * remains gated until retained host ownership is integrated.
 * The executable borrows the decoded Component binary and its source bytes.
 */
turbowasm_status turbowasm_component_exec_init(
    turbowasm_component_exec *exec,
    const turbowasm_component_binary *binary);

turbowasm_status turbowasm_component_exec_init_with_imports(
    turbowasm_component_exec *exec,
    const turbowasm_component_binary *binary,
    const turbowasm_component_exec_imports *imports);

/*
 * Internal composition boundary for disjoint typed capability providers.
 * The descriptors are shallow-copied by the exec; descriptor contexts remain
 * borrowed and must outlive the exec.
 */
turbowasm_status turbowasm_component_exec_init_with_import_sets(
    turbowasm_component_exec *exec,
    const turbowasm_component_binary *binary,
    const turbowasm_component_exec_imports *import_sets,
    size_t import_set_count);

/* Drop an abstract resource already removed from its canonical table. */
turbowasm_status turbowasm_component_exec_resource_release(
    turbowasm_component_exec *exec, uint64_t identity, turbowasm_value rep);

/* Private staged async integration. Explicit nonzero bounded quotas; borrows
 * binary/source bytes. Local resource/endpoint values use invocation- or
 * buffer-owned transactions; imported resources bind defining-instance identities
 * and foreign borrows belong to the receiving task's explicit scope.
 * No public Component loader calls this entry. */
turbowasm_status turbowasm_component_exec_init_async(
    turbowasm_component_exec *exec, const turbowasm_component_binary *binary,
    const turbowasm_component_exec_async_limits *limits);
/* Same retained private entry, with synchronous capabilities and/or async
 * instance targets, including resource-bearing signatures with resolved identities. */
turbowasm_status turbowasm_component_exec_init_async_with_import_sets(
    turbowasm_component_exec *exec, const turbowasm_component_binary *binary,
    const turbowasm_component_exec_async_limits *limits,
    const turbowasm_component_exec_imports *imports, size_t import_count);
/* Validate and retain one already resolved imported async lift. */
turbowasm_status turbowasm_component_exec_async_bind(
    turbowasm_component_exec_canon_lower_context *lower,
    turbowasm_component_exec *provider, uint32_t adapter_index);
/* Returns a borrowed immutable lift binding. Copy it and install invocation
 * prepare/resolve hooks before task_create against exec->task_domain. */
turbowasm_status turbowasm_component_exec_async_export(
    const turbowasm_component_exec *exec, const uint8_t *name, uint32_t name_size,
    const turbowasm_component_task_binding **out);
/* Owner-thread driver: at most max_quanta FIFO call turns, each with options as
 * its fresh budget. Does not drive externally owned exported tasks. Return the
 * first call error; successful pending work yields. out_pending includes Core
 * continuations and completed calls awaiting terminal delivery/handle drop. */
turbowasm_status turbowasm_component_exec_async_poll(turbowasm_component_exec *exec,
    uint32_t max_quanta, const turbowasm_execution_options *options, uint32_t *out_pending);
/* Private failure teardown after exported caller tasks are destroyed. A non-OK/non-YIELDED
 * reason fails retained subtasks, then unwinds their tasks before releasing
 * memory/loans. Pinned/in-conversion owners reject abort and remain retryable. */
turbowasm_status turbowasm_component_exec_async_abort(turbowasm_component_exec *exec, turbowasm_status reason);
/* Internal host binding selected by the shared inline-provider linker. */
turbowasm_status turbowasm_component_exec_async_lower(void *context, turbowasm_host_call *call,
    const turbowasm_value *arguments, size_t argument_count, turbowasm_value *results,
    size_t result_capacity, size_t *result_count, turbowasm_trap *trap);
/* Allocate one quota-bounded retained buffer transaction for an endpoint builtin.
 * Input uses this exec's canonical memory/realloc options. The caller releases
 * it on failed admission; otherwise the endpoint owns it until event delivery.
 * Each copy borrows its explicit driver through commit/rollback and cleanup. */
turbowasm_status turbowasm_component_exec_async_buffer_prepare(void *context, turbowasm_component_buffer *buffer);
/* Refuses live async owners without destroying instances or bindings. */
turbowasm_status turbowasm_component_exec_destroy(
    turbowasm_component_exec *exec);

turbowasm_status turbowasm_component_exec_invoke_export(
    const turbowasm_component_exec *exec,
    const uint8_t *name,
    uint32_t name_size,
    const turbowasm_component_value *arguments,
    size_t argument_count,
    turbowasm_component_value *out_result,
    turbowasm_trap *trap);

typedef struct turbowasm_component_exec_call {
    turbowasm_component_core_execution core;
    bool initialized;
} turbowasm_component_exec_call;

turbowasm_status turbowasm_component_exec_call_create(
    turbowasm_component_exec_call *call,
    const turbowasm_component_exec *exec,
    const uint8_t *name,
    uint32_t name_size,
    const turbowasm_component_value *arguments,
    size_t argument_count);

void turbowasm_component_exec_call_destroy(
    turbowasm_component_exec_call *call);

turbowasm_status turbowasm_component_exec_call_resume(
    turbowasm_component_exec_call *call,
    const turbowasm_execution_options *options);

turbowasm_execution_state turbowasm_component_exec_call_state_get(
    const turbowasm_component_exec_call *call);

turbowasm_yield_reason turbowasm_component_exec_call_yield_reason_get(
    const turbowasm_component_exec_call *call);

bool turbowasm_component_exec_call_pending_host_wait(
    const turbowasm_component_exec_call *call,
    turbowasm_host_wait *out_wait);

turbowasm_status turbowasm_component_exec_call_complete_host_wait(
    turbowasm_component_exec_call *call,
    turbowasm_host_wait wait,
    int status);

turbowasm_status turbowasm_component_exec_call_terminal_status(
    const turbowasm_component_exec_call *call);

turbowasm_trap turbowasm_component_exec_call_trap(
    const turbowasm_component_exec_call *call);

size_t turbowasm_component_exec_call_result_count(
    const turbowasm_component_exec_call *call);

turbowasm_status turbowasm_component_exec_call_take_result(
    turbowasm_component_exec_call *call,
    turbowasm_component_value *out_result);

#endif /* TURBOWASM_COMPONENT_EXEC_H */
