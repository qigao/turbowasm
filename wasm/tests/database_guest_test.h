#ifndef TURBOWASM_DATABASE_GUEST_TEST_H
#define TURBOWASM_DATABASE_GUEST_TEST_H

#include "database_native.h"
#include "fixtures/database_bridge.h"
#include <core/clock.h>
#include <threads/threads.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

enum { SUBMIT=8,POLL,AWAIT,RECEIPT,READ,TAKE,CANCEL,DROP,PUT,GET,GROW };

typedef struct wake_signal {sync_mutex_t mutex;sync_cond_t cond;bool ready;} wake_signal;
static inline void notify(void *context) {
    wake_signal *s=context;
    sync_mutex_lock(&s->mutex);
    s->ready=true;
    sync_cond_signal(&s->cond);
    sync_mutex_unlock(&s->mutex);
}
static inline void deliver(tw_db_worker *worker,wake_signal *s) {
    cflow_waitable wait=tw_db_worker_waitable(worker);
    assert(cflow_waitable_arm(&wait,(cflow_waker){notify,s}));
    const uint64_t deadline=hrtime()+UINT64_C(10000000000);
    sync_mutex_lock(&s->mutex);
    while(!s->ready) {
        uint64_t now=hrtime();
        assert(now<deadline);
        assert(sync_cond_timedwait(&s->cond,&s->mutex,deadline-now)==SALTS_OK);
    }
    s->ready=false;
    sync_mutex_unlock(&s->mutex);
    assert(tw_db_worker_progress(worker)==TW_DB_OK);
}

static inline turbowasm_value i32(uint32_t n) {
    return (turbowasm_value){.kind=TURBOWASM_VALUE_I32,.as.i32=(int32_t)n};
}
static inline turbowasm_value i64(uint64_t n) {
    int64_t bits;memcpy(&bits,&n,sizeof bits);
    return (turbowasm_value){.kind=TURBOWASM_VALUE_I64,.as.i64=bits};
}
static inline void call(turbowasm_instance *i,uint32_t fn,const turbowasm_value *args,
    size_t n,turbowasm_value *result,size_t count) {
    size_t actual=0;turbowasm_trap trap=TURBOWASM_TRAP_NONE;
    assert(turbowasm_instance_invoke(i,fn,args,n,result,count,&actual,&trap)==TURBOWASM_OK);
    assert(actual==count&&trap==TURBOWASM_TRAP_NONE);
}
static inline uint64_t submit(turbowasm_instance *i,uint32_t op,uint64_t owner,
    const uint8_t *bytes,size_t size,tw_db_status expected) {
    for(size_t j=0;j<size;++j) {
        turbowasm_value a[]={i32(8192+(uint32_t)j),i32(bytes[j])};
        call(i,PUT,a,2,NULL,0);
    }
    turbowasm_value a[]={i32(op),i64(owner),i64(8192),i64(size)},r[2];
    call(i,SUBMIT,a,4,r,2);
    assert(r[0].as.i32==(int32_t)expected);
    assert((r[1].as.i64!=0)==(expected==TW_DB_OK));
    return (uint64_t)r[1].as.i64;
}
static inline void single(turbowasm_instance *i,uint32_t fn,uint64_t op,tw_db_status expected) {
    turbowasm_value a=i64(op),r;
    call(i,fn,&a,1,&r,1);
    assert(r.as.i32==(int32_t)expected);
}
static inline void receipt(turbowasm_instance *i,uint64_t op,tw_db_outcome outcome,size_t size) {
    turbowasm_value a=i64(op),r[3];
    call(i,RECEIPT,&a,1,r,3);
    if(r[0].as.i32!=TW_DB_OK||r[1].as.i32!=(int32_t)outcome||
        (uint64_t)r[2].as.i64!=size)
        fprintf(stderr,"DB receipt op=%" PRIu64 " status=%d outcome=%d bytes=%" PRIu64
            " expected status=%d outcome=%d bytes=%zu\n",op,
            (int)r[0].as.i32,(int)r[1].as.i32,(uint64_t)r[2].as.i64,
            (int)TW_DB_OK,(int)outcome,size);
    assert(r[0].as.i32==TW_DB_OK&&r[1].as.i32==(int32_t)outcome&&
        (uint64_t)r[2].as.i64==size);
}
static inline void check_bytes(turbowasm_instance *i,uint64_t op,
    const uint8_t *expected,size_t size) {
    receipt(i,op,TW_DB_SUCCESS,size);
    /* Read the same immutable operation result in two passes, including
       a nonzero offset. This never advances the provider cursor. */
    size_t split=size/2;
    for(unsigned pass=0;pass<2;++pass) {
        size_t offset=pass?split:0,n=pass?size-split:split;
        turbowasm_value args[]={i64(op),i64(offset),i64(1000+offset),i64(n)},r[2];
        call(i,READ,args,4,r,2);
        assert(r[0].as.i32==TW_DB_OK&&(uint64_t)r[1].as.i64==n);
    }
    for(size_t j=0;j<size;++j) {
        turbowasm_value a=i32(1000+(uint32_t)j),v;
        call(i,GET,&a,1,&v,1);assert(v.as.i32==expected[j]);
    }
}
static inline void trap_read(turbowasm_instance *i,uint64_t op,size_t size) {
    turbowasm_value a[]={i64(op),i64(0),i64(65535),i64(size)},r[2];
    size_t count=0;turbowasm_trap trap=TURBOWASM_TRAP_NONE;
    assert(turbowasm_instance_invoke(i,READ,a,4,r,2,&count,&trap)==TURBOWASM_TRAPPED);
    assert(trap==TURBOWASM_TRAP_MEMORY_OUT_OF_BOUNDS);
}
static inline uint64_t take(turbowasm_instance *i,uint64_t op) {
    turbowasm_value a=i64(op),r[2];call(i,TAKE,&a,1,r,2);
    assert(r[0].as.i32==TW_DB_OK&&r[1].as.i64);
    single(i,DROP,op,TW_DB_OK);
    return (uint64_t)r[1].as.i64;
}
static inline void settle(tw_db_bridge *bridge,tw_db_worker *worker,wake_signal *wake,
    turbowasm_instance *instance,uint64_t op) {
    turbowasm_execution execution={0};
    turbowasm_value a=i64(op);
    assert(turbowasm_execution_create(&execution,instance,AWAIT,&a,1)==TURBOWASM_OK);
    /* A native result is never published before owner-side mailbox progress. */
    assert(tw_db_bridge_resume(bridge,&execution,NULL)==TURBOWASM_YIELDED);
    assert(turbowasm_execution_yield_reason_get(&execution)==TURBOWASM_YIELD_HOST_WAIT);
    deliver(worker,wake);
    assert(tw_db_bridge_wake(bridge,&execution)==TW_DB_OK);
    assert(tw_db_bridge_resume(bridge,&execution,NULL)==TURBOWASM_OK);
    assert(turbowasm_execution_result_count(&execution)==2);
    assert(turbowasm_execution_result_at(&execution,0)->as.i32==TW_DB_OK);
    assert(turbowasm_execution_result_at(&execution,1)->as.i32==TW_DB_TERMINAL);
    assert(tw_db_bridge_destroy_execution(bridge,&execution)==TW_DB_OK);
}

