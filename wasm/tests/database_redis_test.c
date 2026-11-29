#include "database_native.h"
#include "database_guest_test.h"
#ifdef TW_DB_TEST_COMPONENT
#include "fixtures/database_component_redis.h"
#endif
#include <orm.h>
#include <orm_runtime.h>
#include "database_fault_test.h"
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
static const uint32_t sql_masks[]={TW_DB_MASK(TW_DB_I64),TW_DB_MASK(TW_DB_BLOB)};
static const tw_db_template sql_templates[]={
    {"item.put",TW_DB_MASK(TW_DB_EXECUTE),sql_masks,2},
    {"item.get",TW_DB_MASK(TW_DB_QUERY),sql_masks,1}
};
static const uint32_t wait_masks[]={TW_DB_MASK(TW_DB_I64),TW_DB_MASK(TW_DB_I64)};
static const tw_db_template mysql_templates[]={
    {"item.get",TW_DB_MASK(TW_DB_QUERY),sql_masks,1},
    {"item.wait",TW_DB_MASK(TW_DB_QUERY),wait_masks,2},
    {"item.watch",TW_DB_MASK(TW_DB_QUERY),sql_masks,1}
};
static const tw_db_alias grants[]={
    {"cache",TW_DB_REDIS,0,COMMANDS,NULL,0},
    {"readonly",TW_DB_REDIS,0,TW_DB_MASK(TW_DB_GET),NULL,0},
    {"bad.auth",TW_DB_REDIS,0,COMMANDS,NULL,0},
    {"fault",TW_DB_REDIS,0,COMMANDS,NULL,0},
    {"local",TW_DB_SQL,TW_DB_MASK(TW_DB_ISOLATION_DEFAULT),0,sql_templates,2},
    {"mysql",TW_DB_SQL,0,0,mysql_templates,3}
};
static const tw_db_policy policy={{256,24,64,4,3,16},grants,6};
static const tw_db_capacity capacity={2,1,1,4,128,32768};
static const tw_db_capacity triple_capacity={4,1,3,4,128,32768};
static const tw_db_alias restricted_grants[]={
    {"cache",TW_DB_REDIS,0,TW_DB_MASK(TW_DB_GET)|TW_DB_MASK(TW_DB_SET)|
        TW_DB_MASK(TW_DB_DEL)|TW_DB_MASK(TW_DB_HGET),NULL,0}
};
static const tw_db_policy restricted_policy={{256,24,64,4,3,16},restricted_grants,1};
static const tw_db_capacity restricted_capacity={1,0,0,2,128,16384};
typedef enum fixture_profile { MIXED, TRIPLE, RESTRICTED } fixture_profile;
static const uint8_t cache[]={5,0,0,0,'c','a','c','h','e'};
static const uint8_t readonly[]={8,0,0,0,'r','e','a','d','o','n','l','y'};
static const uint8_t bad_auth[]={8,0,0,0,'b','a','d','.','a','u','t','h'};
static const uint8_t fault_alias[]={5,0,0,0,'f','a','u','l','t'};
static const uint8_t local_alias[]={5,0,0,0,'l','o','c','a','l'};
static const uint8_t mysql_alias[]={5,0,0,0,'m','y','s','q','l'};
static const uint8_t mysql_wait[]={9,0,0,0,'i','t','e','m','.','w','a','i','t',2,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0,
    TW_DB_I64,8,0,0,0,20,0,0,0,0,0,0,0};
static const uint8_t mysql_watch[]={10,0,0,0,'i','t','e','m','.','w','a','t','c','h',1,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0};
static const uint8_t eof_page[]={0,0,0,0,1,0,0,0};
static const uint8_t sql_put[]={8,0,0,0,'i','t','e','m','.','p','u','t',2,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0,TW_DB_BLOB,4,0,0,0,0,0xff,'a',0};
static const uint8_t sql_get[]={8,0,0,0,'i','t','e','m','.','g','e','t',1,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0};
static const uint8_t isolation[]={0,0,0,0},one_row[]={1,0,0,0};
static const uint8_t affected[]={1,0,0,0,0,0,0,0};
static const uint8_t sql_metadata[]={1,0,0,0,1,0,0,0,1,0,0,0,0,0,0,0,
    7,0,0,0,'p','a','y','l','o','a','d'};
static const uint8_t sql_empty_metadata[]={1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t sql_page[]={1,0,0,0,1,0,0,0,1,0,0,0,
    TW_DB_BLOB,4,0,0,0,0,0xff,'a',0};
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
    tw_db_native provider;
    tw_db_worker worker;
    tw_db_bridge bridge;
    turbowasm_module module;
    turbowasm_linker linker;
    turbowasm_instance instance;
    wake_signal wake;
    tw_db_redis_alias aliases[4];
    const tw_db_redis_alias *redis_bindings[6];
    tw_db_redis_config config;
    tw_db_orm_alias sql_alias;
    const tw_db_orm_alias *sql_bindings[6];
    tw_db_orm_config sql_config;
    char mysql_driver[4096];
    tw_db_orm_alias mysql;
    const tw_db_orm_alias *mysql_bindings[6];
    tw_db_orm_config mysql_config;
    tw_db_native_config composition;
    unsigned starts;
    unsigned cancel_notifications;
    uint64_t last_dispatch;
    bool hold_next;
    tw_db_work held_work;
    uint8_t shared_module[sizeof database_bridge_bytes];
    tw_db_dispatch worker_dispatch;
    uint64_t last_deadline,last_finished;
    bool last_interrupted,last_mysql_interrupted;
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
    tw_db_worker_step out=tw_db_native_step(&f->provider,call,bytes,cap);
    if(call->work.request.opcode==TW_DB_REDIS_COMMAND&&out.kind==TW_DB_WORKER_DONE) {
        f->last_deadline=call->deadline_ns;
        f->last_finished=hrtime();
        f->last_interrupted=call->interrupted(call->interrupt_context);
    }
    if(call->work.request.opcode==TW_DB_QUERY&&call->work.request.alias_index==5u&&
        out.kind==TW_DB_WORKER_DONE)
        f->last_mysql_interrupted=call->interrupted(call->interrupt_context);
    return out;
}

/* Observe the actual bridge-to-worker cancellation notification. The
   wrapper is test-only: delegate the same work and cancellation unchanged. */
static void dispatch_start(void *context,tw_db_bridge *bridge,const tw_db_work *work) {
    fixture *f=context;
    f->last_dispatch=work->operation;
    if(f->hold_next) {
        /* Test-only barrier before the real native owner consumes work. */
        assert(!f->held_work.operation&&work->request.opcode==TW_DB_REDIS_COMMAND);
        f->hold_next=false;f->held_work=*work;
        return;
    }
    f->worker_dispatch.start(f->worker_dispatch.context,bridge,work);
}

static void dispatch_cancel(void *context,tw_db_bridge *bridge,uint64_t operation) {
    fixture *f=context;
    ++f->cancel_notifications;
    f->worker_dispatch.cancel(f->worker_dispatch.context,bridge,operation);
}

