#include <wasi02.h>

#include "wasi02_toolchain_fixtures.h"
#include "../src/component_api_internal.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct fixture_probe {
    uint64_t clock_value;
    uint64_t random_value;

    uint32_t clock_calls;
    uint32_t random_calls;
    uint32_t exit_calls;
    bool exit_success;

    uint32_t stdin_calls;
    uint32_t subscribe_calls;
    uint32_t input_drop_calls;
    uint32_t poll_ready_calls;
    uint32_t poll_arm_calls;
    uint32_t poll_drop_calls;
    bool poll_ready;

    uint32_t fs_close_calls;

    uint32_t socket_network_calls;
    uint32_t socket_network_drop_calls;
    uint32_t socket_tcp_create_calls;
    uint32_t socket_tcp_drop_calls;
} fixture_probe;

static fixture_probe *diagnostic_probe;

static turbowasm_status monotonic_now(
    void *context,
    uint64_t *out_value) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL || out_value == NULL)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->clock_calls;
    *out_value = probe->clock_value;
    return TURBOWASM_OK;
}

static turbowasm_status random_u64(
    void *context,
    uint64_t *out_value) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL || out_value == NULL)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->random_calls;
    *out_value = probe->random_value;
    return TURBOWASM_OK;
}

static turbowasm_status exit_status(
    void *context,
    bool success) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->exit_calls;
    probe->exit_success = success;
    return TURBOWASM_OK;
}

static turbowasm_status get_stdin(
    void *context,
    turbowasm_value *out_stream_rep) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL || out_stream_rep == NULL)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->stdin_calls;
    out_stream_rep->kind = TURBOWASM_VALUE_I64;
    out_stream_rep->as.i64 = 11;
    return TURBOWASM_OK;
}

static turbowasm_status input_subscribe(
    void *context,
    turbowasm_value stream_rep,
    turbowasm_value *out_pollable_rep) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL || out_pollable_rep == NULL ||
        stream_rep.kind != TURBOWASM_VALUE_I64 ||
        stream_rep.as.i64 != 11)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->subscribe_calls;
    out_pollable_rep->kind = TURBOWASM_VALUE_I64;
    out_pollable_rep->as.i64 = 77;
    return TURBOWASM_OK;
}

static void input_drop(
    void *context,
    turbowasm_value rep) {
    fixture_probe *probe = (fixture_probe *)context;
    assert(probe != NULL);
    assert(rep.kind == TURBOWASM_VALUE_I64);
    assert(rep.as.i64 == 11);
    ++probe->input_drop_calls;
}

static turbowasm_status poll_ready(
    void *context,
    turbowasm_value rep,
    bool *out_ready) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL || out_ready == NULL ||
        rep.kind != TURBOWASM_VALUE_I64 ||
        rep.as.i64 != 77)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->poll_ready_calls;
    *out_ready = probe->poll_ready;
    return TURBOWASM_OK;
}

static turbowasm_status poll_arm(void *context,turbowasm_value rep,uintptr_t *out_token) {
    fixture_probe *probe = context;
    assert(rep.kind == TURBOWASM_VALUE_I64 && rep.as.i64 == 77);
    assert(out_token != NULL);
    ++probe->poll_arm_calls;
    *out_token = (uintptr_t)0x404u;
    return TURBOWASM_OK;
}

static turbowasm_status poll_drop(
    void *context,
    turbowasm_value rep) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL ||
        rep.kind != TURBOWASM_VALUE_I64 ||
        rep.as.i64 != 77)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->poll_drop_calls;
    return TURBOWASM_OK;
}

static turbowasm_status socket_instance_network(
    void *context,
    turbowasm_value *out_rep) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL || out_rep == NULL)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->socket_network_calls;
    out_rep->kind = TURBOWASM_VALUE_I32;
    out_rep->as.i32 = 99;
    return TURBOWASM_OK;
}

static turbowasm_status socket_network_drop(
    void *context,
    turbowasm_value rep) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL ||
        rep.kind != TURBOWASM_VALUE_I32 ||
        rep.as.i32 != 99)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->socket_network_drop_calls;
    return TURBOWASM_OK;
}

