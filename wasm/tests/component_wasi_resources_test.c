#include <wasi02.h>
#include <component_import.h>
#include <tinytest.h>
#include "fixtures/component_wasi_resources.h"
#include "wasi02/fixtures/generated/wasi02_toolchain_fixtures.h"
#include <stdlib.h>
#include <string.h>

typedef turbowasm_component_host_value host_value;
enum { STREAM_REP = 11, POLL_REP = 77, RESOURCE_CAPACITY = 8 };
static turbowasm_component component;
static turbowasm_component_instance instance;
static turbowasm_component_call call;
static turbowasm_wasi02 wasi;
static host_value stream, pollable;
static struct {
    size_t live, attempts, fail_at;
    unsigned input_drops, poll_drops, armed, inputs;
    bool ready, fail_drop;
    host_value *reentrant;
} probe;

static void *allocate(void *context, size_t size) {
    void *pointer;
    (void)context;
    if (++probe.attempts == probe.fail_at)
        return NULL;
    pointer = malloc(size);
    if (pointer != NULL)
        ++probe.live;
    return pointer;
}
static void deallocate(void *context, void *pointer) {
    (void)context;
    if (pointer != NULL) {
        check_true(probe.live != 0u);
        --probe.live;
    }
    free(pointer);
}
static turbowasm_status get_stdin(void *context, turbowasm_value *out) {
    (void)context;
    ++probe.inputs;
    *out = (turbowasm_value){.kind = TURBOWASM_VALUE_I64, .as.i64 = STREAM_REP};
    return TURBOWASM_OK;
}
static turbowasm_status subscribe(void *context, turbowasm_value input, turbowasm_value *out) {
    (void)context;
    check_equal(input.kind, TURBOWASM_VALUE_I64);
    check_equal(input.as.i64, (int64_t)STREAM_REP);
    *out = (turbowasm_value){.kind = TURBOWASM_VALUE_I64, .as.i64 = POLL_REP};
    return TURBOWASM_OK;
}
static void drop_input(void *context, turbowasm_value input) {
    (void)context;
    check_equal(input.as.i64, (int64_t)STREAM_REP);
    ++probe.input_drops;
}
static turbowasm_status ready(void *context, turbowasm_value value, bool *out) {
    (void)context;
    check_equal(value.as.i64, (int64_t)POLL_REP);
    *out = probe.ready;
    return TURBOWASM_OK;
}
static turbowasm_status arm(void *context, turbowasm_value value, uintptr_t *out) {
    (void)context;
    check_equal(value.as.i64, (int64_t)POLL_REP);
    *out = ++probe.armed;
    return TURBOWASM_OK;
}
static turbowasm_status drop_poll(void *context, turbowasm_value value) {
    (void)context;
    check_equal(value.as.i64, (int64_t)POLL_REP);
    ++probe.poll_drops;
    if (probe.reentrant != NULL) {
        host_value borrowed = {0};
        check_equal(turbowasm_component_host_value_borrow(probe.reentrant, &borrowed), TURBOWASM_INVALID_ARGUMENT);
        check_equal(turbowasm_component_host_value_destroy(probe.reentrant), TURBOWASM_INVALID_ARGUMENT);
    }
    return probe.fail_drop ? TURBOWASM_TRAPPED : TURBOWASM_OK;
}
static turbowasm_name name_span(const char *name) {
    return (turbowasm_name){(const uint8_t *)name, (uint32_t)strlen(name)};
}
static turbowasm_status invoke(const char *name, host_value *argument, host_value *out) {
    size_t count;
    turbowasm_trap trap;
    return turbowasm_component_instance_invoke(&instance, name_span(name), argument,
        argument != NULL ? 1u : 0u, out, out != NULL ? 1u : 0u, &count, &trap);
}
static void acquire_pollable(void) {
    host_value borrowed = {0};
    check_equal(invoke("get", NULL, &stream), TURBOWASM_OK);
    check_equal(turbowasm_component_host_value_borrow(&stream, &borrowed), TURBOWASM_OK);
    check_equal(invoke("subscribe", &borrowed, &pollable), TURBOWASM_OK);
    check_equal(turbowasm_component_host_value_destroy(&borrowed), TURBOWASM_OK);
    check_equal(probe.input_drops, 0u);
}

