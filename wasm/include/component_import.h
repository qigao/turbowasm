#ifndef TURBOWASM_COMPONENT_IMPORT_H
#define TURBOWASM_COMPONENT_IMPORT_H

#include <component.h>
#include <link.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Public typed synchronous host import boundary. Graphs and canonical values
 * are opaque borrowed objects; no private node or value layout is exposed. */
typedef struct turbowasm_component_type_graph turbowasm_component_type_graph;
typedef struct turbowasm_component_value turbowasm_component_value;

typedef uint32_t turbowasm_component_type_id;

enum {
    TURBOWASM_COMPONENT_TYPE_INVALID = UINT32_MAX
};

typedef enum turbowasm_component_type_kind {
    TURBOWASM_COMPONENT_TYPE_UNDEFINED = 0,
    TURBOWASM_COMPONENT_TYPE_BOOL,
    TURBOWASM_COMPONENT_TYPE_S8,
    TURBOWASM_COMPONENT_TYPE_U8,
    TURBOWASM_COMPONENT_TYPE_S16,
    TURBOWASM_COMPONENT_TYPE_U16,
    TURBOWASM_COMPONENT_TYPE_S32,
    TURBOWASM_COMPONENT_TYPE_U32,
    TURBOWASM_COMPONENT_TYPE_S64,
    TURBOWASM_COMPONENT_TYPE_U64,
    TURBOWASM_COMPONENT_TYPE_F32,
    TURBOWASM_COMPONENT_TYPE_F64,
    TURBOWASM_COMPONENT_TYPE_CHAR,
    TURBOWASM_COMPONENT_TYPE_STRING,
    TURBOWASM_COMPONENT_TYPE_LIST,
    TURBOWASM_COMPONENT_TYPE_RECORD,
    TURBOWASM_COMPONENT_TYPE_TUPLE,
    TURBOWASM_COMPONENT_TYPE_VARIANT,
    TURBOWASM_COMPONENT_TYPE_OPTION,
    TURBOWASM_COMPONENT_TYPE_RESULT,
    TURBOWASM_COMPONENT_TYPE_ENUM,
    TURBOWASM_COMPONENT_TYPE_FLAGS,
    TURBOWASM_COMPONENT_TYPE_FUNCTION,
    TURBOWASM_COMPONENT_TYPE_RESOURCE,
    TURBOWASM_COMPONENT_TYPE_OWN,
    TURBOWASM_COMPONENT_TYPE_BORROW,
    TURBOWASM_COMPONENT_TYPE_INSTANCE,
    /* Private metadata until async execution and the host boundary are ready. */
    TURBOWASM_COMPONENT_TYPE_FUTURE,
    TURBOWASM_COMPONENT_TYPE_STREAM
} turbowasm_component_type_kind;

typedef enum turbowasm_component_type_ref_kind {
    TURBOWASM_COMPONENT_TYPE_REF_INDEXED = 0,
    TURBOWASM_COMPONENT_TYPE_REF_INLINE
} turbowasm_component_type_ref_kind;

typedef struct turbowasm_component_type_ref {
    turbowasm_component_type_ref_kind kind;
    union {
        turbowasm_component_type_id indexed;
        turbowasm_component_type_kind inline_type;
    } as;
} turbowasm_component_type_ref;

typedef struct turbowasm_component_name {
    const uint8_t *bytes;
    uint32_t size;
} turbowasm_component_name;

typedef struct turbowasm_component_import_signature {
    const turbowasm_component_type_ref *parameters;
    uint32_t parameter_count;
    bool has_result;
    turbowasm_component_type_ref result;
    bool is_async;
} turbowasm_component_import_signature;

typedef struct turbowasm_component_import_type_info {
    turbowasm_component_type_kind kind;
    uint32_t child_count;
} turbowasm_component_import_type_info;

typedef struct turbowasm_component_import_type_child {
    turbowasm_component_name name;
    bool has_type;
    turbowasm_component_type_ref type;
} turbowasm_component_import_type_child;

/* Reflected names and refs borrow the callback's graph. A ref belongs to that
 * graph only. All outputs remain unchanged on failure. Children follow WIT
 * declaration order: list/option/own/borrow have one type child; result has
 * two (ok/error, possibly payload-less); record/tuple/variant and enum/flags
 * expose their fields/cases/labels. Names are counted UTF-8, not C strings. */
bool turbowasm_component_import_signature_get(const turbowasm_component_type_graph *graph,
    turbowasm_component_type_id function_type,turbowasm_component_import_signature *out);
bool turbowasm_component_import_type_get(const turbowasm_component_type_graph *graph,
    turbowasm_component_type_ref ref,turbowasm_component_import_type_info *out);
bool turbowasm_component_import_type_child_get(const turbowasm_component_type_graph *graph,
    turbowasm_component_type_ref ref,uint32_t index,turbowasm_component_import_type_child *out);

/* can_bind must match the full interface/function and typed signature, be
 * stable and side-effect-free, and may be called again during invocation.
 * invoke receives canonical checked values; use the accessors below. No result
 * is represented by NULL. Synchronous value signatures and the resource
 * subset below are supported. A callback may use the existing host_call wait
 * contract on a resumable invocation; a naked YIELDED return is not a wait. */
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