static turbowasm_status socket_tcp_create(
    void *context,
    turbowasm_wasi02_ip_address_family family,
    turbowasm_value *out_rep,
    turbowasm_wasi02_socket_error *out_error) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL || out_rep == NULL || out_error == NULL ||
        (family != TURBOWASM_WASI02_IP_ADDRESS_IPV4 &&
         family != TURBOWASM_WASI02_IP_ADDRESS_IPV6))
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->socket_tcp_create_calls;
    out_rep->kind = TURBOWASM_VALUE_I32;
    out_rep->as.i32 = 100;
    *out_error = TURBOWASM_WASI02_SOCKET_ERROR_NONE;
    return TURBOWASM_OK;
}

static turbowasm_status socket_tcp_drop(
    void *context,
    turbowasm_value rep) {
    fixture_probe *probe = (fixture_probe *)context;
    if (probe == NULL ||
        rep.kind != TURBOWASM_VALUE_I32 ||
        rep.as.i32 != 100)
        return TURBOWASM_INVALID_ARGUMENT;
    ++probe->socket_tcp_drop_calls;
    return TURBOWASM_OK;
}

static void output_drop(
    void *context,
    turbowasm_value rep) {
    (void)context;
    (void)rep;
}

static uint32_t fs_close(
    void *context,
    turbowasm_wasi_fs_file file) {
    fixture_probe *probe = (fixture_probe *)context;
    (void)file;
    assert(probe != NULL);
    ++probe->fs_close_calls;
    return TURBOWASM_WASI_ERRNO_SUCCESS;
}

static uint32_t fs_read(
    void *context,
    turbowasm_wasi_fs_file file,
    const turbowasm_wasi_buffer *buffers,
    size_t buffer_count,
    uint32_t *out_read) {
    (void)context;
    (void)file;
    (void)buffers;
    (void)buffer_count;
    if (out_read != NULL)
        *out_read = 0u;
    return TURBOWASM_WASI_ERRNO_SUCCESS;
}

static uint32_t fs_write(
    void *context,
    turbowasm_wasi_fs_file file,
    const turbowasm_wasi_const_buffer *buffers,
    size_t buffer_count,
    uint32_t *out_written) {
    (void)context;
    (void)file;
    (void)buffers;
    (void)buffer_count;
    if (out_written != NULL)
        *out_written = 0u;
    return TURBOWASM_WASI_ERRNO_SUCCESS;
}

static turbowasm_name run_name(void) {
    turbowasm_name name;
    name.bytes = (const uint8_t *)"run";
    name.size = 3u;
    return name;
}

static uint64_t run_integer_fixture(
    turbowasm_wasi02 *wasi02,
    const char *label,
    const uint8_t *bytes,
    size_t size,
    turbowasm_component_host_value_kind expected_kind) {
    turbowasm_component component = {0};
    turbowasm_component_instance instance = {0};
    turbowasm_component_host_value result = {0};
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    size_t result_count = 0u;
    uint64_t value;
    turbowasm_status status;

    assert(label != NULL);
    assert(bytes != NULL && size > 8u);
    status = turbowasm_component_load_borrowed(
        &component, bytes, size);
    if (status != TURBOWASM_OK) {
        fprintf(
            stderr,
            "WASI02 toolchain fixture %s load failed: %d (%s), size=%zu\n",
            label,
            (int)status,
            turbowasm_status_string(status),
            size);
    }
    assert(status == TURBOWASM_OK);
    assert(turbowasm_wasi02_component_instance_create(
               &instance, &component, wasi02) == TURBOWASM_OK);
    status = turbowasm_component_instance_invoke(
        &instance,
        run_name(),
        NULL, 0u,
        &result, 1u,
        &result_count,
        &trap);
    if (status != TURBOWASM_OK) {
        fprintf(
            stderr,
            "WASI02 toolchain fixture %s invoke failed: %d (%s), "
            "trap=%d, results=%zu\n",
            label,
            (int)status,
            turbowasm_status_string(status),
            (int)trap,
            result_count);
        if (diagnostic_probe != NULL) {
            fprintf(
                stderr,
                "socket counters: create=%u drop=%u network=%u/%u\n",
                diagnostic_probe->socket_tcp_create_calls,
                diagnostic_probe->socket_tcp_drop_calls,
                diagnostic_probe->socket_network_calls,
                diagnostic_probe->socket_network_drop_calls);
        }

    }
    assert(status == TURBOWASM_OK);
    assert(trap == TURBOWASM_TRAP_NONE);
    assert(result_count == 1u);
    assert(result.kind == expected_kind);

    if (expected_kind == TURBOWASM_COMPONENT_HOST_U64)
        value = result.as.u64;
    else {
        assert(expected_kind == TURBOWASM_COMPONENT_HOST_U32);
        value = result.as.u32;
    }

    turbowasm_component_host_value_destroy(&result);
    turbowasm_component_instance_destroy(&instance);
    turbowasm_component_destroy(&component);
    return value;
}