static inline void finish_ok(tw_db_bridge *bridge,tw_db_worker *worker,wake_signal *wake,
    turbowasm_instance *instance,uint64_t owner,tw_db_opcode code) {
    uint64_t op=submit(instance,code,owner,NULL,0,TW_DB_OK);
    settle(bridge,worker,wake,instance,op);
    receipt(instance,op,TW_DB_SUCCESS,0);single(instance,DROP,op,TW_DB_OK);
}


#ifdef TW_DB_C_GUEST_PATH
#include <stdlib.h>
#ifdef TW_DB_TEST_MIR
#include "instance_internal.h"
#include "jit/mir_backend.h"
#endif

static inline uint32_t c_guest_export(const turbowasm_module *module,const char *name) {
    for(size_t i=0;i<turbowasm_module_export_count(module);++i) {
        const turbowasm_export_desc *e=turbowasm_module_export_at(module,i);
        if(e->kind==TURBOWASM_EXTERN_FUNCTION&&e->name.size==strlen(name)&&
            memcmp(e->name.bytes,name,e->name.size)==0)return e->item_index;
    }
    assert(0&&"missing C guest export");return UINT32_MAX;
}

/* Execute a compiled C guest with the real configured native provider.
 * One admitted operation parks exactly once: only owner-side progress
 * publishes the receipt. Check shutdown rather than silently draining
 * resources that the guest forgot to close. */