static void init(fixture *f,const char *instance_name,const char *driver,const char *filename,
    fixture_profile profile) {
    const bool restricted=profile==RESTRICTED;
    const tw_db_policy *granted=restricted?&restricted_policy:&policy;
    const tw_db_capacity *limits=restricted?&restricted_capacity:
        profile==TRIPLE?&triple_capacity:&capacity;
    const char *port=required("TW_REDIS_PORT");
    char *end=NULL;
    unsigned long n=strtoul(port,&end,10);
    assert(end!=port&&!*end&&n>0&&n<=UINT16_MAX);
    const size_t redis_aliases=restricted?1u:4u;
    for(size_t i=0;i<redis_aliases;++i) {
        f->aliases[i]=(tw_db_redis_alias){(uint16_t)n,required("TW_REDIS_USER"),
            required("TW_REDIS_PASSWORD")};
        f->redis_bindings[i]=&f->aliases[i];
    }
    if(!restricted) {
        f->aliases[2].password="wrong-ci-password";
        const char *fault_port=required("TW_REDIS_FAULT_PORT");
        unsigned long relay=strtoul(fault_port,&end,10);
        assert(end!=fault_port&&!*end&&relay>0&&relay<=UINT16_MAX&&relay!=n);
        f->aliases[3].port=(uint16_t)relay;
    }
    static const uint8_t tenant[]="ci:tenant",app[]="wasm:" ENGINE;
    f->config=(tw_db_redis_config){
        .aliases=f->redis_bindings,.alias_count=granted->alias_count,
        .tenant={tenant,sizeof tenant-1u},.application={app,sizeof app-1u},
        .instance={(const uint8_t *)instance_name,strlen(instance_name)},
        .connections=restricted?1u:2u,.host_bytes=16384,.max_key_bytes=256,
        .max_command_bytes=1024,.max_reply_bytes=512,.max_buffer_bytes=1024,
        .receive_chunk_bytes=128,.drain_timeout_ns=UINT64_C(3000000000)};
    f->composition=(tw_db_native_config){.redis=&f->config,.host_bytes=1024};
    if(!restricted) {
        static const char *const sql_statements[]={
            "INSERT INTO items(id,payload) VALUES(?1,?2)",
            "SELECT payload FROM items WHERE id=?1"
        };
        f->sql_alias=(tw_db_orm_alias){.statements=sql_statements,.statement_count=2,
            .source.filename=filename};
        f->sql_bindings[4]=&f->sql_alias;
        f->sql_config=(tw_db_orm_config){TW_DB_ORM_SQLITE,driver,f->sql_bindings,6,1,1,1,
            16384,1000,8,4096,4096,65536};
        /* Reuse the actual MySQL fixture's persisted row and restricted TLS
           reader. No additional server privilege or mutable SQL text. The
           backend is configured for every instance, but loaded only on OPEN. */
        int path_length=snprintf(f->mysql_driver,sizeof f->mysql_driver,
            "%s/lib/turbodb/drivers/turbodb_driver_mysql.so",required("TURBODB_ROOT"));
        assert(path_length>0&&(size_t)path_length<sizeof f->mysql_driver);
        const char *mysql_port=required("TW_MYSQL_PORT");
        unsigned long mp=strtoul(mysql_port,&end,10);
        assert(end!=mysql_port&&!*end&&mp>0&&mp<=UINT16_MAX);
        const tw_db_mysql_settings reader={required("TW_MYSQL_HOST"),
            required("TW_MYSQL_READ_USER"),required("TW_MYSQL_READ_PASSWORD"),
            required("TW_MYSQL_DATABASE"),required("TW_MYSQL_CA_FILE"),
            required("TW_MYSQL_SERVER_NAME"),(uint16_t)mp};
        static const char *const mysql_statements[]={
            "SELECT payload FROM items_" ENGINE " WHERE id=?1",
            "SELECT payload FROM items_" ENGINE " AS items_" ENGINE "_m5b_wait "
                "WHERE id=?1 AND SLEEP(?2)=0",
            "SELECT payload FROM items_" ENGINE " WHERE id=?1 AND EXISTS ("
                "SELECT 1 FROM information_schema.PROCESSLIST WHERE ID<>CONNECTION_ID() "
                "AND STATE='User sleep' AND INFO LIKE '%items_" ENGINE "_m5b_wait%')"
        };
        f->mysql=(tw_db_orm_alias){.read_only=true,.statements=mysql_statements,
            .statement_count=3,.source.mysql=reader};
        f->mysql_bindings[5]=&f->mysql;
        f->mysql_config=(tw_db_orm_config){TW_DB_ORM_MYSQL,f->mysql_driver,f->mysql_bindings,
            6,2,2,0,16384,4000,8,4096,4096,65536};
        f->composition=(tw_db_native_config){.sqlite=&f->sql_config,.mysql=&f->mysql_config,
            .redis=&f->config,.host_bytes=1024};
        /* Missing and multiply bound aliases are configuration errors, never
           alternate native routes. No backend work has started here. */
        f->sql_bindings[4]=NULL;
        assert(tw_db_native_init(&f->provider,granted,&f->composition)==TW_DB_INVALID_REQUEST&&!f->provider.impl);
        f->sql_bindings[4]=&f->sql_alias;
        f->sql_bindings[0]=&f->sql_alias;
        assert(tw_db_native_init(&f->provider,granted,&f->composition)==TW_DB_INVALID_REQUEST&&!f->provider.impl);
        f->sql_bindings[0]=NULL;
    }
    tw_db_redis_config invalid=f->config;
    invalid.max_key_bytes=1;
    tw_db_native_config invalid_composition=f->composition;invalid_composition.redis=&invalid;
    assert(tw_db_native_init(&f->provider,granted,&invalid_composition)==TW_DB_LIMIT&&!f->provider.impl);
    assert(tw_db_native_init(&f->provider,granted,&f->composition)==TW_DB_OK);
    /* Keep the five-second expiry fixture; the triple composition allows
       bounded drain of two independent transports. */
    const tw_db_worker_config wc={limits->operations,128,16384,
        profile==TRIPLE?UINT64_C(12000000000):UINT64_C(5000000000),step,f};
    assert(tw_db_worker_init(&f->worker,&f->bridge,&wc,&f->worker_dispatch)==TW_DB_OK);
    const tw_db_dispatch dispatch={f,dispatch_start,dispatch_cancel};
    assert(tw_db_bridge_init(&f->bridge,granted,limits,&dispatch)==TW_DB_OK);
    const uint8_t *module_bytes=database_bridge_bytes;
    if(restricted) {
        memcpy(f->shared_module,database_bridge_bytes,sizeof f->shared_module);
        assert(f->shared_module[TW_DATABASE_BRIDGE_MEMORY_FLAGS_OFFSET]==1u);
        f->shared_module[TW_DATABASE_BRIDGE_MEMORY_FLAGS_OFFSET]=3u;
        module_bytes=f->shared_module;
    }
    assert(turbowasm_module_load_borrowed(&f->module,module_bytes,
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

/* Actual native SET after guest growth and mutation, before native entry. */
static void snapshot_set(fixture *f,uint64_t handle,tw_db_bytes value,
    const uint8_t *expected,size_t expected_size) {
    const tw_db_bytes args[]={key,value};
    uint8_t bytes[256];size_t n=request(bytes,sizeof bytes,TW_DB_SET,args,2);
    unsigned before=f->starts;
    assert(!f->held_work.operation&&!f->hold_next);
    f->hold_next=true;
    uint64_t op=submit(&f->instance,TW_DB_REDIS_COMMAND,handle,bytes,n,TW_DB_OK);
    assert(!f->hold_next&&f->held_work.operation==op&&f->starts==before);
    turbowasm_value page=i32(1),previous;
    call(&f->instance,GROW,&page,1,&previous,1);
    assert(previous.as.i32==1);
    for(size_t j=0;j<n;++j) {
        turbowasm_value a[]={i32(8192+(uint32_t)j),i32(0xff)};
        call(&f->instance,PUT,a,2,NULL,0);
    }
    assert(submit(&f->instance,TW_DB_CLOSE,handle,NULL,0,TW_DB_BUSY)==0);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING&&f->starts==before);
    f->worker_dispatch.start(f->worker_dispatch.context,&f->bridge,&f->held_work);
    f->held_work=(tw_db_work){0};
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,op);
    check_bytes(&f->instance,op,ok_reply,sizeof ok_reply);
    assert(f->starts==before+1u);
    single(&f->instance,DROP,op,TW_DB_OK);

    n=request(bytes,sizeof bytes,TW_DB_GET,&key,1);
    op=issue(f,TW_DB_REDIS_COMMAND,handle,bytes,n);
    check_bytes(&f->instance,op,expected,expected_size);
    turbowasm_value out[2],read[]={i64(op),i64(0),i64(65536),i64(expected_size)};
    call(&f->instance,READ,read,4,out,2);
    assert(out[0].as.i32==TW_DB_OK&&(uint64_t)out[1].as.i64==expected_size);
    for(size_t j=0;j<expected_size;++j) {
        turbowasm_value a=i32(65536u+(uint32_t)j),v;
        call(&f->instance,GET,&a,1,&v,1);assert(v.as.i32==expected[j]);
    }
    /* A crossing-end protected copy must not modify even the final byte. */
    turbowasm_value marker[]={i32(131071),i32(0x5a)};
    call(&f->instance,PUT,marker,2,NULL,0);
    read[2]=i64(131071);
    size_t count=0;turbowasm_trap trap=TURBOWASM_TRAP_NONE;
    assert(turbowasm_instance_invoke(&f->instance,READ,read,4,out,2,&count,&trap)==TURBOWASM_TRAPPED);
    assert(trap==TURBOWASM_TRAP_MEMORY_OUT_OF_BOUNDS);
    turbowasm_value addr=i32(131071),last;
    call(&f->instance,GET,&addr,1,&last,1);assert(last.as.i32==0x5a);
    check_bytes(&f->instance,op,expected,expected_size);
    single(&f->instance,DROP,op,TW_DB_OK);
    fprintf(stderr,"Memory " ENGINE ": actual SET snapshot survives grow/overwrite; protected result copy and OOB trap verified\n");
}

static void close_ok(fixture *f,uint64_t handle) {
    finish_ok(&f->bridge,&f->worker,&f->wake,&f->instance,handle,TW_DB_CLOSE);
}

/* One native cleanup dispatch for a terminal but untaken resource. Use
   the real bridge and worker; inject only a stale host completion identity
   before delivery, never a fabricated successful native close. */
static void discard_resource(fixture *f,uint64_t operation) {
    const unsigned before=f->starts,cancels=f->cancel_notifications;
    /* The manager allocates resource token immediately after its creating
       operation token; a guessed HELD token must not be guest-addressable. */
    assert(submit(&f->instance,TW_DB_CLOSE,operation+1u,NULL,0,TW_DB_INVALID_HANDLE)==0);
    single(&f->instance,DROP,operation,TW_DB_PENDING);
    const uint64_t cleanup=f->last_dispatch;
    assert(cleanup&&cleanup!=operation);
    assert(tw_db_bridge_complete(&f->bridge,operation,TW_DB_SUCCESS,1,NULL,0)==TW_DB_INVALID_HANDLE);
    single(&f->instance,DROP,operation,TW_DB_PENDING);
    single(&f->instance,CANCEL,operation,TW_DB_WRONG_STATE);
    turbowasm_value a=i64(operation),r[2];
    call(&f->instance,TAKE,&a,1,r,2);
    assert(r[0].as.i32==TW_DB_PENDING&&!r[1].as.i64);
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,operation);
    receipt(&f->instance,operation,TW_DB_SUCCESS,0);
    assert(f->starts==before+1u&&f->cancel_notifications==cancels);
    assert(tw_db_bridge_complete(&f->bridge,cleanup,TW_DB_SUCCESS,0,NULL,0)==TW_DB_WRONG_STATE);
    call(&f->instance,TAKE,&a,1,r,2);
    assert(r[0].as.i32==TW_DB_WRONG_STATE&&!r[1].as.i64);
    single(&f->instance,DROP,operation,TW_DB_OK);
    assert(tw_db_bridge_complete(&f->bridge,cleanup,TW_DB_SUCCESS,0,NULL,0)==TW_DB_INVALID_HANDLE);
    assert(submit(&f->instance,TW_DB_CLOSE,operation+1u,NULL,0,TW_DB_INVALID_HANDLE)==0);
}