/* The pinned wasm-tools corpus has overlapping nominal declarations:
 * pollable in stream-poll-block and tcp-socket in socket-create-tcp.
 * Keep the first execution's stream and pollable live across the second
 * Component's entire creation, call and destruction. No fabricated type IDs. */
static void run_shared_resource_fixtures(turbowasm_wasi02 *wasi02,fixture_probe *probe) {
    turbowasm_component stream_component = {0},tcp_component = {0};
    turbowasm_component_instance stream_instance = {0},tcp_instance = {0};
    turbowasm_component_call stream_call = {0};
    turbowasm_component_host_value result = {0};
    turbowasm_host_wait wait = {0},unchanged = {0};
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    size_t result_count = 0u;
    assert(turbowasm_component_load_borrowed(&stream_component,
        turbowasm_wasi02_fixture_stream_poll_block,
        turbowasm_wasi02_fixture_stream_poll_block_size) == TURBOWASM_OK);
    assert(turbowasm_component_load_borrowed(&tcp_component,
        turbowasm_wasi02_fixture_socket_create_tcp,
        turbowasm_wasi02_fixture_socket_create_tcp_size) == TURBOWASM_OK);
    assert(turbowasm_wasi02_component_instance_create(&stream_instance,&stream_component,wasi02) == TURBOWASM_OK);
    assert(turbowasm_component_call_create(&stream_call,&stream_instance,run_name(),NULL,0u) == TURBOWASM_OK);
    assert(turbowasm_component_call_resume(&stream_call,NULL) == TURBOWASM_YIELDED);
    assert(turbowasm_component_call_yield_reason_get(&stream_call) == TURBOWASM_YIELD_HOST_WAIT);
    assert(turbowasm_component_call_pending_host_wait(&stream_call,&wait));
    assert(wait.operation_token == (uintptr_t)0x404u && wait.generation != 0u);
    assert(probe->stdin_calls == 1u && probe->subscribe_calls == 1u);
    assert(probe->poll_ready_calls == 1u && probe->poll_arm_calls == 1u);
    assert(probe->poll_drop_calls == 0u && probe->input_drop_calls == 0u);
    const turbowasm_component_instance_public_impl *stream = stream_instance.impl;
    const uint32_t live = stream->exec.resource_table.live_count;
    assert(live >= 2u);

    assert(turbowasm_wasi02_component_instance_create(&tcp_instance,&tcp_component,wasi02) == TURBOWASM_OK);
    const turbowasm_component_instance_public_impl *tcp = tcp_instance.impl;
    const turbowasm_component_type_view *a = stream->exec.type_view,*b = tcp->exec.type_view;
    assert(a != NULL && b != NULL && a != b);
    assert(a->host_bindings_sealed && b->host_bindings_sealed);
    assert(a->binary.type_graph.view == a && b->binary.type_graph.view == b);
    unsigned overlaps = 0u;
    for(uint32_t i = 0u;i < a->identity_count;++i) {
        const turbowasm_component_resource_identity *left = &a->identities[i];
        for(uint32_t j = 0u;j < b->identity_count;++j) {
            const turbowasm_component_resource_identity *right = &b->identities[j];
            if(left->declaration == right->declaration && left->host_owner != NULL && right->host_owner != NULL) {
                assert(left->host_owner != right->host_owner);
                assert(left->host_kind != 0u && right->host_kind != 0u);
                ++overlaps;
            }
        }
    }
    /* Assert the actual decoded collision rather than hard-code a numbering
       convention. These two independent resource families overlap once. */
    assert(overlaps == 1u);
    assert(turbowasm_component_instance_invoke(&tcp_instance,run_name(),NULL,0u,
        &result,1u,&result_count,&trap) == TURBOWASM_OK);
    assert(trap == TURBOWASM_TRAP_NONE && result_count == 1u);
    assert(result.kind == TURBOWASM_COMPONENT_HOST_U32 && result.as.u32 == 1u);
    assert(tcp->exec.resource_table.live_count == 0u);
    assert(probe->socket_tcp_create_calls == 1u && probe->socket_tcp_drop_calls == 1u);
    assert(turbowasm_component_host_value_destroy(&result) == TURBOWASM_OK);
    turbowasm_component_instance_destroy(&tcp_instance);
    turbowasm_component_destroy(&tcp_component);
    assert(turbowasm_wasi02_destroy(wasi02) == TURBOWASM_INVALID_ARGUMENT);

    assert(stream->exec.resource_table.live_count == live);
    assert(turbowasm_component_call_pending_host_wait(&stream_call,&unchanged));
    assert(unchanged.operation_token == wait.operation_token && unchanged.generation == wait.generation);
    assert(probe->poll_drop_calls == 0u && probe->input_drop_calls == 0u);
    probe->poll_ready = true;
    assert(turbowasm_component_call_complete_host_wait(&stream_call,wait,0) == TURBOWASM_OK);
    assert(turbowasm_component_call_resume(&stream_call,NULL) == TURBOWASM_OK);
    assert(turbowasm_component_call_result_count(&stream_call) == 1u);
    assert(turbowasm_component_call_take_result(&stream_call,&result) == TURBOWASM_OK);
    assert(result.kind == TURBOWASM_COMPONENT_HOST_U32 && result.as.u32 == 1u);
    assert(stream->exec.resource_table.live_count == 0u);
    assert(probe->stdin_calls == 1u && probe->subscribe_calls == 1u);
    assert(probe->poll_ready_calls == 1u && probe->poll_arm_calls == 1u);
    assert(probe->poll_drop_calls == 1u && probe->input_drop_calls == 1u);
    assert(probe->socket_tcp_create_calls == 1u && probe->socket_tcp_drop_calls == 1u);
    assert(turbowasm_component_host_value_destroy(&result) == TURBOWASM_OK);
    turbowasm_component_call_destroy(&stream_call);
    turbowasm_component_instance_destroy(&stream_instance);
    turbowasm_component_destroy(&stream_component);
    fprintf(stderr,"WASI02 shared context: %u overlapping nominal declaration; parked stream survived TCP create/drop and peer destruction\n",overlaps);
}

