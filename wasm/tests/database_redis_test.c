#include "database_redis.h"
#include "database_guest_test.h"
#include <stdlib.h>
#ifdef TW_DB_TEST_MIR
#include "instance_internal.h"
#include "jit/mir_backend.h"
#define ENGINE "mir"
#else
#define ENGINE "interp"
#endif

#define COMMANDS (TW_DB_MASK(TW_DB_GET)|TW_DB_MASK(TW_DB_SET)|TW_DB_MASK(TW_DB_DEL)| \
    TW_DB_MASK(TW_DB_EXISTS)|TW_DB_MASK(TW_DB_HGET)|TW_DB_MASK(TW_DB_HSET))
static const tw_db_alias grants[]={
    {"cache",TW_DB_REDIS,0,COMMANDS,NULL,0},
    {"readonly",TW_DB_REDIS,0,TW_DB_MASK(TW_DB_GET),NULL,0},
    {"bad.auth",TW_DB_REDIS,0,COMMANDS,NULL,0}
};
static const tw_db_policy policy={{256,24,64,4,3,16},grants,3};
static const tw_db_capacity capacity={2,0,0,4,128,32768};
static const uint8_t cache[]={5,0,0,0,'c','a','c','h','e'};
static const uint8_t readonly[]={8,0,0,0,'r','e','a','d','o','n','l','y'};
static const uint8_t bad_auth[]={8,0,0,0,'b','a','d','.','a','u','t','h'};
static const uint8_t key_bytes[]={0,'a',':',0xff,'b'};
static const uint8_t hash_bytes[]={0,'h',':',0xff,'b'};
static const uint8_t field_bytes[]={0,'f',0xff};
static const uint8_t binary_bytes[]={0,0xff,'a',0};
static const tw_db_bytes key={key_bytes,sizeof key_bytes},hash={hash_bytes,sizeof hash_bytes},
    field={field_bytes,sizeof field_bytes},binary={binary_bytes,sizeof binary_bytes},empty={NULL,0};
static const uint8_t nil_reply[]={TW_DB_NULL,0,0,0,0};
static const uint8_t empty_reply[]={TW_DB_BLOB,0,0,0,0};
static const uint8_t binary_reply[]={TW_DB_BLOB,4,0,0,0,0,0xff,'a',0};
static const uint8_t ok_reply[]={TW_DB_TEXT,2,0,0,0,'O','K'};
static const uint8_t zero_reply[]={TW_DB_I64,8,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t one_reply[]={TW_DB_I64,8,0,0,0,1,0,0,0,0,0,0,0};

typedef struct fixture {
    tw_db_redis provider;
    tw_db_worker worker;
    tw_db_bridge bridge;
    turbowasm_module module;
    turbowasm_linker linker;
    turbowasm_instance instance;
    wake_signal wake;
    tw_db_redis_alias aliases[3];
    tw_db_redis_config config;
    unsigned starts;
} fixture;

static const char *required(const char *name) {
    const char *value=getenv(name);
    assert(value&&*value);
    return value;
}

static tw_db_worker_step step(void *context,const tw_db_worker_call *call,
    uint8_t *bytes,size_t cap) {
    fixture *f=context;
    if(call->phase==TW_DB_WORKER_START)++f->starts;
    return tw_db_redis_step(&f->provider,call,bytes,cap);
}

static void init(fixture *f,const char *instance_name) {
    const char *port=required("TW_REDIS_PORT");
    char *end=NULL;
    unsigned long n=strtoul(port,&end,10);
    assert(end!=port&&!*end&&n>0&&n<=UINT16_MAX);
    for(size_t i=0;i<3u;++i)
        f->aliases[i]=(tw_db_redis_alias){(uint16_t)n,required("TW_REDIS_USER"),
            required("TW_REDIS_PASSWORD")};
    f->aliases[2].password="wrong-ci-password";
    static const uint8_t tenant[]="ci:tenant",app[]="wasm:" ENGINE;
    f->config=(tw_db_redis_config){
        .aliases=f->aliases,.alias_count=3,
        .tenant={tenant,sizeof tenant-1u},.application={app,sizeof app-1u},
        .instance={(const uint8_t *)instance_name,strlen(instance_name)},
        .connections=2,.host_bytes=16384,.max_key_bytes=256,
        .max_command_bytes=1024,.max_reply_bytes=512,.max_buffer_bytes=1024,
        .receive_chunk_bytes=128,.drain_timeout_ns=UINT64_C(3000000000)};
    tw_db_redis_config invalid=f->config;
    invalid.max_key_bytes=1;
    assert(tw_db_redis_init(&f->provider,&policy,&invalid)==TW_DB_LIMIT&&!f->provider.impl);
    assert(tw_db_redis_init(&f->provider,&policy,&f->config)==TW_DB_OK);
    const tw_db_worker_config wc={4,128,16384,UINT64_C(10000000000),step,f};
    tw_db_dispatch dispatch={0};
    assert(tw_db_worker_init(&f->worker,&f->bridge,&wc,&dispatch)==TW_DB_OK);
    assert(tw_db_bridge_init(&f->bridge,&policy,&capacity,&dispatch)==TW_DB_OK);
    assert(turbowasm_module_load_borrowed(&f->module,database_bridge_bytes,
        sizeof database_bridge_bytes)==TURBOWASM_OK);
    assert(turbowasm_linker_init(&f->linker)==TURBOWASM_OK);
    assert(tw_db_bridge_define(&f->bridge,&f->linker)==TURBOWASM_OK);
    assert(turbowasm_instance_create_linked(&f->instance,&f->module,&f->linker)==TURBOWASM_OK);
#ifdef TW_DB_TEST_MIR
    turbowasm_jit_backend jit={0};
    assert(turbowasm_mir_backend_create(&jit)==TURBOWASM_OK);
    assert(turbowasm_jit_instance_attach_backend(f->instance.impl,&jit,1)==TURBOWASM_OK);
#endif
    assert(tw_db_bridge_bind(&f->bridge,&f->instance)==TW_DB_OK);
    sync_mutex_init(&f->wake.mutex);sync_cond_init(&f->wake.cond);
}

static uint64_t issue(fixture *f,tw_db_opcode code,uint64_t owner,const uint8_t *bytes,size_t size) {
    uint64_t op=submit(&f->instance,code,owner,bytes,size,TW_DB_OK);
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,op);
    return op;
}