/* Count only the one trusted SET frame expected at the loss gate.
 * This is an independent byte-count oracle for the documented namespace
 * and RESP framing, not a second command encoder or parser. */
static uint32_t expected_set_bytes(const fixture *f) {
    size_t key_size=6u*4u+8u+f->config.tenant.size+f->config.application.size+
        f->config.instance.size+sizeof("fault")-1u+key.size;
    int prefix=snprintf(NULL,0,"*3\r\n$3\r\nSET\r\n$%zu\r\n",key_size);
    int suffix=snprintf(NULL,0,"$%zu\r\n",binary.size);
    assert(prefix>0&&suffix>0);
    size_t total=(size_t)prefix+key_size+2u+(size_t)suffix+binary.size+2u;
    assert(total<=f->config.max_command_bytes&&total<=UINT32_MAX);
    return (uint32_t)total;
}

typedef struct pending_fault {
    uint64_t handle,operation;
    uint64_t submitted;
    unsigned starts;
} pending_fault;

typedef enum fault_end { FAULT_CANCEL, FAULT_DISCONNECT, FAULT_DEADLINE } fault_end;

static pending_fault arm_fault(fixture *f,uint64_t fault,bool committed) {
    const char *control=required("TW_REDIS_FAULT_CONTROL");
    command(f,fault,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply);
    const tw_db_bytes set_args[]={key,binary};
    uint8_t bytes[256];size_t n=request(bytes,sizeof bytes,TW_DB_SET,set_args,2);
    relay_control(control,committed?'A':'B',expected_set_bytes(f));
    const uint64_t submitted=hrtime();
    const uint64_t op=submit(&f->instance,TW_DB_REDIS_COMMAND,fault,bytes,n,TW_DB_OK);
    assert(op);
    /* Reply gate observes a real server response; request gate observes
       the entire withheld command and zero bytes forwarded. Native work
       is outstanding; there is no mock provider or artificial DB barrier. */
    relay_control(control,'W',0);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    assert(submit(&f->instance,TW_DB_REDIS_COMMAND,fault,bytes,n,TW_DB_BUSY)==0);
    assert(submit(&f->instance,TW_DB_CLOSE,fault,NULL,0,TW_DB_BUSY)==0);
    assert(submit(&f->instance,TW_DB_OPEN_REDIS,0,cache,sizeof cache,TW_DB_LIMIT)==0);

    /* Sample provider start count only after the independent receipt. */
    return (pending_fault){fault,op,submitted,0};
}