/* Explicit binary regression (not a generated toolchain corpus artifact):
 * import wasi:clocks/monotonic-clock@0.2.8.now -> u64;
 * import example:counter/store@0.1.0: resource counter, open()->own<counter>,
 * [method]counter.read(borrow<counter>)->u64. Canon lower all three and drop.
 * Core run = now()+read(open()); drop; return sum. Core trap = open;
 * discard the integer handle and trap, leaving the owned resource in guest
 * storage. Both exports canon lift as ()->u64.
 */
static const uint8_t mixed_component[] = {
    0x00,0x61,0x73,0x6d,0x0d,0x00,0x01,0x00,0x07,0x10,0x01,0x42,
    0x02,0x01,0x40,0x00,0x00,0x77,0x04,0x00,0x03,0x6e,0x6f,0x77,
    0x01,0x00,0x0a,0x26,0x01,0x00,0x21,0x77,0x61,0x73,0x69,0x3a,
    0x63,0x6c,0x6f,0x63,0x6b,0x73,0x2f,0x6d,0x6f,0x6e,0x6f,0x74,
    0x6f,0x6e,0x69,0x63,0x2d,0x63,0x6c,0x6f,0x63,0x6b,0x40,0x30,
    0x2e,0x32,0x2e,0x38,0x05,0x00,0x07,0x47,0x01,0x42,0x07,0x04,
    0x00,0x07,0x63,0x6f,0x75,0x6e,0x74,0x65,0x72,0x03,0x01,0x01,
    0x69,0x00,0x01,0x68,0x00,0x01,0x40,0x00,0x00,0x01,0x01,0x40,
    0x01,0x04,0x73,0x65,0x6c,0x66,0x02,0x00,0x77,0x04,0x00,0x04,
    0x6f,0x70,0x65,0x6e,0x01,0x03,0x04,0x00,0x14,0x5b,0x6d,0x65,
    0x74,0x68,0x6f,0x64,0x5d,0x63,0x6f,0x75,0x6e,0x74,0x65,0x72,
    0x2e,0x72,0x65,0x61,0x64,0x01,0x04,0x0a,0x20,0x01,0x00,0x1b,
    0x65,0x78,0x61,0x6d,0x70,0x6c,0x65,0x3a,0x63,0x6f,0x75,0x6e,
    0x74,0x65,0x72,0x2f,0x73,0x74,0x6f,0x72,0x65,0x40,0x30,0x2e,
    0x31,0x2e,0x30,0x05,0x01,0x06,0x33,0x04,0x03,0x00,0x01,0x07,
    0x63,0x6f,0x75,0x6e,0x74,0x65,0x72,0x01,0x00,0x00,0x03,0x6e,
    0x6f,0x77,0x01,0x00,0x01,0x04,0x6f,0x70,0x65,0x6e,0x01,0x00,
    0x01,0x14,0x5b,0x6d,0x65,0x74,0x68,0x6f,0x64,0x5d,0x63,0x6f,
    0x75,0x6e,0x74,0x65,0x72,0x2e,0x72,0x65,0x61,0x64,0x08,0x0f,
    0x04,0x01,0x00,0x00,0x00,0x01,0x00,0x01,0x00,0x01,0x00,0x02,
    0x00,0x03,0x02,0x01,0x75,0x00,0x61,0x73,0x6d,0x01,0x00,0x00,
    0x00,0x01,0x12,0x04,0x60,0x00,0x01,0x7e,0x60,0x00,0x01,0x7f,
    0x60,0x01,0x7f,0x01,0x7e,0x60,0x01,0x7f,0x00,0x02,0x24,0x04,
    0x01,0x70,0x03,0x6e,0x6f,0x77,0x00,0x00,0x01,0x70,0x04,0x6f,
    0x70,0x65,0x6e,0x00,0x01,0x01,0x70,0x04,0x72,0x65,0x61,0x64,
    0x00,0x02,0x01,0x70,0x04,0x64,0x72,0x6f,0x70,0x00,0x03,0x03,
    0x03,0x02,0x00,0x00,0x07,0x0e,0x02,0x03,0x72,0x75,0x6e,0x00,
    0x04,0x04,0x74,0x72,0x61,0x70,0x00,0x05,0x0a,0x1c,0x02,0x13,
    0x01,0x01,0x7f,0x10,0x01,0x21,0x00,0x10,0x00,0x20,0x00,0x10,
    0x02,0x7c,0x20,0x00,0x10,0x03,0x0b,0x06,0x00,0x10,0x01,0x1a,
    0x00,0x0b,0x02,0x25,0x02,0x01,0x04,0x03,0x6e,0x6f,0x77,0x00,
    0x00,0x04,0x6f,0x70,0x65,0x6e,0x00,0x01,0x04,0x72,0x65,0x61,
    0x64,0x00,0x02,0x04,0x64,0x72,0x6f,0x70,0x00,0x03,0x00,0x00,
    0x01,0x01,0x70,0x12,0x00,0x06,0x12,0x02,0x00,0x00,0x01,0x01,
    0x03,0x72,0x75,0x6e,0x00,0x00,0x01,0x01,0x04,0x74,0x72,0x61,
    0x70,0x07,0x05,0x01,0x40,0x00,0x00,0x77,0x08,0x0b,0x02,0x00,
    0x00,0x04,0x00,0x03,0x00,0x00,0x05,0x00,0x03,0x0b,0x12,0x02,
    0x00,0x03,0x72,0x75,0x6e,0x01,0x03,0x00,0x00,0x04,0x74,0x72,
    0x61,0x70,0x01,0x04,0x00,
};

