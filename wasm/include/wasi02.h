#ifndef TURBOWASM_WASI02_H
#define TURBOWASM_WASI02_H

#include <component.h>
#include <component_import.h>
#include <link.h>
#include <runtime.h>
#include <status.h>
#include <value.h>
#include <wasi_fs.h>
#include <wasi02_sockets.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Installed WASI 0.2 Component capability façade.
 *
 * Zero-initialize the unique handle before init. The adapter copies the
 * configuration and borrows its callback contexts and filesystem until
 * destroy succeeds. Resource ownership follows the producing callback's
 * contract. Provider identities are opaque to the adapter.
 *
 * Use the facade and all its Component instances on one serialized host owner
 * thread, including creation, execution, resumption and destruction. Callbacks
 * and allocators must not reenter operations on the same facade or instance.
 */
typedef struct turbowasm_wasi02 {
    void *impl;
} turbowasm_wasi02;

typedef struct turbowasm_wasi02_string_view {
    const uint8_t *data;
    size_t size;
} turbowasm_wasi02_string_view;

typedef struct turbowasm_wasi02_environment_entry_view {
    turbowasm_wasi02_string_view name;
    turbowasm_wasi02_string_view value;
} turbowasm_wasi02_environment_entry_view;

/* now returns seconds since the Unix epoch plus a nanosecond fraction.
 * resolution returns the clock tick length as seconds plus a nanosecond
 * fraction. Both fractions must be less than 1,000,000,000. */
typedef turbowasm_status (*turbowasm_wasi02_wall_clock_fn)(
    void *context,
    uint64_t *out_seconds,
    uint32_t *out_nanoseconds);

/* now returns a non-decreasing nanosecond count from a clock-defined origin.
 * resolution returns the clock tick length in nanoseconds. */
typedef turbowasm_status (*turbowasm_wasi02_monotonic_clock_fn)(
    void *context,
    uint64_t *out_value);

typedef turbowasm_status (*turbowasm_wasi02_random_bytes_fn)(
    void *context,
    uint8_t *bytes,
    size_t size);

typedef turbowasm_status (*turbowasm_wasi02_random_u64_fn)(
    void *context,
    uint64_t *out_value);

typedef turbowasm_status (*turbowasm_wasi02_insecure_seed_fn)(
    void *context,
    uint64_t *out_first,
    uint64_t *out_second);

/* The environment and argument callbacks return borrowed arrays and string
 * bytes. Initial cwd returns borrowed string bytes when present. Keep the
 * storage valid and unmodified until the adapter copies it after callback
 * return. Use provider-owned storage or storage with a longer lifetime. */
typedef turbowasm_status (*turbowasm_wasi02_environment_fn)(
    void *context,
    const turbowasm_wasi02_environment_entry_view **out_entries,
    size_t *out_count);

typedef turbowasm_status (*turbowasm_wasi02_arguments_fn)(
    void *context,
    const turbowasm_wasi02_string_view **out_arguments,
    size_t *out_count);

typedef turbowasm_status (*turbowasm_wasi02_initial_cwd_fn)(
    void *context,
    bool *out_has_value,
    turbowasm_wasi02_string_view *out_value);

typedef turbowasm_status (*turbowasm_wasi02_exit_fn)(
    void *context,
    bool success);

typedef struct turbowasm_wasi02_provider_config {
    void *context;

    turbowasm_wasi02_wall_clock_fn wall_clock_now;
    turbowasm_wasi02_wall_clock_fn wall_clock_resolution;
    turbowasm_wasi02_monotonic_clock_fn monotonic_clock_now;
    turbowasm_wasi02_monotonic_clock_fn monotonic_clock_resolution;

    turbowasm_wasi02_random_bytes_fn random_bytes;
    turbowasm_wasi02_random_u64_fn random_u64;
    turbowasm_wasi02_random_bytes_fn insecure_random_bytes;
    turbowasm_wasi02_random_u64_fn insecure_random_u64;
    turbowasm_wasi02_insecure_seed_fn insecure_seed;

    turbowasm_wasi02_environment_fn environment;
    turbowasm_wasi02_arguments_fn arguments;
    turbowasm_wasi02_initial_cwd_fn initial_cwd;
    turbowasm_wasi02_exit_fn exit;
} turbowasm_wasi02_provider_config;

typedef turbowasm_status (*turbowasm_wasi02_poll_ready_fn)(
    void *context,
    turbowasm_value rep,
    bool *out_ready);

typedef turbowasm_status (*turbowasm_wasi02_poll_arm_fn)(
    void *context,
    turbowasm_value rep,
    uintptr_t *out_operation_token);

typedef turbowasm_status (*turbowasm_wasi02_poll_arm_routed_fn)(
    void *context,
    turbowasm_value rep,
    turbowasm_host_call *call,
    uintptr_t *out_operation_token,
    turbowasm_host_wait **out_wait_storage);