static void running(fixture *f,uint64_t operation) {
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    turbowasm_value a=i64(operation),state[2];
    call(&f->instance,POLL,&a,1,state,2);
    assert(state[0].as.i32==TW_DB_OK&&state[1].as.i32==TW_DB_RUNNING);
}

static void fault_still_running(fixture *f,pending_fault *pending) {
    running(f,pending->operation);
    pending->starts=f->starts;
}

/* Return the explicitly reopened handle, with the real effect verified. */
static uint64_t finish_fault(fixture *f,pending_fault pending,fault_end end) {
    const bool committed=end!=FAULT_DISCONNECT;
    const char *control=required("TW_REDIS_FAULT_CONTROL");
    const uint64_t fault=pending.handle,op=pending.operation;
    const tw_db_bytes set_args[]={key,binary};
    uint8_t bytes[256];size_t n=request(bytes,sizeof bytes,TW_DB_SET,set_args,2);
    if(end==FAULT_CANCEL) {
        /* Cancel only after real reply loss is proved. Repeated guest
           cancellation must never replay or publish a second receipt. */
        single(&f->instance,CANCEL,op,TW_DB_OK);
        single(&f->instance,CANCEL,op,TW_DB_OK);
    } else if(end==FAULT_DISCONNECT) {
        /* Lose the request, then force actual transport EOF. Although
           the oracle knows no server effect, the client cannot prove it. */
        relay_control(control,'D',0);
    }
    /* Deadline case: no cancel, disconnect or synthetic wake. The real
       worker monotonic deadline must interrupt the retained native WAIT. */
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,op);
    receipt(&f->instance,op,TW_DB_OUTCOME_UNKNOWN,0);
    if(end==FAULT_DEADLINE) {
        assert(f->last_interrupted&&f->last_finished>=f->last_deadline);
        assert(f->last_deadline>=pending.submitted+UINT64_C(5000000000));
        assert(f->last_finished-pending.submitted<UINT64_C(9000000000));
        fprintf(stderr,"Redis " ENGINE " deadline: elapsed=%" PRIu64 " ns, actual monotonic expiry and drain\n",
            f->last_finished-pending.submitted);
    }
    single(&f->instance,DROP,op,TW_DB_OK);
    assert(f->starts==pending.starts&&tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    assert(submit(&f->instance,TW_DB_REDIS_COMMAND,fault,bytes,n,TW_DB_WRONG_STATE)==0);
    /* Native transport must already be retired before the guest receipt.
       Relay verifies one frame only and no reconnect before explicit CLOSE. */
    relay_control(control,'V',0);
    close_ok(f,fault);
    assert(submit(&f->instance,TW_DB_CLOSE,fault,NULL,0,TW_DB_INVALID_HANDLE)==0);
    uint64_t fresh=open_alias(f,fault_alias,sizeof fault_alias);
    assert(fresh!=fault);
    /* The actual independent fresh connection observes the effect, not
       the relay's guess. Neither case may rewrite the UNKNOWN receipt. */
    command(f,fresh,TW_DB_GET,&key,1,committed?binary_reply:nil_reply,
        committed?sizeof binary_reply:sizeof nil_reply);
    return fresh;
}