typedef struct app_probe {
    uint32_t next,live,opens,reads,drops;
    bool claim_wasi_function,claim_wasi_resource;
} app_probe;
enum { APP_COUNTER=1 };

static bool app_name_is(turbowasm_component_name n,const char *s) {
    return n.size==strlen(s)&&memcmp(n.bytes,s,n.size)==0;
}

static uint32_t app_kind(void *context,turbowasm_component_name iface,turbowasm_component_name name) {
    app_probe *p=context;
    if(app_name_is(iface,"example:counter/store@0.1.0")&&app_name_is(name,"counter"))return APP_COUNTER;
    if(p->claim_wasi_resource&&app_name_is(iface,"wasi:sockets/tcp@0.2.8")&&app_name_is(name,"tcp-socket"))
        return APP_COUNTER;
    return 0u;
}

static turbowasm_status app_check(void *context,uint32_t kind,uint32_t handle) {
    app_probe *p=context;
    return kind==APP_COUNTER&&handle!=0u&&p->live==handle?TURBOWASM_OK:TURBOWASM_TRAPPED;
}

static turbowasm_status app_drop(void *context,uint32_t kind,uint32_t handle) {
    app_probe *p=context;
    turbowasm_status status=app_check(context,kind,handle);
    if(status!=TURBOWASM_OK)return status;
    p->live=0u;++p->drops;return TURBOWASM_OK;
}