typedef turbowasm_status (*turbowasm_wasi02_poll_arm_many_fn)(
    void *context,
    const turbowasm_value *reps,
    size_t rep_count,
    uintptr_t *out_operation_token);

typedef turbowasm_status (*turbowasm_wasi02_poll_arm_many_routed_fn)(
    void *context,
    const turbowasm_value *reps,
    size_t rep_count,
    turbowasm_host_call *call,
    uintptr_t *out_operation_token,
    turbowasm_host_wait **out_wait_storage);

typedef turbowasm_status (*turbowasm_wasi02_poll_drop_fn)(
    void *context,
    turbowasm_value rep);

typedef struct turbowasm_wasi02_poll_provider {
    void *context;
    turbowasm_wasi02_poll_ready_fn ready;
    turbowasm_wasi02_poll_arm_fn arm;
    turbowasm_wasi02_poll_arm_routed_fn arm_routed;
    turbowasm_wasi02_poll_arm_many_fn arm_many;
    turbowasm_wasi02_poll_arm_many_routed_fn arm_many_routed;
    turbowasm_wasi02_poll_drop_fn drop;
} turbowasm_wasi02_poll_provider;

typedef enum turbowasm_wasi02_stream_error_kind {
    TURBOWASM_WASI02_STREAM_ERROR_NONE = 0,
    TURBOWASM_WASI02_STREAM_ERROR_LAST_OPERATION_FAILED,
    TURBOWASM_WASI02_STREAM_ERROR_CLOSED
} turbowasm_wasi02_stream_error_kind;

typedef struct turbowasm_wasi02_stream_error {
    turbowasm_wasi02_stream_error_kind kind;
    turbowasm_value error_rep;
} turbowasm_wasi02_stream_error;

/* On OK with error NONE, return at most max_bytes. A nonempty result must
 * point to borrowed storage that stays valid and unmodified until the
 * adapter copies the bytes after callback return. */
typedef turbowasm_status (*turbowasm_wasi02_input_read_fn)(
    void *context,
    turbowasm_value stream_rep,
    uint64_t max_bytes,
    const uint8_t **out_data,
    size_t *out_size,
    turbowasm_wasi02_stream_error *out_error);

typedef turbowasm_status (*turbowasm_wasi02_input_skip_fn)(
    void *context,
    turbowasm_value stream_rep,
    uint64_t max_bytes,
    uint64_t *out_skipped,
    turbowasm_wasi02_stream_error *out_error);

typedef turbowasm_status (*turbowasm_wasi02_output_check_write_fn)(
    void *context,
    turbowasm_value stream_rep,
    uint64_t *out_permit,
    turbowasm_wasi02_stream_error *out_error);

typedef turbowasm_status (*turbowasm_wasi02_output_write_fn)(
    void *context,
    turbowasm_value stream_rep,
    const uint8_t *data,
    size_t size,
    turbowasm_wasi02_stream_error *out_error);

typedef turbowasm_status (*turbowasm_wasi02_output_flush_fn)(
    void *context,
    turbowasm_value stream_rep,
    turbowasm_wasi02_stream_error *out_error);

typedef turbowasm_status (*turbowasm_wasi02_output_write_zeroes_fn)(
    void *context,
    turbowasm_value stream_rep,
    uint64_t size,
    turbowasm_wasi02_stream_error *out_error);

typedef turbowasm_status (*turbowasm_wasi02_stream_subscribe_fn)(
    void *context,
    turbowasm_value stream_rep,
    turbowasm_value *out_pollable_rep);

/*
 * Produce one caller-owned opaque stream representation. On success ownership
 * transfers to TurboWasm's generation-safe stream resource table and is later
 * released through input_drop/output_drop.
 */
typedef turbowasm_status (*turbowasm_wasi02_stream_factory_fn)(
    void *context,
    turbowasm_value *out_stream_rep);

typedef turbowasm_status (*turbowasm_wasi02_error_debug_fn)(
    void *context,
    turbowasm_value error_rep,
    turbowasm_wasi02_string_view *out_debug);

typedef void (*turbowasm_wasi02_stream_drop_fn)(
    void *context,
    turbowasm_value rep);

/*
 * Filesystem stream factories receive only the provider-owned file capability
 * already retained by turbowasm_wasi_fs. They return an opaque stream rep that
 * is immediately transferred into the existing WASI 0.2 Streams table.
 *
 * Return a Preview1 errno so the bridge can project the exact 0.2 error-code.
 */
typedef uint32_t (*turbowasm_wasi02_filesystem_stream_at_fn)(
    void *context,
    turbowasm_wasi_fs_file file,
    uint64_t offset,
    turbowasm_value *out_stream_rep);

typedef uint32_t (*turbowasm_wasi02_filesystem_append_stream_fn)(
    void *context,
    turbowasm_wasi_fs_file file,
    turbowasm_value *out_stream_rep);