static void qualify_fault(fixture *f,uint64_t direct,fault_end end) {
    const bool committed=end!=FAULT_DISCONNECT;
    uint64_t fault=open_alias(f,fault_alias,sizeof fault_alias);
    pending_fault pending=arm_fault(f,fault,committed);
    /* Same database owner, separate pool and real server response. */
    command(f,direct,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    fault_still_running(f,&pending);
    uint64_t fresh=finish_fault(f,pending,end);
    if(committed)command(f,fresh,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    close_ok(f,fresh);
    command(f,direct,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    fprintf(stderr,"Redis " ENGINE " lost-SET %s: independent progress, UNKNOWN, native retirement and actual effect verified\n",
        end==FAULT_DEADLINE?"reply/deadline":committed?"reply/cancel":"request/disconnect");
}

/* Link an unbound peer to the first instance's actual capability. Tokens
   can coincide numerically between different managers; the trust boundary
   is the caller identity checked before lookup or guest-memory access. */
static void hostile_peer(fixture *f,turbowasm_instance *peer,uint64_t handle,uint64_t operation) {
    const unsigned before=f->starts,cancels=f->cancel_notifications;
    uint8_t bytes[256];size_t n=request(bytes,sizeof bytes,TW_DB_GET,&key,1);
    assert(submit(peer,TW_DB_REDIS_COMMAND,handle,bytes,n,TW_DB_DENIED)==0);
    assert(submit(peer,TW_DB_OPEN_REDIS,0,fault_alias,sizeof fault_alias,TW_DB_DENIED)==0);
    /* Invalid addresses on a foreign caller must be rejected before memory
       access, not converted into an out-of-bounds trap or a native effect. */
    turbowasm_value bad[]={i32(TW_DB_REDIS_COMMAND),i64(handle),i64(UINT64_MAX),i64(8)},r[3];
    call(peer,SUBMIT,bad,4,r,2);
    assert(r[0].as.i32==TW_DB_DENIED&&!r[1].as.i64);
    turbowasm_value a=i64(operation);
    call(peer,POLL,&a,1,r,2);assert(r[0].as.i32==TW_DB_DENIED&&!r[1].as.i32);
    call(peer,AWAIT,&a,1,r,2);assert(r[0].as.i32==TW_DB_DENIED&&!r[1].as.i32);
    call(peer,RECEIPT,&a,1,r,3);
    assert(r[0].as.i32==TW_DB_DENIED&&!r[1].as.i32&&!r[2].as.i64);
    turbowasm_value read[]={a,i64(0),i64(UINT64_MAX),i64(4)};
    call(peer,READ,read,4,r,2);assert(r[0].as.i32==TW_DB_DENIED&&!r[1].as.i64);
    call(peer,TAKE,&a,1,r,2);assert(r[0].as.i32==TW_DB_DENIED&&!r[1].as.i64);
    single(peer,CANCEL,operation,TW_DB_DENIED);single(peer,DROP,operation,TW_DB_DENIED);
    assert(f->starts==before&&f->cancel_notifications==cancels);
}

static void destroy(fixture *f,const pending_fault *pending,fixture *independent,uint64_t independent_handle) {
#ifdef TW_DB_TEST_MIR
    turbowasm_instance_impl *p=f->instance.impl;
    assert(p->jit_functions[SUBMIT].state==TURBOWASM_JIT_COMPILED);
    assert(p->jit_functions[AWAIT].state==TURBOWASM_JIT_COMPILED);
    assert(p->jit_functions[READ].state==TURBOWASM_JIT_COMPILED);
#endif
    if(pending) {
        /* The genuine SET is still waiting on native I/O. Park the bound
           guest execution; no result is yet in its completion mailbox. */
        turbowasm_execution execution={0},foreign={0};
        turbowasm_value arg=i64(pending->operation);
        assert(turbowasm_execution_create(&execution,&f->instance,AWAIT,&arg,1)==TURBOWASM_OK);
        assert(tw_db_bridge_resume(&f->bridge,&execution,NULL)==TURBOWASM_YIELDED);
        assert(turbowasm_execution_yield_reason_get(&execution)==TURBOWASM_YIELD_HOST_WAIT);
        turbowasm_host_wait wait={0};
        assert(turbowasm_execution_pending_host_wait(&execution,&wait));
        assert(tw_db_bridge_wake(&f->bridge,&execution)==TW_DB_PENDING);

        turbowasm_instance peer={0};
        assert(turbowasm_instance_create_linked(&peer,&f->module,&f->linker)==TURBOWASM_OK);
#ifdef TW_DB_TEST_MIR
        turbowasm_jit_backend jit={0};
        assert(turbowasm_mir_backend_create(&jit)==TURBOWASM_OK);
        assert(turbowasm_jit_instance_attach_backend(peer.impl,&jit,1)==TURBOWASM_OK);
#endif
        assert(tw_db_bridge_bind(&f->bridge,&peer)==TW_DB_WRONG_STATE);
        hostile_peer(f,&peer,pending->handle,pending->operation);
        assert(turbowasm_execution_create(&foreign,&peer,AWAIT,&arg,1)==TURBOWASM_OK);
        assert(tw_db_bridge_resume(&f->bridge,&foreign,NULL)==TURBOWASM_INVALID_ARGUMENT);
        assert(tw_db_bridge_wake(&f->bridge,&foreign)==TW_DB_WRONG_STATE);
        assert(tw_db_bridge_destroy_execution(&f->bridge,&foreign)==TW_DB_WRONG_STATE);
        turbowasm_execution_destroy(&foreign);
        turbowasm_instance_destroy(&peer);
        assert(tw_db_bridge_resume(&f->bridge,&execution,NULL)==TURBOWASM_YIELDED);

        /* A separately authorized guest keeps its own namespace and
           mailbox. Its real Redis operations must not affect this wait. */
        assert(independent&&independent_handle);
        const tw_db_bytes args[]={key,binary};
        command(independent,independent_handle,TW_DB_SET,args,2,ok_reply,sizeof ok_reply);
        command(independent,independent_handle,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
        assert(tw_db_bridge_wake(&f->bridge,&execution)==TW_DB_PENDING);

        /* Stop alone cannot detach or free a retained execution. Destroy
           unwinds the actual host callback with INTERRUPTED and requests
           exactly one native cancellation; no receipt is consumed here. */
        tw_db_bridge_stop(&f->bridge);
        assert(tw_db_bridge_detach(&f->bridge)==TW_DB_BUSY);
        assert(tw_db_bridge_destroy(&f->bridge)==TW_DB_BUSY);
        const unsigned cancels=f->cancel_notifications;
        assert(tw_db_bridge_destroy_execution(&f->bridge,&execution)==TW_DB_OK&&!execution.impl);
        assert(f->cancel_notifications==cancels+1u);
        assert(tw_db_bridge_wake(&f->bridge,&execution)==TW_DB_WRONG_STATE);
    } else {
        tw_db_bridge_stop(&f->bridge);
    }
    assert(submit(&f->instance,TW_DB_OPEN_REDIS,0,cache,sizeof cache,TW_DB_DENIED)==0);
    turbowasm_instance_destroy(&f->instance);
    turbowasm_linker_destroy(&f->linker);
    turbowasm_module_destroy(&f->module);
    assert(tw_db_bridge_detach(&f->bridge)==TW_DB_OK);
    tw_db_shutdown_action action;
    if(pending) {
        /* Execution destruction requested cancel, but the admitted SET
           retains native work until the original receipt is delivered.
           Shutdown must WAIT rather than issue a second cancellation. */
        assert(tw_db_bridge_destroy(&f->bridge)==TW_DB_BUSY);
        assert(tw_db_worker_destroy(&f->worker)==TW_DB_BUSY);
        const unsigned cancels=f->cancel_notifications;
        assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&
            action.kind==TW_DB_SHUTDOWN_WAIT);
        deliver(&f->worker,&f->wake);
        assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&
            action.kind==TW_DB_SHUTDOWN_RETIRED&&action.operation==pending->operation&&
            action.receipt.outcome==TW_DB_OUTCOME_UNKNOWN&&action.receipt.size==0);
        assert(f->starts==pending->starts&&f->last_interrupted&&
            f->last_finished<f->last_deadline&&f->cancel_notifications==cancels);
        relay_control(required("TW_REDIS_FAULT_CONTROL"),'V',0);
        assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
        fprintf(stderr,"Redis " ENGINE " shutdown: live WAIT cancelled and UNKNOWN retired before resource close\n");
    }
    /* SQL children must retire before their parents. Redis is an
       independent leaf; do not impose ordering on independent resources. */
    const unsigned handles=pending?4u:1u;
    unsigned redis_closed=0,sql_closed=0;
    const tw_db_kind sql_order[]={TW_DB_CURSOR,TW_DB_TRANSACTION,TW_DB_SQL};
    for(unsigned i=0;i<handles;++i) {
        assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&
            action.kind==TW_DB_SHUTDOWN_DISPATCH&&action.work.request.opcode==TW_DB_CLOSE);
        const tw_db_kind kind=action.work.native_kind;
        if(kind==TW_DB_REDIS) {
            assert(redis_closed==0u);
            ++redis_closed;
        } else {
            assert(pending&&sql_closed<sizeof sql_order/sizeof sql_order[0]&&
                kind==sql_order[sql_closed]);
            ++sql_closed;
        }
        assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&action.kind==TW_DB_SHUTDOWN_WAIT);
        deliver(&f->worker,&f->wake);
        assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&
            action.kind==TW_DB_SHUTDOWN_RETIRED&&action.receipt.outcome==TW_DB_SUCCESS);
    }
    assert(redis_closed==1u&&sql_closed==(pending?3u:0u));
    assert(tw_db_bridge_shutdown_step(&f->bridge,&action)==TW_DB_OK&&action.kind==TW_DB_SHUTDOWN_DONE);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    cflow_waitable wait=tw_db_worker_waitable(&f->worker);cflow_waitable_cancel(&wait);
    assert(tw_db_worker_destroy(&f->worker)==TW_DB_OK);
    assert(tw_db_bridge_destroy(&f->bridge)==TW_DB_OK);
    assert(tw_db_native_destroy(&f->provider)==TW_DB_OK);
    sync_cond_destroy(&f->wake.cond);sync_mutex_destroy(&f->wake.mutex);
}