static bool app_type(const turbowasm_component_type_graph *graph,turbowasm_component_type_ref ref,
    turbowasm_component_type_kind kind) {
    turbowasm_component_import_type_info info;
    return turbowasm_component_import_type_get(graph,ref,&info)&&info.kind==kind;
}

static bool app_can_bind(void *context,turbowasm_component_name iface,turbowasm_component_name function,
    const turbowasm_component_type_graph *graph,turbowasm_component_type_id type) {
    app_probe *p=context;
    turbowasm_component_import_signature sig;
    if(!turbowasm_component_import_signature_get(graph,type,&sig)||sig.is_async||!sig.has_result)return false;
    if(p->claim_wasi_function&&app_name_is(iface,"wasi:clocks/monotonic-clock@0.2.8")&&app_name_is(function,"now"))
        return sig.parameter_count==0u&&app_type(graph,sig.result,TURBOWASM_COMPONENT_TYPE_U64);
    if(!app_name_is(iface,"example:counter/store@0.1.0"))return false;
    if(app_name_is(function,"open"))
        return sig.parameter_count==0u&&app_type(graph,sig.result,TURBOWASM_COMPONENT_TYPE_OWN)&&
            turbowasm_component_import_resource_type_kind(graph,sig.result,p)==APP_COUNTER;
    return app_name_is(function,"[method]counter.read")&&sig.parameter_count==1u&&
        app_type(graph,sig.parameters[0],TURBOWASM_COMPONENT_TYPE_BORROW)&&
        turbowasm_component_import_resource_type_kind(graph,sig.parameters[0],p)==APP_COUNTER&&
        app_type(graph,sig.result,TURBOWASM_COMPONENT_TYPE_U64);
}

static turbowasm_status app_invoke(void *context,turbowasm_host_call *call,
    turbowasm_component_name iface,turbowasm_component_name function,
    const turbowasm_component_type_graph *graph,turbowasm_component_type_id type,
    const turbowasm_component_value *args,size_t count,turbowasm_component_value *out,turbowasm_trap *trap) {
    app_probe *p=context;
    (void)call;(void)iface;
    *trap=TURBOWASM_TRAP_NONE;
    if(app_name_is(function,"open")) {
        assert(count==0u&&p->live==0u);
        uint32_t handle=++p->next;p->live=handle;++p->opens;
        turbowasm_status status=turbowasm_component_import_result_own(graph,type,out,p,APP_COUNTER,handle);
        if(status!=TURBOWASM_OK)assert(app_drop(p,APP_COUNTER,handle)==TURBOWASM_OK);
        return status;
    }
    assert(app_name_is(function,"[method]counter.read")&&count==1u);
    uint32_t handle=0u;
    assert(turbowasm_component_import_borrow_get(graph,turbowasm_component_import_argument_at(args,count,0u),
        p,APP_COUNTER,&handle)==TURBOWASM_OK);
    assert(handle==p->live);++p->reads;
    turbowasm_component_host_value value={.kind=TURBOWASM_COMPONENT_HOST_U64,.as.u64=23u};
    return turbowasm_component_import_result_set(graph,type,out,&value);
}