static uint64_t open_alias(fixture *f,const uint8_t *name,size_t size) {
    uint64_t op=issue(f,TW_DB_OPEN_REDIS,0,name,size);
    receipt(&f->instance,op,TW_DB_SUCCESS,0);
    return take(&f->instance,op);
}

static size_t request(uint8_t *bytes,size_t cap,uint32_t cmd,const tw_db_bytes *args,uint32_t argc) {
    tw_db_writer w={bytes,cap,0};
    assert(tw_db_write_u32(&w,cmd)&&tw_db_write_u32(&w,argc));
    for(uint32_t i=0;i<argc;++i)assert(tw_db_write_bytes(&w,args[i]));
    return w.size;
}

static void command(fixture *f,uint64_t handle,uint32_t cmd,
    const tw_db_bytes *args,uint32_t argc,const uint8_t *expected,size_t size) {
    uint8_t bytes[256];size_t n=request(bytes,sizeof bytes,cmd,args,argc);
    uint64_t op=issue(f,TW_DB_REDIS_COMMAND,handle,bytes,n);
    if(expected)check_bytes(&f->instance,op,expected,size);
    else receipt(&f->instance,op,TW_DB_FAILED_NO_EFFECT,0);
    single(&f->instance,DROP,op,TW_DB_OK);
}

static void close_ok(fixture *f,uint64_t handle) {
    finish_ok(&f->bridge,&f->worker,&f->wake,&f->instance,handle,TW_DB_CLOSE);
}

static void destroy(fixture *f) {
#ifdef TW_DB_TEST_MIR
    turbowasm_instance_impl *p=f->instance.impl;
    assert(p->jit_functions[SUBMIT].state==TURBOWASM_JIT_COMPILED);
    assert(p->jit_functions[AWAIT].state==TURBOWASM_JIT_COMPILED);
    assert(p->jit_functions[READ].state==TURBOWASM_JIT_COMPILED);
#endif
    tw_db_bridge_stop(&f->bridge);
    turbowasm_instance_destroy(&f->instance);
    turbowasm_linker_destroy(&f->linker);
    turbowasm_module_destroy(&f->module);
    assert(tw_db_bridge_detach(&f->bridge)==TW_DB_OK);
    tw_db_shutdown_action action;
    /* Drain the final admitted logical handle through the real close path. */
    assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&
        action.kind==TW_DB_SHUTDOWN_DISPATCH&&action.work.native_kind==TW_DB_REDIS);
    assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&action.kind==TW_DB_SHUTDOWN_WAIT);
    deliver(&f->worker,&f->wake);
    assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&
        action.kind==TW_DB_SHUTDOWN_RETIRED&&action.receipt.outcome==TW_DB_SUCCESS);
    assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&action.kind==TW_DB_SHUTDOWN_DONE);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    cflow_waitable wait=tw_db_worker_waitable(&f->worker);cflow_waitable_cancel(&wait);
    assert(tw_db_worker_destroy(&f->worker)==TW_DB_OK);
    assert(tw_db_bridge_destroy(&f->bridge)==TW_DB_OK);
    assert(tw_db_redis_destroy(&f->provider)==TW_DB_OK);
    sync_cond_destroy(&f->wake.cond);sync_mutex_destroy(&f->wake.mutex);
}