static void mixed_storage(const char *driver,const char *filename,bool setup) {
    orm_error_t error;orm_error_init(&error);
    orm_runtime_config_t config;orm_runtime_config_init(&config);
    orm_runtime_t *rt=NULL;
    assert(orm_runtime_create(&config,&rt,&error)==ORM_STATUS_OK);
    orm_driver_load_config_t load={0};load.struct_size=(uint32_t)sizeof load;
    load.abi_version=ORM_RUNTIME_ABI_VERSION;load.module_path=orm_view(driver);
    load.expected_driver_id=orm_view("sqlite");
    assert(orm_runtime_load_driver(rt,&load,&error)==ORM_STATUS_OK);
    orm_config_t cfg;orm_config(&cfg);
    const orm_option_t options[]={{orm_view("filename"),orm_view(filename)},
        {orm_view("open_mode"),orm_view(setup?"read_write_create":"read_only")}};
    cfg.driver=orm_view("sqlite");cfg.options=options;cfg.option_count=2;
    orm_connection_t *db=NULL;
    assert(orm_runtime_connect(rt,&cfg,&db,&error)==ORM_STATUS_OK);
    orm_query_t *query=NULL;orm_result_t *result=NULL;
    assert(orm_raw(db,orm_view(setup?"CREATE TABLE items(id INTEGER PRIMARY KEY,payload BLOB NOT NULL)":
        "SELECT id,payload FROM items ORDER BY id"),&query,&error)==ORM_STATUS_OK);
    assert(orm_query_execute(query,&result,&error)==ORM_STATUS_OK);
    if(!setup) {
        uint64_t count=0;int64_t id=0;orm_blob_t blob={0};
        /* Original Core guest committed id 7; compiled C guest committed
           id 17. Neither guest's rolled-back rows may survive. */
        assert(orm_result_row_count(result,&count,&error)==ORM_STATUS_OK&&count==2u);
        const int64_t ids[]={7,17};
        for(uint64_t row=0;row<count;++row) {
            assert(orm_result_get_int64(result,row,0,&id,&error)==ORM_STATUS_OK&&id==ids[row]);
            assert(orm_result_get_blob(result,row,1,&blob,&error)==ORM_STATUS_OK&&
                blob.size==binary.size&&!memcmp(blob.data,binary.data,binary.size));
        }
    }
    orm_result_destroy(result);
    assert(orm_query_close(query,&error)==ORM_STATUS_OK);orm_query_release(query);
    assert(orm_connection_close(db,&error)==ORM_STATUS_OK);orm_connection_release(db);
    assert(orm_runtime_close(rt,&error)==ORM_STATUS_OK);orm_runtime_release(rt);
}

static uint64_t collect_cursor(fixture *f,uint64_t op,bool exists) {
    check_bytes(&f->instance,op,exists?sql_metadata:sql_empty_metadata,
        exists?sizeof sql_metadata:sizeof sql_empty_metadata);
    uint64_t cursor=take(&f->instance,op);
    if(exists) {
        op=issue(f,TW_DB_FETCH,cursor,one_row,sizeof one_row);
        check_bytes(&f->instance,op,sql_page,sizeof sql_page);
        single(&f->instance,DROP,op,TW_DB_OK);
    }
    return cursor;
}

static uint64_t mixed_cursor(fixture *f,uint64_t owner,uint8_t id,bool exists) {
    uint8_t req[sizeof sql_get];memcpy(req,sql_get,sizeof req);req[21]=id;
    return collect_cursor(f,issue(f,TW_DB_QUERY,owner,req,sizeof req),exists);
}

static void mixed_query(fixture *f,uint64_t owner,uint8_t id,bool exists) {
    close_ok(f,mixed_cursor(f,owner,id,exists));
}

static uint64_t mixed_open(fixture *f) {
    uint64_t op=issue(f,TW_DB_OPEN_SQL,0,local_alias,sizeof local_alias);
    receipt(&f->instance,op,TW_DB_SUCCESS,0);
    return take(&f->instance,op);
}

static uint64_t mixed_begin(fixture *f,uint64_t db) {
    uint64_t op=issue(f,TW_DB_BEGIN,db,isolation,sizeof isolation);
    receipt(&f->instance,op,TW_DB_SUCCESS,0);
    return take(&f->instance,op);
}

static void mixed_insert(fixture *f,uint64_t tx,uint8_t id) {
    uint8_t put[sizeof sql_put];memcpy(put,sql_put,sizeof put);put[21]=id;
    uint64_t op=issue(f,TW_DB_EXECUTE,tx,put,sizeof put);
    check_bytes(&f->instance,op,affected,sizeof affected);
    single(&f->instance,DROP,op,TW_DB_OK);
}

static pending_fault begin_mixed_shutdown(fixture *f) {
    uint64_t db=mixed_open(f);
    uint64_t tx=mixed_begin(f,db);
    mixed_insert(f,tx,9);
    uint64_t fault=open_alias(f,fault_alias,sizeof fault_alias);
    pending_fault pending=arm_fault(f,fault,true);
    /* Keep the fetched child snapshot and uncommitted transaction live. */
    assert(mixed_cursor(f,tx,9,true));
    assert(submit(&f->instance,TW_DB_CLOSE,tx,NULL,0,TW_DB_BUSY)==0);
    assert(submit(&f->instance,TW_DB_CLOSE,db,NULL,0,TW_DB_BUSY)==0);
    fault_still_running(f,&pending);
    return pending;
}