typedef struct turbowasm_wasi02_filesystem_stream_provider {
    void *context;
    turbowasm_wasi02_filesystem_stream_at_fn read_via_stream;
    turbowasm_wasi02_filesystem_stream_at_fn write_via_stream;
    turbowasm_wasi02_filesystem_append_stream_fn append_via_stream;
} turbowasm_wasi02_filesystem_stream_provider;

typedef struct turbowasm_wasi02_stream_provider {
    void *context;

    /* wasi:cli/stdin, stdout and stderr stream producers. */
    turbowasm_wasi02_stream_factory_fn get_stdin;
    turbowasm_wasi02_stream_factory_fn get_stdout;
    turbowasm_wasi02_stream_factory_fn get_stderr;

    turbowasm_wasi02_input_read_fn input_read;
    turbowasm_wasi02_input_skip_fn input_skip;
    turbowasm_wasi02_stream_subscribe_fn input_subscribe;

    turbowasm_wasi02_output_check_write_fn output_check_write;
    turbowasm_wasi02_output_write_fn output_write;
    turbowasm_wasi02_output_flush_fn output_flush;
    turbowasm_wasi02_output_write_zeroes_fn output_write_zeroes;
    turbowasm_wasi02_stream_subscribe_fn output_subscribe;

    turbowasm_wasi02_error_debug_fn error_debug;

    turbowasm_wasi02_stream_drop_fn input_drop;
    turbowasm_wasi02_stream_drop_fn output_drop;
    turbowasm_wasi02_stream_drop_fn error_drop;
} turbowasm_wasi02_stream_provider;

/*
 * Zero capacities disable the optional filesystem/poll/streams slices.
 *
 * filesystem_resource_capacity requires filesystem != NULL.
 * stream_resource_capacity requires pollable_capacity != 0 and one shared poll
 * provider; streams and pollables therefore use one ownership domain.
 */
typedef struct turbowasm_wasi02_config {
    turbowasm_wasi02_provider_config provider;

    turbowasm_wasi_fs *filesystem;
    uint32_t filesystem_resource_capacity;
    turbowasm_wasi02_filesystem_stream_provider filesystem_streams;

    turbowasm_wasi02_poll_provider poll;
    uint32_t pollable_capacity;

    turbowasm_wasi02_stream_provider streams;
    uint32_t stream_resource_capacity;

    /*
     * Optional provider-neutral wasi:sockets TCP capability. Both capacities
     * must be nonzero together. Sockets share the same poll/streams ownership
     * domain above so connect/accept/subscribe never create parallel tables.
     */
    turbowasm_wasi02_socket_provider sockets;
    uint32_t socket_network_resource_capacity;
    uint32_t tcp_socket_resource_capacity;
} turbowasm_wasi02_config;

turbowasm_status turbowasm_wasi02_init(
    turbowasm_wasi02 *wasi02,
    const turbowasm_wasi02_config *config,
    const turbowasm_runtime_config *runtime_config);

/*
 * Ownership-strict destroy. Returns TURBOWASM_INVALID_ARGUMENT while a
 * WASI02-backed Component instance or a provider resource remains live.
 */
turbowasm_status turbowasm_wasi02_destroy(
    turbowasm_wasi02 *wasi02);

/*
 * Instantiate an already-loaded public Component against this WASI 0.2
 * capability context. The resulting instance retains both the Component and
 * WASI02 context; destroy it with turbowasm_component_instance_destroy().
 */
turbowasm_status turbowasm_wasi02_component_instance_create(
    turbowasm_component_instance *instance,
    const turbowasm_component *component,
    turbowasm_wasi02 *wasi02);

/* Compose native WASI02 with application-defined synchronous imports in the
 * same canonical execution. Descriptors are copied; application callback
 * contexts outlive retained calls/values. The wasi: namespace is reserved:
 * public claims of WASI functions/resources are link errors, even when the
 * matching native capability is disabled. No override or fallback.
 * An empty application array is the ordinary WASI02 constructor. */
turbowasm_status turbowasm_wasi02_component_instance_create_with_host_imports(
    turbowasm_component_instance *instance,const turbowasm_component *component,
    turbowasm_wasi02 *wasi02,const turbowasm_component_host_imports *host_imports,size_t host_count);

/* Async instantiation uses the same capability context and retains it until
 * the instance and all suspended calls retire. Options are copied; NULL uses
 * Component defaults. Poll waits require the shared I/O domain constructor
 * (wasi02_io.h), driven by its single host owner. */
turbowasm_status turbowasm_wasi02_component_instance_create_async(
    turbowasm_component_instance *instance,
    const turbowasm_component *component,
    turbowasm_wasi02 *wasi02,
    const turbowasm_component_async_options *options);

#ifdef __cplusplus
}
#endif

#endif /* TURBOWASM_WASI02_H */