/* Same actual Component fixtures, through generic public registration rather
 * than the specialized WASI constructor. One live generation per kind makes
 * wrong-kind and stale tokens observable without a second resource engine. */
enum { PUBLIC_INPUT=1, PUBLIC_POLL=2, PUBLIC_TCP=3, PUBLIC_KINDS=4 };
typedef struct generic_provider {
    uint32_t issued[PUBLIC_KINDS], live[PUBLIC_KINDS], drops[PUBLIC_KINDS];
    uint32_t waits;
    bool fail_drop,fail_publication,error_result;
} generic_provider;

static bool import_name_is(turbowasm_component_name name,const char *expected) {
    size_t size=strlen(expected);
    return name.size==size&&memcmp(name.bytes,expected,size)==0;
}
static uint32_t generic_kind(void *context,turbowasm_component_name iface,turbowasm_component_name name) {
    (void)context;
    if(import_name_is(iface,"wasi:io/streams@0.2.8")&&import_name_is(name,"input-stream"))return PUBLIC_INPUT;
    if(import_name_is(iface,"wasi:io/poll@0.2.8")&&import_name_is(name,"pollable"))return PUBLIC_POLL;
    if(import_name_is(iface,"wasi:sockets/tcp@0.2.8")&&import_name_is(name,"tcp-socket"))return PUBLIC_TCP;
    return 0u;
}
static turbowasm_status generic_check(void *context,uint32_t kind,uint32_t handle) {
    generic_provider *p=context;
    return kind>0u&&kind<PUBLIC_KINDS&&handle!=0u&&p->live[kind]==handle?TURBOWASM_OK:TURBOWASM_TRAPPED;
}
static turbowasm_status generic_drop(void *context,uint32_t kind,uint32_t handle) {
    generic_provider *p=context;
    turbowasm_status status=generic_check(context,kind,handle);
    if(status!=TURBOWASM_OK)return status;
    p->live[kind]=0u;++p->drops[kind];
    return p->fail_drop?TURBOWASM_TRAPPED:TURBOWASM_OK;
}
static bool generic_type(const turbowasm_component_type_graph *graph,turbowasm_component_type_ref ref,
    turbowasm_component_type_kind kind,uint32_t count) {
    turbowasm_component_import_type_info info;
    return turbowasm_component_import_type_get(graph,ref,&info)&&info.kind==kind&&info.child_count==count;
}
static bool generic_resource_type(const turbowasm_component_type_graph *graph,turbowasm_component_type_ref ref,
    turbowasm_component_type_kind kind,uint32_t resource,void *context) {
    return generic_type(graph,ref,kind,1u)&&turbowasm_component_import_resource_type_kind(graph,ref,context)==resource;
}
static bool generic_can_bind(void *context,turbowasm_component_name iface,turbowasm_component_name function,
    const turbowasm_component_type_graph *graph,turbowasm_component_type_id type) {
    turbowasm_component_import_signature sig;
    if(!turbowasm_component_import_signature_get(graph,type,&sig)||sig.is_async)return false;
    if(import_name_is(iface,"wasi:cli/stdin@0.2.8")&&import_name_is(function,"get-stdin"))
        return sig.parameter_count==0u&&sig.has_result&&
            generic_resource_type(graph,sig.result,TURBOWASM_COMPONENT_TYPE_OWN,PUBLIC_INPUT,context);
    if(import_name_is(iface,"wasi:io/streams@0.2.8")&&import_name_is(function,"[method]input-stream.subscribe"))
        return sig.parameter_count==1u&&sig.has_result&&
            generic_resource_type(graph,sig.parameters[0],TURBOWASM_COMPONENT_TYPE_BORROW,PUBLIC_INPUT,context)&&
            generic_resource_type(graph,sig.result,TURBOWASM_COMPONENT_TYPE_OWN,PUBLIC_POLL,context);
    if(import_name_is(iface,"wasi:io/poll@0.2.8")&&import_name_is(function,"[method]pollable.block"))
        return sig.parameter_count==1u&&!sig.has_result&&
            generic_resource_type(graph,sig.parameters[0],TURBOWASM_COMPONENT_TYPE_BORROW,PUBLIC_POLL,context);
    if(import_name_is(iface,"wasi:sockets/tcp-create-socket@0.2.8")&&import_name_is(function,"create-tcp-socket")) {
        turbowasm_component_import_type_child ok,error;
        return sig.parameter_count==1u&&sig.has_result&&
            generic_type(graph,sig.parameters[0],TURBOWASM_COMPONENT_TYPE_ENUM,2u)&&
            generic_type(graph,sig.result,TURBOWASM_COMPONENT_TYPE_RESULT,2u)&&
            turbowasm_component_import_type_child_get(graph,sig.result,0u,&ok)&&ok.has_type&&
            generic_resource_type(graph,ok.type,TURBOWASM_COMPONENT_TYPE_OWN,PUBLIC_TCP,context)&&
            turbowasm_component_import_type_child_get(graph,sig.result,1u,&error)&&error.has_type&&
            generic_type(graph,error.type,TURBOWASM_COMPONENT_TYPE_ENUM,21u);
    }
    return false;
}
static turbowasm_status generic_invoke(void *context,turbowasm_host_call *host,
    turbowasm_component_name iface,turbowasm_component_name function,
    const turbowasm_component_type_graph *graph,turbowasm_component_type_id type,
    const turbowasm_component_value *args,size_t count,turbowasm_component_value *out,turbowasm_trap *trap) {
    generic_provider *p=context;
    uint32_t handle=0u,kind;
    (void)iface;
    *trap=TURBOWASM_TRAP_NONE;
    if(import_name_is(function,"get-stdin"))kind=PUBLIC_INPUT;
    else if(import_name_is(function,"[method]input-stream.subscribe")) {
        const turbowasm_component_value *arg=turbowasm_component_import_argument_at(args,count,0u);
        check_equal(turbowasm_component_import_borrow_get(graph,arg,p,PUBLIC_POLL,&handle),TURBOWASM_TYPE_MISMATCH);
        check_equal(handle,0u);
        check_equal(turbowasm_component_import_borrow_get(graph,arg,p,PUBLIC_INPUT,&handle),TURBOWASM_OK);
        check_equal(handle,p->live[PUBLIC_INPUT]);
        kind=PUBLIC_POLL;
    } else if(import_name_is(function,"[method]pollable.block")) {
        check_equal(turbowasm_component_import_borrow_get(graph,turbowasm_component_import_argument_at(args,count,0u),
            p,PUBLIC_POLL,&handle),TURBOWASM_OK);
        check_equal(handle,p->live[PUBLIC_POLL]);
        turbowasm_host_wait wait={0};int completed=-1;
        ++p->waits;
        turbowasm_status status=turbowasm_host_call_wait(host,(uintptr_t)0x446u,&wait,&completed);
        if(status!=TURBOWASM_OK)return status;
        check_equal(completed,0);
        check_equal(p->live[PUBLIC_POLL],handle);
        return TURBOWASM_OK;
    } else {
        turbowasm_component_host_value address={0};
        check_equal(turbowasm_component_import_scalar_get(turbowasm_component_import_argument_at(args,count,0u),&address),TURBOWASM_OK);
        check_equal(address.kind,TURBOWASM_COMPONENT_HOST_ENUM);
        check_equal(address.as.enum_index,0u);
        kind=PUBLIC_TCP;
        if(p->error_result) {
            host_value error={.kind=TURBOWASM_COMPONENT_HOST_ENUM,.as.enum_index=2u};
            host_value result={.kind=TURBOWASM_COMPONENT_HOST_RESULT,.as.result={1u,&error}};
            return turbowasm_component_import_result_set(graph,type,out,&result);
        }
    }
    check_equal(p->live[kind],0u);
    handle=++p->issued[kind];p->live[kind]=handle;
    turbowasm_status status=turbowasm_component_import_result_own(graph,type,out,p,kind,handle);
    if(status!=TURBOWASM_OK) {
        /* Pre-transfer failure leaves the provider's obligation unchanged. */
        check_equal(generic_drop(p,kind,handle),TURBOWASM_OK);
        return status;
    }
    if(p->fail_publication)probe.fail_at=probe.attempts+1u;
    return TURBOWASM_OK;
}
static turbowasm_component_host_imports generic_imports(generic_provider *p) {
    return (turbowasm_component_host_imports){.context=p,.can_bind=generic_can_bind,.invoke=generic_invoke,
        .resource_kind=generic_kind,.resource_check=generic_check,.resource_drop=generic_drop};
}