int main(void) {
    fixture a={0},b={0};
    init(&a,"instance-a");init(&b,"instance-b");
    uint64_t op=issue(&a,TW_DB_OPEN_REDIS,0,bad_auth,sizeof bad_auth);
    receipt(&a.instance,op,TW_DB_FAILED_NO_EFFECT,0);
    single(&a.instance,DROP,op,TW_DB_OK);

    uint64_t first=open_alias(&a,cache,sizeof cache);
    uint64_t other=open_alias(&a,cache,sizeof cache);
    assert(first!=other);
    assert(submit(&a.instance,TW_DB_OPEN_REDIS,0,cache,sizeof cache,TW_DB_LIMIT)==0);
    uint64_t isolated=open_alias(&b,cache,sizeof cache);
    command(&a,first,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply);
    const tw_db_bytes set_args[]={key,binary};
    command(&a,first,TW_DB_SET,set_args,2,ok_reply,sizeof ok_reply);
    command(&a,other,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    command(&b,isolated,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply);
    command(&a,other,TW_DB_EXISTS,&key,1,one_reply,sizeof one_reply);
    const tw_db_bytes empty_args[]={key,empty};
    command(&a,first,TW_DB_SET,empty_args,2,ok_reply,sizeof ok_reply);
    command(&a,other,TW_DB_GET,&key,1,empty_reply,sizeof empty_reply);
    command(&a,first,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    command(&a,other,TW_DB_EXISTS,&key,1,zero_reply,sizeof zero_reply);
    command(&a,other,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply);

    const tw_db_bytes hget[]={hash,field},hset[]={hash,field,binary},hempty[]={hash,field,empty};
    command(&a,first,TW_DB_HGET,hget,2,nil_reply,sizeof nil_reply);
    command(&a,first,TW_DB_HSET,hset,3,one_reply,sizeof one_reply);
    command(&a,other,TW_DB_HGET,hget,2,binary_reply,sizeof binary_reply);
    command(&a,first,TW_DB_GET,&hash,1,NULL,0); /* authoritative WRONGTYPE */
    command(&a,first,TW_DB_HSET,hempty,3,zero_reply,sizeof zero_reply);
    command(&a,other,TW_DB_HGET,hget,2,empty_reply,sizeof empty_reply);
    command(&b,isolated,TW_DB_HGET,hget,2,nil_reply,sizeof nil_reply);

    close_ok(&a,other);
    uint64_t ro=open_alias(&a,readonly,sizeof readonly);
    uint8_t bytes[256];size_t n=request(bytes,sizeof bytes,TW_DB_SET,set_args,2);
    unsigned before=a.starts;
    assert(submit(&a.instance,TW_DB_REDIS_COMMAND,ro,bytes,n,TW_DB_DENIED)==0);
    n=request(bytes,sizeof bytes,99,&key,1);
    assert(submit(&a.instance,TW_DB_REDIS_COMMAND,first,bytes,n,TW_DB_UNSUPPORTED)==0);
    assert(a.starts==before);
    command(&a,first,TW_DB_SET,set_args,2,ok_reply,sizeof ok_reply);
    command(&a,ro,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply); /* different alias */
    close_ok(&a,ro);
    assert(submit(&a.instance,TW_DB_CLOSE,ro,NULL,0,TW_DB_INVALID_HANDLE)==0);
    other=open_alias(&a,cache,sizeof cache);
    command(&a,other,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    close_ok(&a,other);
    command(&a,first,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    command(&a,first,TW_DB_DEL,&hash,1,one_reply,sizeof one_reply);
    destroy(&a);destroy(&b);
    fprintf(stderr,"Redis " ENGINE ": binary/nil/empty, six commands, wrong type, namespace isolation, ACL denial, capacity and drain passed\n");
    return 0;
}