/* Return a nonzero provider-local kind for the exact imported interface and
 * resource name, zero for unclaimed. Called during linking, without allocating
 * a provider resource. One declaration and one owner/kind per execution.
 * check verifies a live generation and kind without transferring ownership.
 * drop consumes the handle even when it reports a destructor error. */
typedef uint32_t (*turbowasm_component_import_resource_kind_fn)(void *context,
    turbowasm_component_name interface_name,turbowasm_component_name resource_name);
typedef turbowasm_status (*turbowasm_component_import_resource_check_fn)(void *context,
    uint32_t kind,uint32_t handle);
typedef turbowasm_status (*turbowasm_component_import_resource_destroy_fn)(void *context,
    uint32_t kind,uint32_t handle);

typedef struct turbowasm_component_host_imports {
    void *context;
    turbowasm_component_import_can_bind_fn can_bind;
    turbowasm_component_import_invoke_fn invoke;
    /* All three resource callbacks or none. Provider handles are opaque i32
     * tokens with generation checking; never raw native pointers.
     * First resource slice: top-level borrow parameters; direct own or
     * result<own, resource-free-error> results. Other values remain typed.
     * Own parameters, nested borrow/own aggregates and endpoints are not
     * admitted here. Each resource leaf must belong to this provider. */
    turbowasm_component_import_resource_kind_fn resource_kind;
    turbowasm_component_import_resource_check_fn resource_check;
    turbowasm_component_import_resource_destroy_fn resource_drop;
} turbowasm_component_host_imports;

/* Descriptors are copied; callback contexts and borrowed Component bytes must
 * outlive the instance, retained calls and values. Exactly one matching
 * provider is required for every lowered import; no registration-order
 * precedence. Failure leaves the output empty. Use the same owner thread. */
turbowasm_status turbowasm_component_instance_create_with_host_imports(
    turbowasm_component_instance *instance,const turbowasm_component *component,
    const turbowasm_component_host_imports *imports,size_t import_count);

/* Canonical input views are valid only until the callback returns. No caller
 * pointer may be retained by a result. Scalar read supports bool..char and
 * enum; flags and strings have separate allocation-free accessors. Sequence
 * size/at are list/record/tuple only; variant access also covers option/result. */
const turbowasm_component_value *turbowasm_component_import_argument_at(
    const turbowasm_component_value *arguments,size_t count,size_t index);
turbowasm_component_type_kind turbowasm_component_import_value_kind(
    const turbowasm_component_value *value);
turbowasm_status turbowasm_component_import_scalar_get(const turbowasm_component_value *value,
    turbowasm_component_host_value *out);
bool turbowasm_component_import_string_get(const turbowasm_component_value *value,
    const uint8_t **bytes,size_t *size);
bool turbowasm_component_import_flags_get(const turbowasm_component_value *value,uint32_t *out);
bool turbowasm_component_import_sequence_size(const turbowasm_component_value *value,uint64_t *out);
const turbowasm_component_value *turbowasm_component_import_sequence_at(
    const turbowasm_component_value *value,uint64_t index);
bool turbowasm_component_import_variant_get(const turbowasm_component_value *value,
    uint32_t *case_index,const turbowasm_component_value **payload);

/* Copy one resource-free public value tree into the empty canonical result
 * using the active Runtime allocator and validate against the actual function
 * result type (including a resource-free error arm of result<own,E>).
 * Input storage can be stack-local and is not consumed. Failure leaves the
 * canonical result empty. Return the status directly from invoke. */
turbowasm_status turbowasm_component_import_result_set(const turbowasm_component_type_graph *graph,
    turbowasm_component_type_id function_type,turbowasm_component_value *out,
    const turbowasm_component_host_value *value);

/* Query the bound provider-local kind of an own/borrow type (zero if not
 * owned by provider_context). Valid only in the current callback graph. */
uint32_t turbowasm_component_import_resource_type_kind(
    const turbowasm_component_type_graph *graph,turbowasm_component_type_ref ref,
    const void *provider_context);

/* Read a checked borrow without transferring its owner. The token is valid
 * only for the admitted call; never retain it beyond that borrow. */
turbowasm_status turbowasm_component_import_borrow_get(
    const turbowasm_component_type_graph *graph,const turbowasm_component_value *value,
    const void *provider_context,uint32_t kind,uint32_t *out_handle);

/* Publish a fresh unique provider-owned handle as own<T> or the ok arm of
 * result<own<T>,E>. Success transfers the destructor obligation to Runtime;
 * failure leaves it with the provider. Canonical publication failure rolls
 * back and drops once. A successful setter forbids further access by the
 * provider. The host must not return an already transferred token. */
turbowasm_status turbowasm_component_import_result_own(
    const turbowasm_component_type_graph *graph,turbowasm_component_type_id function_type,
    turbowasm_component_value *out,const void *provider_context,uint32_t kind,uint32_t handle);

#ifdef __cplusplus
}
#endif
#endif