static inline void qualify_c_guest(const tw_db_policy *grants,const tw_db_capacity *limits,
    const tw_db_native_config *composition,const char *entry,unsigned expected_parks) {
    FILE *in=fopen(TW_DB_C_GUEST_PATH,"rb");assert(in);
    assert(fseek(in,0,SEEK_END)==0);long length=ftell(in);assert(length>0);
    assert(fseek(in,0,SEEK_SET)==0);
    uint8_t *bytes=malloc((size_t)length);assert(bytes);
    assert(fread(bytes,1,(size_t)length,in)==(size_t)length);assert(fclose(in)==0);

    tw_db_native native={0};tw_db_worker worker={0};tw_db_bridge bridge={0};tw_db_dispatch dispatch={0};
    const tw_db_worker_config wc={limits->operations,limits->result_bytes,16384,UINT64_C(30000000000),tw_db_native_step,&native};
    assert(tw_db_native_init(&native,grants,composition)==TW_DB_OK);
    assert(tw_db_worker_init(&worker,&bridge,&wc,&dispatch)==TW_DB_OK);
    assert(tw_db_bridge_init(&bridge,grants,limits,&dispatch)==TW_DB_OK);
    turbowasm_module module={0};turbowasm_linker linker={0};turbowasm_instance instance={0};
    assert(turbowasm_module_load_borrowed(&module,bytes,(size_t)length)==TURBOWASM_OK);
    assert(turbowasm_linker_init(&linker)==TURBOWASM_OK);
    assert(tw_db_bridge_define(&bridge,&linker)==TURBOWASM_OK);
    assert(turbowasm_instance_create_linked(&instance,&module,&linker)==TURBOWASM_OK);
#ifdef TW_DB_TEST_MIR
    turbowasm_jit_backend jit={0};
    assert(turbowasm_mir_backend_create(&jit)==TURBOWASM_OK);
    assert(turbowasm_jit_instance_attach_backend(instance.impl,&jit,1)==TURBOWASM_OK);
#endif
    assert(tw_db_bridge_bind(&bridge,&instance)==TW_DB_OK);
    wake_signal wake={0};sync_mutex_init(&wake.mutex);sync_cond_init(&wake.cond);
    turbowasm_execution execution={0};
    assert(turbowasm_execution_create(&execution,&instance,c_guest_export(&module,entry),
        NULL,0)==TURBOWASM_OK);
    turbowasm_status status=tw_db_bridge_resume(&bridge,&execution,NULL);
    unsigned parks=0;
    while(status==TURBOWASM_YIELDED) {
        assert(++parks<=expected_parks&&turbowasm_execution_yield_reason_get(&execution)==TURBOWASM_YIELD_HOST_WAIT);
        deliver(&worker,&wake);
        assert(tw_db_bridge_wake(&bridge,&execution)==TW_DB_OK);
        status=tw_db_bridge_resume(&bridge,&execution,NULL);
    }
    assert(status==TURBOWASM_OK&&turbowasm_execution_result_count(&execution)==1);
    const turbowasm_value *result=turbowasm_execution_result_at(&execution,0);
    assert(result->kind==TURBOWASM_VALUE_I32);
    if(result->as.i32)fprintf(stderr,"C database guest %s failed at source line %d\n",entry,result->as.i32);
    assert(result->as.i32==0&&parks==expected_parks);
#ifdef TW_DB_TEST_MIR
    turbowasm_instance_impl *p=instance.impl;
    assert(p->jit_functions[c_guest_export(&module,"tw_db_guest_submit")].state==TURBOWASM_JIT_COMPILED);
    assert(p->jit_functions[c_guest_export(&module,"tw_db_guest_await")].state==TURBOWASM_JIT_COMPILED);
    assert(p->jit_functions[c_guest_export(&module,"tw_db_guest_read")].state==TURBOWASM_JIT_COMPILED);
#endif
    assert(tw_db_bridge_destroy_execution(&bridge,&execution)==TW_DB_OK);
    tw_db_bridge_stop(&bridge);
    turbowasm_instance_destroy(&instance);turbowasm_linker_destroy(&linker);
    turbowasm_module_destroy(&module);free(bytes);
    assert(tw_db_bridge_detach(&bridge)==TW_DB_OK);
    tw_db_shutdown_action action={0};
    assert(tw_db_bridge_shutdown_step(&bridge,&action)==TW_DB_OK&&action.kind==TW_DB_SHUTDOWN_DONE);
    cflow_waitable wait=tw_db_worker_waitable(&worker);cflow_waitable_cancel(&wait);
    assert(tw_db_worker_destroy(&worker)==TW_DB_OK);
    assert(tw_db_bridge_destroy(&bridge)==TW_DB_OK);
    assert(tw_db_native_destroy(&native)==TW_DB_OK);
    sync_cond_destroy(&wake.cond);sync_mutex_destroy(&wake.mutex);
    fprintf(stderr,"C database guest %s: %u real host waits and checked drain\n",entry,parks);
}
#endif