spec("Component capability owners and host-wait loans") {
    before_each() {
        turbowasm_wasi02_config config = {0};
        turbowasm_runtime_config runtime;
        memset(&probe, 0, sizeof(probe));
        turbowasm_runtime_config_init(&runtime);
        runtime.allocator.allocate = allocate;
        runtime.allocator.deallocate = deallocate;
        config.poll.ready = ready;
        config.poll.arm = arm;
        config.poll.drop = drop_poll;
        config.pollable_capacity = RESOURCE_CAPACITY;
        config.streams.get_stdin = get_stdin;
        config.streams.input_subscribe = subscribe;
        config.streams.input_drop = drop_input;
        config.stream_resource_capacity = RESOURCE_CAPACITY;
        check_equal(turbowasm_wasi02_init(&wasi, &config, &runtime), TURBOWASM_OK);
        check_equal(turbowasm_component_load_borrowed_with_config(&component,
            component_wasi_resources_bytes, sizeof(component_wasi_resources_bytes), &runtime), TURBOWASM_OK);
        check_equal(turbowasm_wasi02_component_instance_create(&instance, &component, &wasi), TURBOWASM_OK);
    }
    after_each() {
        probe.fail_at = 0u;
        probe.reentrant = NULL;
        turbowasm_component_call_destroy(&call);
        check_equal(turbowasm_component_host_value_destroy(&stream), TURBOWASM_OK);
        check_equal(turbowasm_component_host_value_destroy(&pollable), TURBOWASM_OK);
        turbowasm_component_instance_destroy(&instance);
        turbowasm_component_destroy(&component);
        check_equal(turbowasm_wasi02_destroy(&wasi), TURBOWASM_OK);
        check_equal(probe.live, (size_t)0);
    }
    it("registers named host resources, lends them across a wait and retires their owners once") {
        generic_provider p={0};
        turbowasm_component_host_imports imports=generic_imports(&p),duplicate[2]={imports,imports};
        host_value borrowed={0};
        turbowasm_host_wait wait;
        turbowasm_component_instance_destroy(&instance);
        check_equal(turbowasm_component_instance_create_with_host_imports(&instance,&component,duplicate,2u),TURBOWASM_LINK_ERROR);
        check_null(instance.impl);
        check_equal(turbowasm_component_instance_create_with_host_imports(&instance,&component,&imports,1u),TURBOWASM_OK);
        memset(&imports,0,sizeof imports);
        check_equal(invoke("get",NULL,&stream),TURBOWASM_OK);
        check_equal(turbowasm_component_host_value_borrow(&stream,&borrowed),TURBOWASM_OK);
        check_equal(invoke("subscribe",&borrowed,&pollable),TURBOWASM_OK);
        check_equal(turbowasm_component_host_value_destroy(&borrowed),TURBOWASM_OK);
        check_equal(p.live[PUBLIC_INPUT],1u);check_equal(p.live[PUBLIC_POLL],1u);
        check_equal(turbowasm_component_host_value_borrow(&pollable,&borrowed),TURBOWASM_OK);
        check_equal(turbowasm_component_call_create(&call,&instance,name_span("block"),&borrowed,1u),TURBOWASM_OK);
        check_equal(turbowasm_component_call_resume(&call,NULL),TURBOWASM_YIELDED);
        check_true(turbowasm_component_call_pending_host_wait(&call,&wait));
        check_equal(wait.operation_token,(uintptr_t)0x446u);
        check_equal(turbowasm_component_host_value_destroy(&pollable),TURBOWASM_INVALID_ARGUMENT);
        turbowasm_component_instance_destroy(&instance);
        check_equal(turbowasm_component_call_complete_host_wait(&call,wait,0),TURBOWASM_OK);
        check_equal(turbowasm_component_call_resume(&call,NULL),TURBOWASM_OK);
        check_equal(p.waits,1u);
        turbowasm_component_call_destroy(&call);
        check_equal(turbowasm_component_host_value_destroy(&borrowed),TURBOWASM_OK);
        p.fail_drop=true;
        check_equal(turbowasm_component_host_value_destroy(&pollable),TURBOWASM_TRAPPED);
        p.fail_drop=false;
        check_equal(turbowasm_component_host_value_destroy(&stream),TURBOWASM_OK);
        check_equal(p.drops[PUBLIC_INPUT],1u);check_equal(p.drops[PUBLIC_POLL],1u);
        check_equal(generic_check(&p,PUBLIC_POLL,1u),TURBOWASM_TRAPPED);
    }
    it("publishes and rolls back indirect own results using the original TCP Component") {
        generic_provider p={0};
        turbowasm_component_host_imports imports=generic_imports(&p);
        turbowasm_runtime_config runtime;
        host_value result={0};
        turbowasm_component_instance_destroy(&instance);
        turbowasm_component_destroy(&component);
        turbowasm_runtime_config_init(&runtime);
        runtime.allocator.allocate=allocate;runtime.allocator.deallocate=deallocate;
        check_equal(turbowasm_component_load_borrowed_with_config(&component,turbowasm_wasi02_fixture_socket_create_tcp,
            turbowasm_wasi02_fixture_socket_create_tcp_size,&runtime),TURBOWASM_OK);
        check_equal(turbowasm_component_instance_create_with_host_imports(&instance,&component,&imports,1u),TURBOWASM_OK);
        /* Force the first canonical table allocation after a successful
           result_own setter. Runtime, not the callback, owns the drop. */
        p.fail_publication=true;
        check_equal(invoke("run",NULL,&result),TURBOWASM_OUT_OF_MEMORY);
        probe.fail_at=0u;p.fail_publication=false;
        check_equal(p.issued[PUBLIC_TCP],1u);check_equal(p.drops[PUBLIC_TCP],1u);
        check_equal(p.live[PUBLIC_TCP],0u);
        check_equal(generic_check(&p,PUBLIC_TCP,1u),TURBOWASM_TRAPPED);
        /* A trap/failed invocation must not affect the next instance. */
        turbowasm_component_instance_destroy(&instance);
        check_equal(turbowasm_component_instance_create_with_host_imports(&instance,&component,&imports,1u),TURBOWASM_OK);
        p.error_result=true;
        check_equal(invoke("run",NULL,&result),TURBOWASM_OK);
        check_equal(result.as.u32,0u);check_equal(p.issued[PUBLIC_TCP],1u);
        check_equal(turbowasm_component_host_value_destroy(&result),TURBOWASM_OK);
        p.error_result=false;
        check_equal(invoke("run",NULL,&result),TURBOWASM_OK);
        check_equal(result.kind,TURBOWASM_COMPONENT_HOST_U32);check_equal(result.as.u32,1u);
        check_equal(turbowasm_component_host_value_destroy(&result),TURBOWASM_OK);
        check_equal(p.issued[PUBLIC_TCP],2u);check_equal(p.drops[PUBLIC_TCP],2u);
        check_equal(p.live[PUBLIC_TCP],0u);
        turbowasm_component_instance_destroy(&instance);
    }
    it("pins the capability owner and resource across host-wait completion") {
        host_value borrowed = {0};
        turbowasm_host_wait wait;
        acquire_pollable();
        check_equal(turbowasm_component_host_value_borrow(&pollable, &borrowed), TURBOWASM_OK);
        check_equal(turbowasm_component_call_create(&call, &instance, name_span("block"), &borrowed, 1u), TURBOWASM_OK);
        check_equal(turbowasm_component_call_resume(&call, NULL), TURBOWASM_YIELDED);
        check_equal(turbowasm_component_call_yield_reason_get(&call), TURBOWASM_YIELD_HOST_WAIT);
        check_equal(turbowasm_component_host_value_destroy(&pollable), TURBOWASM_INVALID_ARGUMENT);
        turbowasm_component_instance_destroy(&instance);
        turbowasm_component_destroy(&component);
        check_equal(turbowasm_wasi02_destroy(&wasi), TURBOWASM_INVALID_ARGUMENT);
        check_true(turbowasm_component_call_pending_host_wait(&call, &wait));
        probe.ready = true;
        check_equal(turbowasm_component_call_complete_host_wait(&call, wait, 0), TURBOWASM_OK);
        check_equal(turbowasm_component_call_resume(&call, NULL), TURBOWASM_OK);
        check_equal(probe.poll_drops, 0u);
        check_equal(turbowasm_component_host_value_destroy(&borrowed), TURBOWASM_OK);
        check_equal(turbowasm_component_host_value_destroy(&pollable), TURBOWASM_OK);
        check_equal(probe.poll_drops, 1u);
    }
    it("unwinds nested borrow loans when a host-wait call is cancelled") {
        host_value borrowed = {0};
        acquire_pollable();
        check_equal(turbowasm_component_host_value_borrow(&pollable, &borrowed), TURBOWASM_OK);
        check_equal(turbowasm_component_call_create(&call, &instance, name_span("block"), &borrowed, 1u), TURBOWASM_OK);
        check_equal(turbowasm_component_call_resume(&call, NULL), TURBOWASM_YIELDED);
        turbowasm_component_call_destroy(&call);
        check_equal(probe.poll_drops, 0u);
        check_equal(turbowasm_component_host_value_destroy(&pollable), TURBOWASM_OK);
        check_equal(probe.poll_drops, 1u);
        check_equal(turbowasm_component_host_value_destroy(&borrowed), TURBOWASM_OK);
    }
    it("invalidates the owner before invoking a reentrant provider destructor") {
        host_value shadow;
        acquire_pollable();
        shadow = pollable;
        probe.reentrant = &shadow;
        check_equal(turbowasm_component_host_value_destroy(&pollable), TURBOWASM_OK);
        probe.reentrant = NULL;
        check_equal((int)pollable.kind, 0);
        check_equal(probe.poll_drops, 1u);
    }
    it("moves provider ownership once and drops unstarted transferred calls") {
        host_value output = {0};
        size_t count;
        turbowasm_trap trap;
        acquire_pollable();
        check_equal(turbowasm_component_instance_invoke_move(&instance, name_span("echo"),
            &pollable, 1u, &output, 1u, &count, &trap), TURBOWASM_OK);
        check_equal((int)pollable.kind, 0);
        check_equal(turbowasm_component_call_create_move(&call, &instance,
            name_span("consume"), &output, 1u), TURBOWASM_OK);
        check_equal((int)output.kind, 0);
        turbowasm_component_call_destroy(&call);
        check_equal(probe.poll_drops, 1u);
    }
    it("consumes a failed provider destructor without leaving an unreachable capability") {
        acquire_pollable();
        probe.fail_drop = true;
        check_equal(turbowasm_component_host_value_destroy(&pollable), TURBOWASM_TRAPPED);
        check_equal((int)pollable.kind, 0);
        check_equal(turbowasm_component_host_value_destroy(&pollable), TURBOWASM_OK);
        check_equal(probe.poll_drops, 1u);
        probe.fail_drop = false;
    }
    it("uses the configured allocator for lifted owners and releases reps on failure") {
        host_value output = {0};
        size_t owner_allocation, live;
        unsigned before;
        /* Warm the canonical table; the final resume allocation creates the host
         * owner, after Core execution and canonical handle removal have completed. */
        check_equal(invoke("get", NULL, &stream), TURBOWASM_OK);
        check_equal(turbowasm_component_host_value_destroy(&stream), TURBOWASM_OK);
        check_equal(turbowasm_component_call_create(&call, &instance,
            name_span("get"), NULL, 0u), TURBOWASM_OK);
        probe.attempts = 0u;
        check_equal(turbowasm_component_call_resume(&call, NULL), TURBOWASM_OK);
        owner_allocation = probe.attempts;
        check_true(owner_allocation != 0u);
        check_equal(turbowasm_component_call_take_result(&call, &output), TURBOWASM_OK);
        turbowasm_component_call_destroy(&call);
        check_equal(turbowasm_component_host_value_destroy(&output), TURBOWASM_OK);
        live = probe.live;
        before = probe.input_drops;
        check_equal(turbowasm_component_call_create(&call, &instance,
            name_span("get"), NULL, 0u), TURBOWASM_OK);
        probe.attempts = 0u;
        probe.fail_at = owner_allocation;
        check_equal(turbowasm_component_call_resume(&call, NULL), TURBOWASM_OUT_OF_MEMORY);
        probe.fail_at = 0u;
        check_equal(probe.input_drops, before + 1u);
        check_equal(probe.inputs, probe.input_drops);
        turbowasm_component_call_destroy(&call);
        check_equal(probe.live, live);
    }
}