static void run_application_composition(turbowasm_wasi02 *wasi,fixture_probe *native) {
    app_probe app={0};
    turbowasm_component component={0};
    turbowasm_component_instance instance={0};
    turbowasm_component_host_imports imports={.context=&app,.can_bind=app_can_bind,.invoke=app_invoke,
        .resource_kind=app_kind,.resource_check=app_check,.resource_drop=app_drop};
    turbowasm_component_host_value result={0};
    size_t count=0u;
    turbowasm_trap trap=TURBOWASM_TRAP_NONE;
    const uint32_t clocks=native->clock_calls;
    turbowasm_status load_status=turbowasm_component_load_borrowed(&component,mixed_component,sizeof mixed_component);
    if(load_status!=TURBOWASM_OK)
        fprintf(stderr,"WASI02 application composition fixture load failed: %d (%s)\n",
            (int)load_status,turbowasm_status_string(load_status));
    assert(load_status==TURBOWASM_OK);
    assert(turbowasm_wasi02_component_instance_create(&instance,&component,wasi)==TURBOWASM_LINK_ERROR);
    assert(instance.impl==NULL&&app.opens==0u&&native->clock_calls==clocks);
    app.claim_wasi_function=true;
    assert(turbowasm_wasi02_component_instance_create_with_host_imports(&instance,&component,wasi,&imports,1u)==TURBOWASM_LINK_ERROR);
    assert(instance.impl==NULL&&app.opens==0u&&native->clock_calls==clocks);
    app.claim_wasi_function=false;
    assert(turbowasm_wasi02_component_instance_create_with_host_imports(&instance,&component,wasi,&imports,1u)==TURBOWASM_OK);
    assert(turbowasm_wasi02_destroy(wasi)==TURBOWASM_INVALID_ARGUMENT);
    assert(turbowasm_component_instance_invoke(&instance,run_name(),NULL,0u,&result,1u,&count,&trap)==TURBOWASM_OK);
    assert(trap==TURBOWASM_TRAP_NONE&&count==1u&&result.kind==TURBOWASM_COMPONENT_HOST_U64);
    assert(result.as.u64==native->clock_value+23u&&native->clock_calls==clocks+1u);
    assert(app.opens==1u&&app.reads==1u&&app.drops==1u&&app.live==0u);
    assert(turbowasm_component_host_value_destroy(&result)==TURBOWASM_OK);

    /* Trap after own publication: final instance teardown must retire the
       app resource even though guest code never executes its drop. */
    assert(turbowasm_component_instance_invoke(&instance,(turbowasm_name){(const uint8_t *)"trap",4u},
        NULL,0u,&result,1u,&count,&trap)==TURBOWASM_TRAPPED);
    assert(app.opens==2u&&app.drops==1u&&app.live==2u);
    turbowasm_component_instance_destroy(&instance);
    assert(app.drops==2u&&app.live==0u&&app_check(&app,APP_COUNTER,2u)==TURBOWASM_TRAPPED);
    turbowasm_component_destroy(&component);

    /* An application may not claim a native resource declaration, even
       without a matching function callback. Reject before any Core start. */
    app.claim_wasi_resource=true;
    assert(turbowasm_component_load_borrowed(&component,turbowasm_wasi02_fixture_socket_create_tcp,
        turbowasm_wasi02_fixture_socket_create_tcp_size)==TURBOWASM_OK);
    assert(turbowasm_wasi02_component_instance_create_with_host_imports(&instance,&component,wasi,&imports,1u)==TURBOWASM_LINK_ERROR);
    assert(instance.impl==NULL&&app.opens==2u&&app.drops==2u);
    turbowasm_component_destroy(&component);
}

static void run_exit_fixture(
    turbowasm_wasi02 *wasi02) {
    turbowasm_component component = {0};
    turbowasm_component_instance instance = {0};
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    size_t result_count = 99u;

    assert(turbowasm_component_load_borrowed(
               &component,
               turbowasm_wasi02_fixture_cli_exit,
               turbowasm_wasi02_fixture_cli_exit_size) ==
           TURBOWASM_OK);
    assert(turbowasm_wasi02_component_instance_create(
               &instance, &component, wasi02) == TURBOWASM_OK);
    assert(turbowasm_component_instance_invoke(
               &instance,
               run_name(),
               NULL, 0u,
               NULL, 0u,
               &result_count,
               &trap) == TURBOWASM_INTERRUPTED);
    assert(trap == TURBOWASM_TRAP_NONE);
    assert(result_count == 0u);

    turbowasm_component_instance_destroy(&instance);
    turbowasm_component_destroy(&component);
}