#ifdef TW_DB_TEST_COMPONENT
#include "database_component.h"
#include "component_api_internal.h"
#include "wasi02.h"
#ifdef TW_DB_TEST_MIR
#include "instance_internal.h"
#include "jit/mir_backend.h"
#endif

/* The real native owner publishes completions only through Worker progress.
 * Retire relinquished operation receipts between guest resumes, so a long
 * Component call needs only the configured bounded operation table. No
 * implicit close is allowed in this qualification: every guest resource
 * must be explicitly closed and dropped. Count only explicitly expected
 * failed-no-effect receipts; other outcomes fail immediately. */
static inline unsigned component_retire_receipts(tw_db_bridge *bridge,const tw_db_capacity *limits,
    unsigned *failed,unsigned expected_failed) {
    unsigned retired=0;
    for(;;) {
        tw_db_shutdown_action action={0};
        assert(tw_db_bridge_cleanup_step(bridge,&action)==TW_DB_OK);
        if(action.kind==TW_DB_SHUTDOWN_DONE)return retired;
        assert(action.kind==TW_DB_SHUTDOWN_RETIRED);
        if(action.receipt.outcome==TW_DB_FAILED_NO_EFFECT)assert(++*failed<=expected_failed);
        else assert(action.receipt.outcome==TW_DB_SUCCESS);
        assert(++retired<=limits->operations);
    }
}
static inline void qualify_component_guest_with_wasi(const tw_db_policy *grants,const tw_db_capacity *limits,
    const tw_db_native_config *composition,const uint8_t *bytes,size_t length,
    const char *entry,unsigned expected_parks,unsigned expected_failed,turbowasm_wasi02 *wasi,
    const turbowasm_runtime_config *runtime_config) {
    tw_db_native native={0};tw_db_worker worker={0};tw_db_bridge bridge={0};tw_db_dispatch dispatch={0};
    const tw_db_worker_config wc={limits->operations,limits->result_bytes,16384,UINT64_C(30000000000),tw_db_native_step,&native};
    assert(tw_db_native_init(&native,grants,composition)==TW_DB_OK);
    assert(tw_db_worker_init(&worker,&bridge,&wc,&dispatch)==TW_DB_OK);
    assert(tw_db_bridge_init(&bridge,grants,limits,&dispatch)==TW_DB_OK);
    turbowasm_component component={0};turbowasm_component_instance instance={0};
    turbowasm_component_host_imports imports={0};
    assert(tw_db_component_imports(&bridge,&imports)==TW_DB_OK);
    turbowasm_status status=turbowasm_component_load_borrowed_with_config(
        &component,bytes,length,runtime_config);
    if(status!=TURBOWASM_OK)fprintf(stderr,"Database Component load failed: %d\n",(int)status);
    assert(status==TURBOWASM_OK);
#ifdef TW_DB_TEST_COMPONENT_WASI
    if(wasi) {
        assert(turbowasm_component_instance_create_with_host_imports(
            &instance,&component,&imports,1)==TURBOWASM_LINK_ERROR);
        assert(!instance.impl);
        status=turbowasm_wasi02_component_instance_create(&instance,&component,wasi);
        if(status!=TURBOWASM_UNSUPPORTED)
            fprintf(stderr,"WASI02 without database resource bindings returned %d\n",(int)status);
        assert(status==TURBOWASM_UNSUPPORTED);
        assert(!instance.impl);
        status=turbowasm_wasi02_component_instance_create_with_host_imports(
            &instance,&component,wasi,&imports,1);
        if(status==TURBOWASM_OK)assert(turbowasm_wasi02_destroy(wasi)==TURBOWASM_INVALID_ARGUMENT);
    } else
#endif
    {
        assert(!wasi);
        status=turbowasm_component_instance_create_with_host_imports(&instance,&component,&imports,1);
    }
    if(status!=TURBOWASM_OK)fprintf(stderr,"Database Component link failed: %d\n",(int)status);
    assert(status==TURBOWASM_OK);
    turbowasm_component_instance_public_impl *impl=instance.impl;
#ifdef TW_DB_TEST_MIR
    for(uint32_t i=0;i<impl->exec.core_instance_count;++i) {
        if(!impl->exec.core_instances[i].impl)continue;
        turbowasm_jit_backend backend={0};
        assert(turbowasm_mir_backend_create(&backend)==TURBOWASM_OK);
        assert(turbowasm_jit_instance_attach_backend(impl->exec.core_instances[i].impl,&backend,1)==TURBOWASM_OK);
    }
#endif
    assert(tw_db_component_bind(&bridge,&instance)==TW_DB_OK);
    wake_signal wake={0};sync_mutex_init(&wake.mutex);sync_cond_init(&wake.cond);
    turbowasm_component_call call={0};
    turbowasm_name name={(const uint8_t *)entry,(uint32_t)strlen(entry)};
    assert(turbowasm_component_call_create(&call,&instance,name,NULL,0)==TURBOWASM_OK);
    status=tw_db_component_resume(&bridge,&call,NULL);
    unsigned parks=0,retired=0,failed=0;
    while(status==TURBOWASM_YIELDED) {
        assert(++parks<=expected_parks&&turbowasm_component_call_yield_reason_get(&call)==TURBOWASM_YIELD_HOST_WAIT);
        assert(tw_db_component_wake(&bridge,&call)==TW_DB_PENDING);
        deliver(&worker,&wake);
        retired+=component_retire_receipts(&bridge,limits,&failed,expected_failed);
        assert(tw_db_component_wake(&bridge,&call)==TW_DB_OK);
        status=tw_db_component_resume(&bridge,&call,NULL);
    }
    if(status!=TURBOWASM_OK)fprintf(stderr,"Database Component %s failed after %u waits: %d trap=%d\n",
        entry,parks,(int)status,(int)turbowasm_component_call_trap(&call));
    assert(status==TURBOWASM_OK&&turbowasm_component_call_result_count(&call)==1);
    turbowasm_component_host_value value={0};
    assert(turbowasm_component_call_take_result(&call,&value)==TURBOWASM_OK&&
        value.kind==TURBOWASM_COMPONENT_HOST_U32);
    if(value.as.u32!=1)fprintf(stderr,"Database Component %s returned %u after %u waits\n",
        entry,value.as.u32,parks);
    assert(value.as.u32==1&&parks==expected_parks);
    assert(turbowasm_component_host_value_destroy(&value)==TURBOWASM_OK);
    assert(tw_db_component_destroy_call(&bridge,&call)==TW_DB_OK);
    retired+=component_retire_receipts(&bridge,limits,&failed,expected_failed);
    assert(retired==expected_parks&&failed==expected_failed&&impl->exec.resource_table.live_count==0);
#ifdef TW_DB_TEST_MIR
    /* Resolve the exact canon-lift export instead of assuming the hand-
       encoded two-module topology. Standard componentize adds shim/fixup
       modules. The actual guest function must compile under MIR. */
    const turbowasm_component_core_call_adapter *adapter=NULL;
    for(uint32_t i=0;i<impl->exec.binary->export_count;++i) {
        const turbowasm_component_export *export_desc=&impl->exec.binary->exports[i];
        if(export_desc->kind!=TURBOWASM_COMPONENT_EXTERN_FUNCTION||
            export_desc->name.size!=name.size||memcmp(export_desc->name.bytes,name.bytes,name.size))continue;
        uint32_t index=impl->exec.function_adapter_indices[export_desc->item_index];
        assert(index<impl->exec.adapter_count&&adapter==NULL);
        adapter=&impl->exec.functions[index];
    }
    assert(adapter&&adapter->instance&&adapter->instance->impl);
    turbowasm_instance_impl *relay=adapter->instance->impl;
    assert(relay->jit_functions[adapter->function_index].state==TURBOWASM_JIT_COMPILED);
#endif
    tw_db_bridge_stop(&bridge);
    turbowasm_component_instance_destroy(&instance);
    turbowasm_component_destroy(&component);
    assert(tw_db_component_detach(&bridge)==TW_DB_OK);
    tw_db_shutdown_action action={0};
    assert(tw_db_bridge_shutdown_step(&bridge,&action)==TW_DB_OK&&action.kind==TW_DB_SHUTDOWN_DONE);
    cflow_waitable wait=tw_db_worker_waitable(&worker);cflow_waitable_cancel(&wait);
    assert(tw_db_worker_destroy(&worker)==TW_DB_OK);
    assert(tw_db_bridge_destroy(&bridge)==TW_DB_OK);
    assert(tw_db_native_destroy(&native)==TW_DB_OK);
    sync_cond_destroy(&wake.cond);sync_mutex_destroy(&wake.mutex);
    fprintf(stderr,"Native database Component %s: %u real host waits, %u retired receipts (%u failed-no-effect), no remaining resource\n",
        entry,parks,retired,failed);
}

static inline void qualify_component_guest(const tw_db_policy *grants,const tw_db_capacity *limits,
    const tw_db_native_config *composition,const uint8_t *bytes,size_t length,
    const char *entry,unsigned expected_parks,unsigned expected_failed) {
    qualify_component_guest_with_wasi(grants,limits,composition,bytes,length,
        entry,expected_parks,expected_failed,NULL,NULL);
}
#endif

#endif