static void qualify_instance_policy(fixture *full,fixture *limited,uint64_t handle) {
    /* Both guests intentionally have the same first live Handle number.
       It resolves only in the authorized caller's own manager. */
    const unsigned before=limited->starts,cancels=limited->cancel_notifications;
    assert(submit(&limited->instance,TW_DB_OPEN_SQL,0,local_alias,sizeof local_alias,TW_DB_DENIED)==0);
    assert(submit(&limited->instance,TW_DB_OPEN_SQL,0,mysql_alias,sizeof mysql_alias,TW_DB_DENIED)==0);
    assert(submit(&limited->instance,TW_DB_OPEN_REDIS,0,fault_alias,sizeof fault_alias,TW_DB_DENIED)==0);
    assert(submit(&limited->instance,TW_DB_OPEN_REDIS,0,readonly,sizeof readonly,TW_DB_DENIED)==0);
    uint8_t bytes[256];const tw_db_bytes hset[]={hash,field,binary};
    size_t n=request(bytes,sizeof bytes,TW_DB_HSET,hset,3);
    assert(submit(&limited->instance,TW_DB_REDIS_COMMAND,handle,bytes,n,TW_DB_DENIED)==0);
    n=request(bytes,sizeof bytes,TW_DB_EXISTS,&key,1);
    assert(submit(&limited->instance,TW_DB_REDIS_COMMAND,handle,bytes,n,TW_DB_DENIED)==0);
    assert(submit(&limited->instance,TW_DB_OPEN_REDIS,0,cache,sizeof cache,TW_DB_LIMIT)==0);
    assert(limited->starts==before&&limited->cancel_notifications==cancels);
    /* A and B have the same alias, handle and logical key, but only A
       contains the original value. A write using that number in B
       resolves B's own resource, never the foreign resource. */
    snapshot_set(limited,handle,empty,empty_reply,sizeof empty_reply);
    command(full,handle,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);

    /* B owns two completed-but-retained receipts. A remains independently
       runnable when B's operation table is full. */
    n=request(bytes,sizeof bytes,TW_DB_GET,&key,1);
    uint64_t one=issue(limited,TW_DB_REDIS_COMMAND,handle,bytes,n);
    uint64_t two=issue(limited,TW_DB_REDIS_COMMAND,handle,bytes,n);
    assert(one!=two);
    assert(submit(&limited->instance,TW_DB_REDIS_COMMAND,handle,bytes,n,TW_DB_LIMIT)==0);
    command(full,handle,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    check_bytes(&limited->instance,one,empty_reply,sizeof empty_reply);
    single(&limited->instance,DROP,one,TW_DB_OK);
    command(limited,handle,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    check_bytes(&limited->instance,two,empty_reply,sizeof empty_reply);
    single(&limited->instance,DROP,two,TW_DB_OK);
    command(limited,handle,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply);
    fprintf(stderr,"Isolation " ENGINE ": equal local handles, distinct grants/namespaces, independent receipt capacity verified\n");
}

static void qualify_mixed(fixture *f,uint64_t redis) {
    uint64_t db=mixed_open(f);
    assert(db!=redis);
    /* The earlier detached mixed shutdown must have rolled back id 9. */
    mixed_query(f,db,9,false);
    /* Both backends use local native slot 1, but the manager's alias and
       handle identity select exactly one backend; quota is aggregate. */
    assert(submit(&f->instance,TW_DB_OPEN_REDIS,0,cache,sizeof cache,TW_DB_LIMIT)==0);
    uint8_t req[256];size_t n=request(req,sizeof req,TW_DB_GET,&key,1);
    unsigned before=f->starts;
    assert(submit(&f->instance,TW_DB_REDIS_COMMAND,db,req,n,TW_DB_INVALID_HANDLE)==0);
    assert(submit(&f->instance,TW_DB_QUERY,redis,sql_get,sizeof sql_get,TW_DB_INVALID_HANDLE)==0);
    assert(f->starts==before);
    uint64_t tx=mixed_begin(f,db);
    mixed_insert(f,tx,7);
    mixed_query(f,tx,7,true);
    const tw_db_bytes args[]={key,binary};
    command(f,redis,TW_DB_SET,args,2,ok_reply,sizeof ok_reply);
    command(f,redis,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    command(f,redis,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);

    /* The real Redis reply is withheld; SQL commits and reads back the
       binary row before the Redis receipt is allowed to become terminal. */
    pending_fault pending=arm_fault(f,redis,true);
    mixed_query(f,tx,7,true);
    finish_ok(&f->bridge,&f->worker,&f->wake,&f->instance,tx,TW_DB_COMMIT);
    mixed_query(f,db,7,true);
    fault_still_running(f,&pending);
    redis=finish_fault(f,pending,FAULT_CANCEL);
    /* A successful QUERY that is never taken still owns a real snapshot
       and pins the parent. DROP must retire that cursor, not just its bytes. */
    uint64_t held=issue(f,TW_DB_QUERY,db,sql_get,sizeof sql_get);
    check_bytes(&f->instance,held,sql_metadata,sizeof sql_metadata);
    assert(submit(&f->instance,TW_DB_CLOSE,db,NULL,0,TW_DB_BUSY)==0);
    discard_resource(f,held);
    mixed_query(f,db,7,true);
    fprintf(stderr,"Mixed " ENGINE ": SQLite COMMIT and QUERY/FETCH completed during real Redis WAIT; commit preserved after cancellation\n");

    tx=mixed_begin(f,db);
    mixed_insert(f,tx,8);
    finish_ok(&f->bridge,&f->worker,&f->wake,&f->instance,tx,TW_DB_ROLLBACK);
    mixed_query(f,db,8,false);
    command(f,redis,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    command(f,redis,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    close_ok(f,db);
    assert(submit(&f->instance,TW_DB_QUERY,db,sql_get,sizeof sql_get,TW_DB_INVALID_HANDLE)==0);
    fprintf(stderr,"Mixed " ENGINE ": shared policy/owner, aggregate capacity, SQL transaction and Redis value verified\n");
}

static uint64_t open_mysql(fixture *f) {
    uint64_t op=issue(f,TW_DB_OPEN_SQL,0,mysql_alias,sizeof mysql_alias);
    receipt(&f->instance,op,TW_DB_SUCCESS,0);
    return take(&f->instance,op);
}

static void qualify_triple(fixture *f) {
    uint64_t redis=open_alias(f,fault_alias,sizeof fault_alias);
    uint64_t sqlite=mixed_open(f),mysql=open_mysql(f),observer=open_mysql(f);
    assert(sqlite!=mysql&&mysql!=observer&&redis!=sqlite);
    assert(submit(&f->instance,TW_DB_OPEN_SQL,0,mysql_alias,sizeof mysql_alias,TW_DB_LIMIT)==0);
    assert(submit(&f->instance,TW_DB_EXECUTE,mysql,sql_put,sizeof sql_put,TW_DB_DENIED)==0);
    /* Both native ORM groups use slot 1, with different host alias indices.
       Prove actual read results before starting either retained WAIT. */
    mixed_query(f,sqlite,7,true);
    mixed_query(f,mysql,7,true);

    const uint64_t started=hrtime();
    uint64_t slow=submit(&f->instance,TW_DB_QUERY,mysql,mysql_wait,sizeof mysql_wait,TW_DB_OK);
    assert(slow);
    assert(submit(&f->instance,TW_DB_CLOSE,mysql,NULL,0,TW_DB_BUSY)==0);
    uint64_t observed=0;
    const uint64_t observe_until=started+UINT64_C(2000000000);
    while(hrtime()<observe_until) {
        uint64_t op=issue(f,TW_DB_QUERY,observer,mysql_watch,sizeof mysql_watch);
        turbowasm_value a=i64(op),r[3];
        call(&f->instance,RECEIPT,&a,1,r,3);
        assert(r[0].as.i32==TW_DB_OK&&r[1].as.i32==TW_DB_SUCCESS);
        bool seen=(uint64_t)r[2].as.i64==sizeof sql_metadata;
        assert(seen||(uint64_t)r[2].as.i64==sizeof sql_empty_metadata);
        uint64_t cursor=collect_cursor(f,op,seen);
        if(seen) {observed=cursor;break;}
        close_ok(f,cursor);
        sleep_ms(10u);
    }
    assert(observed&&hrtime()<observe_until);
    running(f,slow);

    /* Actual MySQL server WAIT plus actual Redis reply-loss WAIT. Two
       SQL cursor reservations (slow + observer snapshot) remain pinned;
       use the third shared credit for real independent SQLite work. */
    pending_fault pending=arm_fault(f,redis,true);
    running(f,slow);
    uint64_t tx=mixed_begin(f,sqlite);
    mixed_insert(f,tx,10);
    mixed_query(f,tx,10,true);
    finish_ok(&f->bridge,&f->worker,&f->wake,&f->instance,tx,TW_DB_ROLLBACK);
    mixed_query(f,sqlite,10,false);
    mixed_query(f,sqlite,7,true);
    running(f,slow);
    fault_still_running(f,&pending);
    assert(hrtime()-started<UINT64_C(4000000000));
    fprintf(stderr,"Triple " ENGINE ": MySQL server WAIT and Redis lost reply overlap; SQLite INSERT/FETCH/ROLLBACK finished\n");

    /* Each cancellation must retire only its own native operation. The
       Redis gate stays armed while the MySQL QUERY is cancelled. */
    single(&f->instance,CANCEL,slow,TW_DB_OK);
    single(&f->instance,CANCEL,slow,TW_DB_OK);
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,slow);
    receipt(&f->instance,slow,TW_DB_OUTCOME_UNKNOWN,0);
    assert(f->last_mysql_interrupted);
    turbowasm_value a=i64(slow),taken[2];
    call(&f->instance,TAKE,&a,1,taken,2);
    assert(taken[0].as.i32==TW_DB_WRONG_STATE&&!taken[1].as.i64);
    single(&f->instance,DROP,slow,TW_DB_OK);
    assert(submit(&f->instance,TW_DB_QUERY,mysql,sql_get,sizeof sql_get,TW_DB_WRONG_STATE)==0);
    fault_still_running(f,&pending);
    redis=finish_fault(f,pending,FAULT_CANCEL);

    close_ok(f,mysql);
    assert(submit(&f->instance,TW_DB_QUERY,mysql,sql_get,sizeof sql_get,TW_DB_INVALID_HANDLE)==0);
    uint64_t fresh=open_mysql(f);
    assert(fresh!=mysql);
    mixed_query(f,fresh,7,true); /* reclaimed native cursor reservation */
    uint64_t fetch=issue(f,TW_DB_FETCH,observed,one_row,sizeof one_row);
    check_bytes(&f->instance,fetch,eof_page,sizeof eof_page);
    single(&f->instance,DROP,fetch,TW_DB_OK);
    close_ok(f,observed);
    mixed_query(f,observer,7,true);
    mixed_query(f,sqlite,7,true);
    mixed_query(f,sqlite,10,false);
    command(f,redis,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    command(f,redis,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    close_ok(f,fresh);close_ok(f,observer);close_ok(f,sqlite);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    fprintf(stderr,"Triple " ENGINE ": independent UNKNOWN retirement, stale handle, cursor credit and retained snapshot verified\n");
}

int main(void) {
    char driver[4096],filename[4096],cwd[4096];
    int path_length=snprintf(driver,sizeof driver,"%s/lib/turbodb/drivers/turbodb_driver_sqlite.so",required("TURBODB_ROOT"));
    assert(path_length>0&&(size_t)path_length<sizeof driver);
    assert(getcwd(cwd,sizeof cwd));
    path_length=snprintf(filename,sizeof filename,"%s/turbowasm-mixed-" ENGINE "-%ld.sqlite",cwd,(long)getpid());
    assert(path_length>0&&(size_t)path_length<sizeof filename);
    mixed_storage(driver,filename,true);
    fixture a={0},b={0};
    init(&a,"instance-a",driver,filename,MIXED);
    init(&b,"instance-b",driver,filename,RESTRICTED);
    uint64_t first=open_alias(&a,cache,sizeof cache);
    uint64_t isolated=open_alias(&b,cache,sizeof cache);
    assert(first==isolated); /* same number, different managers/namespace */
    uint64_t op=issue(&a,TW_DB_OPEN_REDIS,0,bad_auth,sizeof bad_auth);
    receipt(&a.instance,op,TW_DB_FAILED_NO_EFFECT,0);
    single(&a.instance,DROP,op,TW_DB_OK);

    /* The second connection is HELD, not published, and counts against
       the same connection quota until checked native cleanup. */
    op=issue(&a,TW_DB_OPEN_REDIS,0,cache,sizeof cache);
    receipt(&a.instance,op,TW_DB_SUCCESS,0);
    assert(submit(&a.instance,TW_DB_OPEN_REDIS,0,cache,sizeof cache,TW_DB_LIMIT)==0);
    discard_resource(&a,op);
    uint64_t other=open_alias(&a,cache,sizeof cache);
    assert(first!=other);
    assert(submit(&a.instance,TW_DB_OPEN_REDIS,0,cache,sizeof cache,TW_DB_LIMIT)==0);
    command(&a,first,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply);
    const tw_db_bytes set_args[]={key,binary};
    snapshot_set(&a,first,binary,binary_reply,sizeof binary_reply);
    command(&a,other,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    command(&b,isolated,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply);
    qualify_instance_policy(&a,&b,first);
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
    qualify_fault(&a,first,FAULT_CANCEL);
    qualify_fault(&a,first,FAULT_DISCONNECT);
    qualify_fault(&a,first,FAULT_DEADLINE);
    command(&a,first,TW_DB_DEL,&hash,1,one_reply,sizeof one_reply);
    close_ok(&a,first); /* preserve the committed cache value */
    const pending_fault pending=begin_mixed_shutdown(&a);
    destroy(&a,&pending,&b,isolated);
    /* The original worker/provider and bridge are now destroyed; the
       separately bound instance still has its own actual persisted value. */
    command(&b,isolated,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    command(&b,isolated,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    command(&b,isolated,TW_DB_GET,&key,1,nil_reply,sizeof nil_reply);
    /* Only after the original instance and native runtime have completely
       drained, the host explicitly reopens its persistent namespace.
       This is not a replay or a second simultaneous owner of that identity. */
    fixture reopened={0};
    init(&reopened,"instance-a",driver,filename,MIXED);
    uint64_t fresh=open_alias(&reopened,fault_alias,sizeof fault_alias);
    command(&reopened,fresh,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    command(&reopened,fresh,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    uint64_t old_direct=open_alias(&reopened,cache,sizeof cache);
    command(&reopened,old_direct,TW_DB_GET,&key,1,binary_reply,sizeof binary_reply);
    command(&reopened,old_direct,TW_DB_DEL,&key,1,one_reply,sizeof one_reply);
    close_ok(&reopened,old_direct);
    qualify_mixed(&reopened,fresh);
    destroy(&reopened,NULL,NULL,0);destroy(&b,NULL,NULL,0);
    fixture triple={0};
    init(&triple,"instance-triple",driver,filename,TRIPLE);
    qualify_triple(&triple);
    destroy(&triple,NULL,NULL,0);

    /* Same actual three-backend configuration and existing service fixture,
       but a fresh compiled C guest and distinct Redis namespace. The raw
       fault relay qualification above remains unchanged. */
    static const uint8_t guest_identity[]="instance-c-guest";
    tw_db_redis_config guest_redis=triple.config;
    guest_redis.instance=(tw_db_bytes){guest_identity,sizeof guest_identity-1u};
    tw_db_native_config guest_composition=triple.composition;
    guest_composition.redis=&guest_redis;
    qualify_c_guest(&policy,&triple_capacity,&guest_composition,"qualify_mixed_database",28);
#ifdef TW_DB_TEST_COMPONENT
    /* Reuse the actual ACL accounts and endpoints; a separate immutable
       namespace is owned only by this Component. The guest removes all
       keys it creates, including the hash. */
    static const uint8_t component_identity[]="instance-component";
    tw_db_redis_config component_redis=triple.config;
    component_redis.instance=(tw_db_bytes){component_identity,sizeof component_identity-1u};
    tw_db_native_config component_composition=triple.composition;
    component_composition.redis=&component_redis;
    qualify_component_guest(&policy,&capacity,&component_composition,database_component_redis_bytes,
        sizeof database_component_redis_bytes,"run",DATABASE_COMPONENT_REDIS_WAITS,
        DATABASE_COMPONENT_REDIS_FAILED,DATABASE_COMPONENT_REDIS_RUN_CORE_INDEX);
#endif
    mixed_storage(driver,filename,false);
    assert(remove(filename)==0);
    fprintf(stderr,"Redis " ENGINE ": binary/nil/empty, six commands, wrong type, namespace isolation, ACL denial, capacity and drain passed\n");
    return 0;
}