int main(void) {
    turbowasm_wasi02 wasi02 = {0};
    turbowasm_wasi02_config config = {0};
    turbowasm_wasi_fs filesystem = {0};
    turbowasm_wasi_fs_config fs_config = {0};
    turbowasm_wasi_fs_descriptor root = {0};
    fixture_probe probe = {0};

    probe.clock_value = UINT64_C(0x1122334455667788);
    probe.random_value = UINT64_C(0x8877665544332211);
    diagnostic_probe = &probe;

    fs_config.descriptor_capacity = 8u;
    fs_config.provider.context = &probe;
    fs_config.provider.close = fs_close;
    fs_config.provider.read = fs_read;
    fs_config.provider.write = fs_write;
    assert(turbowasm_wasi_fs_init(
               &filesystem, &fs_config) == TURBOWASM_OK);
    assert(turbowasm_wasi_fs_bind_descriptor(
               &filesystem,
               3u,
               (turbowasm_wasi_fs_file){UINT64_C(55), 1u},
               true,
               "/",
               &root) == TURBOWASM_OK);

    config.provider.context = &probe;
    config.provider.monotonic_clock_now = monotonic_now;
    config.provider.random_u64 = random_u64;
    config.provider.exit = exit_status;

    config.filesystem = &filesystem;
    config.filesystem_resource_capacity = 8u;

    config.poll.context = &probe;
    config.poll.ready = poll_ready;
    config.poll.arm = poll_arm;
    config.poll.drop = poll_drop;
    config.pollable_capacity = 8u;

    config.streams.context = &probe;
    config.streams.get_stdin = get_stdin;
    config.streams.input_subscribe = input_subscribe;
    config.streams.input_drop = input_drop;
    config.streams.output_drop = output_drop;
    config.stream_resource_capacity = 8u;

    config.sockets.context = &probe;
    config.sockets.instance_network = socket_instance_network;
    config.sockets.network_drop = socket_network_drop;
    config.sockets.tcp_create = socket_tcp_create;
    config.sockets.tcp_drop = socket_tcp_drop;
    config.socket_network_resource_capacity = 4u;
    config.tcp_socket_resource_capacity = 4u;

    assert(turbowasm_wasi02_init(
               &wasi02, &config, NULL) == TURBOWASM_OK);

    assert(run_integer_fixture(
               &wasi02,
               "monotonic-clock",
               turbowasm_wasi02_fixture_monotonic_clock,
               turbowasm_wasi02_fixture_monotonic_clock_size,
               TURBOWASM_COMPONENT_HOST_U64) ==
           probe.clock_value);
    assert(run_integer_fixture(
               &wasi02,
               "random-u64",
               turbowasm_wasi02_fixture_random_u64,
               turbowasm_wasi02_fixture_random_u64_size,
               TURBOWASM_COMPONENT_HOST_U64) ==
           probe.random_value);
    run_exit_fixture(&wasi02);

    assert(run_integer_fixture(
               &wasi02,
               "filesystem-preopens",
               turbowasm_wasi02_fixture_filesystem_preopens,
               turbowasm_wasi02_fixture_filesystem_preopens_size,
               TURBOWASM_COMPONENT_HOST_U32) == 1u);
    assert(run_integer_fixture(
               &wasi02,
               "socket-instance-network",
               turbowasm_wasi02_fixture_socket_instance_network,
               turbowasm_wasi02_fixture_socket_instance_network_size,
               TURBOWASM_COMPONENT_HOST_U32) == 1u);
    run_shared_resource_fixtures(&wasi02,&probe);
    run_application_composition(&wasi02,&probe);

    assert(probe.clock_calls == 2u);
    assert(probe.random_calls == 1u);
    assert(probe.exit_calls == 1u);
    assert(probe.exit_success);

    assert(probe.stdin_calls == 1u);
    assert(probe.subscribe_calls == 1u);
    assert(probe.poll_ready_calls == 1u);
    assert(probe.poll_arm_calls == 1u);
    assert(probe.poll_drop_calls == 1u);
    assert(probe.input_drop_calls == 1u);

    assert(probe.socket_network_calls == 1u);
    assert(probe.socket_network_drop_calls == 1u);
    assert(probe.socket_tcp_create_calls == 1u);
    assert(probe.socket_tcp_drop_calls == 1u);

    assert(turbowasm_wasi02_destroy(
               &wasi02) == TURBOWASM_OK);

    assert(turbowasm_wasi_fs_close_descriptor(
               &filesystem, root) ==
           TURBOWASM_WASI_ERRNO_SUCCESS);
    assert(turbowasm_wasi_fs_destroy(
               &filesystem) == TURBOWASM_OK);
    assert(probe.fs_close_calls == 1u);
    return 0;
}
