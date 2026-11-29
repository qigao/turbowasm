#include "database_guest_test.h"
#include "database_native.h"
#ifdef TW_DB_TEST_COMPONENT
#include "fixtures/database_component_mysql.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include "database_fault_test.h"
#ifdef TW_DB_TEST_MIR
#include "instance_internal.h"
#include "jit/mir_backend.h"
#define TEST_TABLE "items_mir"
#else
#define TEST_TABLE "items_interp"
#endif

static const uint32_t masks[]={TW_DB_MASK(TW_DB_I64),TW_DB_MASK(TW_DB_BLOB)};
static const uint32_t wait_masks[]={TW_DB_MASK(TW_DB_I64),TW_DB_MASK(TW_DB_I64)};
static const tw_db_template writable[]={
    {"item.put",TW_DB_MASK(TW_DB_EXECUTE),masks,2},
    {"item.get",TW_DB_MASK(TW_DB_QUERY),masks,1}
};
static const tw_db_template readable[]={
    {"item.get",TW_DB_MASK(TW_DB_QUERY),masks,1},
    {"item.wait",TW_DB_MASK(TW_DB_QUERY),wait_masks,2},
    {"item.watch",TW_DB_MASK(TW_DB_QUERY),masks,1}
};
static const tw_db_alias aliases[]={
    {"mysql",TW_DB_SQL,TW_DB_MASK(TW_DB_ISOLATION_READ_COMMITTED),0,writable,2},
    {"readonly",TW_DB_SQL,0,0,readable,3},
    {"bad.tls",TW_DB_SQL,0,0,NULL,0},
    {"fault",TW_DB_SQL,TW_DB_MASK(TW_DB_ISOLATION_READ_COMMITTED),0,writable,2}
};
static const tw_db_policy policy={{128,24,64,4,3,16},aliases,4};
static const tw_db_capacity cap={2,1,2,4,128,32768};
static const uint8_t mysql_alias[]={5,0,0,0,'m','y','s','q','l'};
static const uint8_t readonly_alias[]={8,0,0,0,'r','e','a','d','o','n','l','y'};
static const uint8_t wrong_tls[]={7,0,0,0,'b','a','d','.','t','l','s'};
static const uint8_t fault_alias[]={5,0,0,0,'f','a','u','l','t'};
static const uint8_t put[]={8,0,0,0,'i','t','e','m','.','p','u','t',2,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0,TW_DB_BLOB,4,0,0,0,0,0xff,0x61,0};
static const uint8_t get[]={8,0,0,0,'i','t','e','m','.','g','e','t',1,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0};
/* Same known row, with a host-installed read-only delay parameter. The
 * second I64 payload starts at byte 35. */
static const uint8_t wait_query[]={9,0,0,0,'i','t','e','m','.','w','a','i','t',2,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0,
    TW_DB_I64,8,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t watch_query[]={10,0,0,0,'i','t','e','m','.','w','a','t','c','h',1,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0};
enum { WAIT_SECONDS_OFFSET=35, SERVER_WAIT_SECONDS=20, MYSQL_TIMEOUT_MS=4000 };
static const uint8_t isolation[]={TW_DB_ISOLATION_READ_COMMITTED,0,0,0};
static const uint8_t default_isolation[]={0,0,0,0};
static const uint8_t one_row[]={1,0,0,0};
static const uint8_t metadata[]={3,0,0,0,1,0,0,0,1,0,0,0,0,0,0,0,
    2,0,0,0,'i','d',7,0,0,0,'p','a','y','l','o','a','d',
    1,0,0,0,'n'};
static const uint8_t empty_metadata[]={3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t row[]={1,0,0,0,1,0,0,0,3,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0,TW_DB_BLOB,4,0,0,0,0,0xff,0x61,0,
    TW_DB_NULL,0,0,0,0};
static const uint8_t eof[]={0,0,0,0,1,0,0,0};
static const uint8_t affected[]={1,0,0,0,0,0,0,0};

typedef enum commit_gate {
    GATE_NONE, GATE_BEFORE_COMMIT, GATE_AFTER_COMMIT
} commit_gate;

typedef struct fixture {
    tw_db_native provider;
    tw_db_worker worker;
    tw_db_bridge bridge;
    turbowasm_module module;
    turbowasm_linker linker;
    turbowasm_instance instance;
    wake_signal wake;
    sync_mutex_t gate_mutex;
    sync_cond_t gate_cond;
    commit_gate gate;
    bool gate_entered, gate_released;
    unsigned native_writes,native_queries,native_commits;
    uint64_t last_query_ns;
    bool last_query_interrupted;
} fixture;

/* Test-only barrier at the real ORM boundary, not a replacement provider.
 * It never changes a receipt or touches a native session from the WASM owner. */
static void arm_commit_gate(fixture *f,commit_gate stage) {
    sync_mutex_lock(&f->gate_mutex);
    assert(f->gate==GATE_NONE&&!f->gate_entered&&!f->gate_released);
    f->gate=stage;
    sync_mutex_unlock(&f->gate_mutex);
}

static void wait_commit_gate(fixture *f) {
    const uint64_t deadline=hrtime()+UINT64_C(10000000000);
    sync_mutex_lock(&f->gate_mutex);
    while(!f->gate_entered) {
        uint64_t now=hrtime();
        assert(now<deadline);
        assert(sync_cond_timedwait(&f->gate_cond,&f->gate_mutex,deadline-now)==SALTS_OK);
    }
    sync_mutex_unlock(&f->gate_mutex);
}

static void release_commit_gate(fixture *f) {
    sync_mutex_lock(&f->gate_mutex);
    assert(f->gate_entered&&!f->gate_released);
    f->gate_released=true;
    sync_cond_signal(&f->gate_cond);
    sync_mutex_unlock(&f->gate_mutex);
}

static void pause_commit(fixture *f,commit_gate stage) {
    sync_mutex_lock(&f->gate_mutex);
    if(f->gate==stage) {
        const uint64_t deadline=hrtime()+UINT64_C(10000000000);
        f->gate_entered=true;
        sync_cond_signal(&f->gate_cond);
        while(!f->gate_released) {
            uint64_t now=hrtime();
            assert(now<deadline);
            assert(sync_cond_timedwait(&f->gate_cond,&f->gate_mutex,deadline-now)==SALTS_OK);
        }
        f->gate=GATE_NONE;
        f->gate_entered=false;
        f->gate_released=false;
    }
    sync_mutex_unlock(&f->gate_mutex);
}

static tw_db_worker_step execute(void *context,const tw_db_worker_call *call,
    uint8_t *bytes,size_t capacity) {
    fixture *f=context;
    const tw_db_opcode op=call->work.request.opcode;
    if(op==TW_DB_COMMIT) {
        pause_commit(f,GATE_BEFORE_COMMIT);
        ++f->native_commits;
    }
    if(op==TW_DB_EXECUTE)++f->native_writes;
    if(op==TW_DB_QUERY&&call->phase==TW_DB_WORKER_START)++f->native_queries;
    tw_db_worker_step out=tw_db_native_step(&f->provider,call,bytes,capacity);
    if(op==TW_DB_QUERY&&out.kind==TW_DB_WORKER_DONE) {
        f->last_query_ns=hrtime()-call->started_ns;
        f->last_query_interrupted=call->interrupted(call->interrupt_context);
    }
    if(op==TW_DB_COMMIT)pause_commit(f,GATE_AFTER_COMMIT);
    return out;
}

static const char *required(const char *name) {
    const char *value=getenv(name);
    if(!value||!*value) {
        fprintf(stderr,"Missing required live MySQL test setting: %s\n",name);
        abort();
    }
    return value;
}

static uint64_t issue(fixture *f,tw_db_opcode code,uint64_t owner,
    const uint8_t *bytes,size_t size) {
    uint64_t op=submit(&f->instance,code,owner,bytes,size,TW_DB_OK);
    fprintf(stderr,"MySQL %s opcode=%u op=%" PRIu64 " owner=%" PRIu64 "\n",
        TEST_TABLE,(unsigned)code,op,owner);
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,op);
    return op;
}
static uint64_t open_alias(fixture *f,const uint8_t *bytes,size_t size) {
    uint64_t op=issue(f,TW_DB_OPEN_SQL,0,bytes,size);
    receipt(&f->instance,op,TW_DB_SUCCESS,0);
    return take(&f->instance,op);
}
static uint64_t begin(fixture *f,uint64_t db) {
    uint64_t op=issue(f,TW_DB_BEGIN,db,isolation,sizeof isolation);
    receipt(&f->instance,op,TW_DB_SUCCESS,0);return take(&f->instance,op);
}
static void command(fixture *f,uint64_t owner,uint8_t id) {
    uint8_t request[sizeof put];memcpy(request,put,sizeof put);request[21]=id;
    uint64_t op=issue(f,TW_DB_EXECUTE,owner,request,sizeof request);
    check_bytes(&f->instance,op,affected,sizeof affected);
    single(&f->instance,DROP,op,TW_DB_OK);
}
/* Collect the existing terminal QUERY receipt, whether the guest submitted
 * it alone or while another query was still running. */
static uint64_t collect_query(fixture *f,uint64_t op,uint8_t id,bool exists) {
    check_bytes(&f->instance,op,exists?metadata:empty_metadata,
        exists?sizeof metadata:sizeof empty_metadata);
    uint64_t cursor=take(&f->instance,op);
    op=issue(f,TW_DB_FETCH,cursor,one_row,sizeof one_row);
    if(exists) {
        uint8_t expected[sizeof row];memcpy(expected,row,sizeof row);expected[17]=id;
        check_bytes(&f->instance,op,expected,sizeof expected);
    } else check_bytes(&f->instance,op,eof,sizeof eof);
    single(&f->instance,DROP,op,TW_DB_OK);
    return cursor;
}
static uint64_t query_request(fixture *f,uint64_t owner,const uint8_t *request,
    size_t size,uint8_t id,bool exists) {
    return collect_query(f,issue(f,TW_DB_QUERY,owner,request,size),id,exists);
}
static uint64_t query(fixture *f,uint64_t owner,uint8_t id,bool exists) {
    uint8_t request[sizeof get];memcpy(request,get,sizeof get);request[21]=id;
    return query_request(f,owner,request,sizeof request,id,exists);
}
static void close_ok(fixture *f,uint64_t resource,tw_db_opcode code) {
    finish_ok(&f->bridge,&f->worker,&f->wake,&f->instance,resource,code);
}
static void verify(fixture *f,uint64_t owner,uint8_t id,bool exists) {
    close_ok(f,query(f,owner,id,exists),TW_DB_CLOSE);
}

static uint64_t qualify_commit_cancellation(fixture *f,uint64_t sql,uint64_t ro) {
    /* Worker already entered its callback, but native COMMIT has not started.
       Provider pre-entry cancellation must leave the live transaction usable. */
    uint64_t tx=begin(f,sql);
    command(f,tx,14);
    arm_commit_gate(f,GATE_BEFORE_COMMIT);
    uint64_t commit=submit(&f->instance,TW_DB_COMMIT,tx,NULL,0,TW_DB_OK);
    wait_commit_gate(f);
    single(&f->instance,CANCEL,commit,TW_DB_OK);
    single(&f->instance,CANCEL,commit,TW_DB_OK);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    release_commit_gate(f);
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,commit);
    receipt(&f->instance,commit,TW_DB_CANCELLED_NO_EFFECT,0);
    single(&f->instance,DROP,commit,TW_DB_OK);
    verify(f,tx,14,true);
    verify(f,ro,14,false);
    close_ok(f,tx,TW_DB_ROLLBACK);
    verify(f,ro,14,false);

    /* Native COMMIT returns before its mailbox publication. Hold that
       receipt, enqueue an independent write, then cancel both operations.
       A known committed result cannot be rewritten as a no-effect cancel. */
    close_ok(f,ro,TW_DB_CLOSE);
    uint64_t other=open_alias(f,mysql_alias,sizeof mysql_alias);
    tx=begin(f,sql);
    command(f,tx,15);
    arm_commit_gate(f,GATE_AFTER_COMMIT);
    commit=submit(&f->instance,TW_DB_COMMIT,tx,NULL,0,TW_DB_OK);
    wait_commit_gate(f);
    unsigned before=f->native_writes;
    uint8_t request[sizeof put];memcpy(request,put,sizeof put);request[21]=16;
    uint64_t queued=submit(&f->instance,TW_DB_EXECUTE,other,request,sizeof request,TW_DB_OK);
    assert(queued&&queued!=commit);
    single(&f->instance,CANCEL,queued,TW_DB_OK);
    single(&f->instance,CANCEL,commit,TW_DB_OK);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    release_commit_gate(f);
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,commit);
    receipt(&f->instance,commit,TW_DB_SUCCESS,0);
    single(&f->instance,DROP,commit,TW_DB_OK);
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,queued);
    receipt(&f->instance,queued,TW_DB_CANCELLED_NO_EFFECT,0);
    single(&f->instance,DROP,queued,TW_DB_OK);
    assert(f->native_writes==before);
    assert(submit(&f->instance,TW_DB_COMMIT,tx,NULL,0,TW_DB_INVALID_HANDLE)==0);

    /* Cancelled queued work did not quarantine the independent connection. */
    command(f,other,17);
    close_ok(f,other,TW_DB_CLOSE);
    ro=open_alias(f,readonly_alias,sizeof readonly_alias);
    verify(f,ro,15,true);
    verify(f,ro,16,false);
    verify(f,ro,17,true);
    return ro;
}

/* Use the same restricted reader account on both native connections.
 * MySQL exposes that account's own sessions in PROCESSLIST without PROCESS.
 * The independent fast query returns the known row only while the marked
 * slow statement is actually executing on the server. A virtual WAIT,
 * queued request, synthetic provider receipt, or merely fast wall time
 * cannot satisfy the oracle. */
static uint64_t qualify_query_overlap(fixture *f,uint64_t sql,uint64_t *reader) {
    close_ok(f,sql,TW_DB_CLOSE);
    const uint64_t slow_connection=*reader;
    const uint64_t observer=open_alias(f,readonly_alias,sizeof readonly_alias);
    assert(observer!=slow_connection);
    uint8_t request[sizeof wait_query];
    memcpy(request,wait_query,sizeof request);
    request[WAIT_SECONDS_OFFSET]=SERVER_WAIT_SECONDS;
    const uint64_t started=hrtime();
    const uint64_t slow=submit(&f->instance,TW_DB_QUERY,slow_connection,
        request,sizeof request,TW_DB_OK);
    assert(slow);
    assert(submit(&f->instance,TW_DB_CLOSE,slow_connection,NULL,0,TW_DB_BUSY)==0);
    assert(submit(&f->instance,TW_DB_QUERY,slow_connection,get,sizeof get,TW_DB_BUSY)==0);

    uint64_t observed_cursor=0;
    const uint64_t observe_until=started+UINT64_C(2000000000);
    while(hrtime()<observe_until) {
        /* Both QUERY operations reserve native cursor credit; the original
           slow operation stays admitted while this independent guest await
           receives only the fast completion. */
        uint64_t op=issue(f,TW_DB_QUERY,observer,watch_query,sizeof watch_query);
        turbowasm_value a=i64(op),r[3];
        call(&f->instance,RECEIPT,&a,1,r,3);
        assert(r[0].as.i32==TW_DB_OK&&r[1].as.i32==TW_DB_SUCCESS);
        const bool seen=(uint64_t)r[2].as.i64==sizeof metadata;
        assert(seen||(uint64_t)r[2].as.i64==sizeof empty_metadata);
        uint64_t cursor=collect_query(f,op,7,seen);
        if(seen) {
            observed_cursor=cursor;
            break;
        }
        close_ok(f,cursor,TW_DB_CLOSE);
        sleep_ms(10u);
    }
    assert(observed_cursor&&hrtime()<observe_until);
    /* Successful FETCH proves exact guest metadata, NULL and binary data
       while the independent server statement was still in User sleep. */
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    turbowasm_value a=i64(slow),state[2];
    call(&f->instance,POLL,&a,1,state,2);
    assert(state[0].as.i32==TW_DB_OK&&state[1].as.i32==TW_DB_RUNNING);
    fprintf(stderr,"MySQL %s concurrent QUERY: observed server WAIT, fast row and metadata, elapsed=%" PRIu64 " ns\n",
        TEST_TABLE,hrtime()-started);

    /* Cancel an already-dispatched native statement, before its configured
       timeout. UNKNOWN is conservative even for the trusted SELECT; no
       replay or fabricated no-effect claim. Retain the fast snapshot until
       after the cancelled operation's cursor credit has been reused. */
    assert(hrtime()-started<(uint64_t)MYSQL_TIMEOUT_MS*UINT64_C(1000000));
    single(&f->instance,CANCEL,slow,TW_DB_OK);
    single(&f->instance,CANCEL,slow,TW_DB_OK);
    settle(&f->bridge,&f->worker,&f->wake,&f->instance,slow);
    receipt(&f->instance,slow,TW_DB_OUTCOME_UNKNOWN,0);
    assert(f->last_query_interrupted);
    turbowasm_value taken[2];call(&f->instance,TAKE,&a,1,taken,2);
    assert(taken[0].as.i32==TW_DB_WRONG_STATE&&!taken[1].as.i64);
    single(&f->instance,DROP,slow,TW_DB_OK);
    assert(submit(&f->instance,TW_DB_QUERY,slow_connection,get,sizeof get,TW_DB_WRONG_STATE)==0);
    close_ok(f,slow_connection,TW_DB_CLOSE);
    assert(submit(&f->instance,TW_DB_QUERY,slow_connection,get,sizeof get,TW_DB_INVALID_HANDLE)==0);

    *reader=open_alias(f,readonly_alias,sizeof readonly_alias);
    assert(*reader!=slow_connection);
    /* One cursor remains live on the observer. A successful new QUERY/FETCH
       on the reopened connection requires the cancelled reservation to
       have been reclaimed both in the manager and in the native provider. */
    verify(f,*reader,7,true);
    uint64_t fetch=issue(f,TW_DB_FETCH,observed_cursor,one_row,sizeof one_row);
    check_bytes(&f->instance,fetch,eof,sizeof eof);
    single(&f->instance,DROP,fetch,TW_DB_OK);
    close_ok(f,observed_cursor,TW_DB_CLOSE);
    verify(f,observer,7,true);
    close_ok(f,observer,TW_DB_CLOSE);
    assert(tw_db_worker_progress(&f->worker)==TW_DB_PENDING);
    fprintf(stderr,"MySQL %s concurrent QUERY: dispatched cancel UNKNOWN, stale handle, cursor capacity reused, independent snapshot preserved\n",
        TEST_TABLE);
    uint64_t reopened=open_alias(f,mysql_alias,sizeof mysql_alias);
    assert(reopened!=sql);
    verify(f,reopened,7,true);
    return reopened;
}

static uint64_t qualify_read_timeout(fixture *f,uint64_t sql,uint64_t ro) {
    /* Prove the exact statement and parameter encoding work without delay.
       The second invocation waits on a real server response, not a test
       barrier or a simulated provider. No guest cancellation is requested. */
    close_ok(f,query_request(f,ro,wait_query,sizeof wait_query,7,true),TW_DB_CLOSE);
    uint8_t request[sizeof wait_query];memcpy(request,wait_query,sizeof request);
    request[WAIT_SECONDS_OFFSET]=SERVER_WAIT_SECONDS;
    unsigned before=f->native_queries;
    uint64_t op=issue(f,TW_DB_QUERY,ro,request,sizeof request);
    receipt(&f->instance,op,TW_DB_OUTCOME_UNKNOWN,0);
    fprintf(stderr,"MySQL %s delayed SELECT native elapsed=%" PRIu64
        " ns interrupted=%u\n",TEST_TABLE,f->last_query_ns,
        (unsigned)f->last_query_interrupted);
    assert(f->native_queries==before+1&&!f->last_query_interrupted);
    /* The configured native I/O timeout is 4s; the server waits 20s and the
       worker deadline is 30s. Reject both immediate errors and a completed
       delayed SELECT, while allowing scheduling and checked shutdown overhead. */
    assert(f->last_query_ns>=UINT64_C(1000000000)&&
        f->last_query_ns<UINT64_C(12000000000));

    turbowasm_value a=i64(op),r[2];call(&f->instance,TAKE,&a,1,r,2);
    assert(r[0].as.i32==TW_DB_WRONG_STATE&&!r[1].as.i64);
    single(&f->instance,DROP,op,TW_DB_OK);
    assert(submit(&f->instance,TW_DB_QUERY,ro,get,sizeof get,TW_DB_WRONG_STATE)==0);
    assert(f->native_queries==before+1);

    /* Failure cannot poison the independent writer or consume its handles.
       The quarantined logical connection permits only explicit checked CLOSE. */
    verify(f,sql,7,true);
    close_ok(f,ro,TW_DB_CLOSE);
    assert(submit(&f->instance,TW_DB_QUERY,ro,get,sizeof get,TW_DB_INVALID_HANDLE)==0);
    uint64_t reopened=open_alias(f,readonly_alias,sizeof readonly_alias);
    assert(reopened!=ro);
    close_ok(f,query_request(f,reopened,wait_query,sizeof wait_query,7,true),TW_DB_CLOSE);
    return reopened;
}

static uint64_t qualify_commit_loss(fixture *f,uint64_t sql,uint64_t ro,
    uint8_t id,bool committed) {
    /* Only the dedicated fault alias traverses the relay. The reader is
       a direct verified TLS session with independent server authority. */
    close_ok(f,sql,TW_DB_CLOSE);
    uint64_t fault=open_alias(f,fault_alias,sizeof fault_alias);
    uint64_t tx=begin(f,fault);
    command(f,tx,id);
    verify(f,tx,id,true);
    verify(f,ro,id,false);

    /* Arm on the live transaction before COMMIT. A drops replies only;
       B accepts client bytes but never forwards them to the server.
       Local send completion cannot establish remote execution. */
    relay_control(required("TW_MYSQL_FAULT_CONTROL"),committed?'A':'B',0);
    unsigned before=f->native_commits;
    uint64_t op=issue(f,TW_DB_COMMIT,tx,NULL,0);
    receipt(&f->instance,op,TW_DB_OUTCOME_UNKNOWN,0);
    single(&f->instance,DROP,op,TW_DB_OK);
    assert(f->native_commits==before+1);
    assert(submit(&f->instance,TW_DB_COMMIT,tx,NULL,0,TW_DB_WRONG_STATE)==0);
    assert(submit(&f->instance,TW_DB_ROLLBACK,tx,NULL,0,TW_DB_WRONG_STATE)==0);
    assert(submit(&f->instance,TW_DB_QUERY,tx,get,sizeof get,TW_DB_WRONG_STATE)==0);
    /* Neither external outcome permits the guest to synthesize a receipt
       or replay the uncertain command. */
    verify(f,ro,id,committed);
    close_ok(f,tx,TW_DB_CLOSE);
    assert(submit(&f->instance,TW_DB_COMMIT,tx,NULL,0,TW_DB_INVALID_HANDLE)==0);
    assert(submit(&f->instance,TW_DB_QUERY,fault,get,sizeof get,TW_DB_WRONG_STATE)==0);
    close_ok(f,fault,TW_DB_CLOSE);
    assert(submit(&f->instance,TW_DB_QUERY,fault,get,sizeof get,TW_DB_INVALID_HANDLE)==0);
    /* Successful checked CLOSE of a failed native transaction proves the
       explicit COMMIT_UNKNOWN cleanup path, not another rollback attempt. */
    relay_control(required("TW_MYSQL_FAULT_CONTROL"),'V',0);
    assert(f->native_commits==before+1);
    verify(f,ro,id,committed);
    uint64_t reopened=open_alias(f,mysql_alias,sizeof mysql_alias);
    assert(reopened!=sql&&reopened!=fault);
    verify(f,reopened,id,committed);
    if(!committed) {
        /* INSERT of the same primary key on a fresh native transaction
           requires the abandoned server-side transaction to release its
           unique-key lock. Roll it back to preserve the independent oracle. */
        uint64_t fresh=begin(f,reopened);
        command(f,fresh,id);
        verify(f,fresh,id,true);
        verify(f,ro,id,false);
        close_ok(f,fresh,TW_DB_ROLLBACK);
        verify(f,ro,id,false);
    }
    return reopened;
}

int main(void) {
    const char *root=required("TURBODB_ROOT");
    char driver[4096];
    int n=snprintf(driver,sizeof driver,"%s/lib/turbodb/drivers/turbodb_driver_mysql.so",root);
    assert(n>0&&(size_t)n<sizeof driver);
    const char *host=required("TW_MYSQL_HOST"),*ca=required("TW_MYSQL_CA_FILE");
    const char *name=required("TW_MYSQL_SERVER_NAME"),*db=required("TW_MYSQL_DATABASE");
    const char *port_text=required("TW_MYSQL_PORT");char *end=NULL;
    unsigned long port=strtoul(port_text,&end,10);
    assert(end!=port_text&&!*end&&port>0&&port<=UINT16_MAX);
    tw_db_mysql_settings writer={host,required("TW_MYSQL_USER"),
        required("TW_MYSQL_PASSWORD"),db,ca,name,(uint16_t)port};
    tw_db_mysql_settings reader=writer;
    reader.username=required("TW_MYSQL_READ_USER");reader.password=required("TW_MYSQL_READ_PASSWORD");
    tw_db_mysql_settings bad=writer;bad.server_name="wrong-host.invalid";
    tw_db_mysql_settings fault=writer;
    const char *fault_port_text=required("TW_MYSQL_FAULT_PORT");
    unsigned long fault_port=strtoul(fault_port_text,&end,10);
    assert(end!=fault_port_text&&!*end&&fault_port>0&&fault_port<=UINT16_MAX&&fault_port!=port);
    fault.port=(uint16_t)fault_port;
    fault.username=required("TW_MYSQL_FAULT_USER");
    fault.password=required("TW_MYSQL_FAULT_PASSWORD");
    const char *const writes[]={
        "INSERT INTO " TEST_TABLE "(id,payload) VALUES(?1,?2)",
        "SELECT id,payload,n FROM " TEST_TABLE " WHERE id=?1"
    };
    const char *const reads[]={writes[1],
        "SELECT id,payload,n FROM " TEST_TABLE " AS " TEST_TABLE "_m3c_wait WHERE id=?1 AND SLEEP(?2)=0",
        "SELECT id,payload,n FROM " TEST_TABLE " WHERE id=?1 AND EXISTS ("
        "SELECT 1 FROM information_schema.PROCESSLIST WHERE ID<>CONNECTION_ID() "
        "AND STATE='User sleep' AND INFO LIKE '%" TEST_TABLE "_m3c_wait%')"};
    tw_db_orm_alias native[]={
        {.statements=writes,.statement_count=2,.source.mysql=writer},
        {.read_only=true,.statements=reads,.statement_count=3,.source.mysql=reader},
        {.source.mysql=bad},
        {.statements=writes,.statement_count=2,.source.mysql=fault}
    };
    const tw_db_orm_alias *const bindings[]={&native[0],&native[1],&native[2],&native[3]};
    const tw_db_orm_config config={TW_DB_ORM_MYSQL,driver,bindings,4,2,2,1,16384,
        MYSQL_TIMEOUT_MS,8,4096,4096,65536};
    const tw_db_native_config composition={.mysql=&config,.host_bytes=1024};
    fixture f={0};
    sync_mutex_init(&f.gate_mutex);sync_cond_init(&f.gate_cond);
    /* An incomplete or downgraded host TLS config is rejected before load. */
    native[0].source.mysql.ca_file=NULL;
    assert(tw_db_native_init(&f.provider,&policy,&composition)==TW_DB_INVALID_REQUEST&&!f.provider.impl);
    native[0].source.mysql=writer;
    assert(tw_db_native_init(&f.provider,&policy,&composition)==TW_DB_OK);
    tw_db_dispatch dispatch={0};
    const tw_db_worker_config worker_config={4,128,16384,UINT64_C(30000000000),
        execute,&f};
    assert(tw_db_worker_init(&f.worker,&f.bridge,&worker_config,&dispatch)==TW_DB_OK);
    assert(tw_db_bridge_init(&f.bridge,&policy,&cap,&dispatch)==TW_DB_OK);
    assert(turbowasm_module_load_borrowed(&f.module,database_bridge_bytes,
        sizeof database_bridge_bytes)==TURBOWASM_OK);
    assert(turbowasm_linker_init(&f.linker)==TURBOWASM_OK);
    assert(tw_db_bridge_define(&f.bridge,&f.linker)==TURBOWASM_OK);
    assert(turbowasm_instance_create_linked(&f.instance,&f.module,&f.linker)==TURBOWASM_OK);
#ifdef TW_DB_TEST_MIR
    turbowasm_jit_backend jit={0};
    assert(turbowasm_mir_backend_create(&jit)==TURBOWASM_OK);
    assert(turbowasm_jit_instance_attach_backend(f.instance.impl,&jit,1)==TURBOWASM_OK);
#endif
    assert(tw_db_bridge_bind(&f.bridge,&f.instance)==TW_DB_OK);
    sync_mutex_init(&f.wake.mutex);sync_cond_init(&f.wake.cond);

    /* The real server has a trusted CA but a different DNS identity. */
    uint64_t op=issue(&f,TW_DB_OPEN_SQL,0,wrong_tls,sizeof wrong_tls);
    receipt(&f.instance,op,TW_DB_FAILED_NO_EFFECT,0);
    single(&f.instance,DROP,op,TW_DB_OK);

    uint64_t sql=open_alias(&f,mysql_alias,sizeof mysql_alias);
    uint64_t ro=open_alias(&f,readonly_alias,sizeof readonly_alias);
    assert(submit(&f.instance,TW_DB_EXECUTE,ro,put,sizeof put,TW_DB_DENIED)==0);
    assert(submit(&f.instance,TW_DB_BEGIN,sql,default_isolation,sizeof default_isolation,TW_DB_DENIED)==0);
    assert(submit(&f.instance,TW_DB_BEGIN,ro,isolation,sizeof isolation,TW_DB_DENIED)==0);

    command(&f,sql,7);
    verify(&f,ro,7,true);
    uint64_t tx=begin(&f,sql);
    command(&f,tx,11);
    uint64_t cursor=query(&f,tx,11,true);
    assert(submit(&f.instance,TW_DB_COMMIT,tx,NULL,0,TW_DB_BUSY)==0);
    close_ok(&f,cursor,TW_DB_CLOSE);
    verify(&f,ro,11,false);
    close_ok(&f,tx,TW_DB_COMMIT);
    assert(submit(&f.instance,TW_DB_COMMIT,tx,NULL,0,TW_DB_INVALID_HANDLE)==0);
    verify(&f,ro,11,true);

    tx=begin(&f,sql);command(&f,tx,12);close_ok(&f,tx,TW_DB_ROLLBACK);
    verify(&f,ro,12,false);
    ro=qualify_commit_cancellation(&f,sql,ro);
    sql=qualify_query_overlap(&f,sql,&ro);
    ro=qualify_read_timeout(&f,sql,ro);
    sql=qualify_commit_loss(&f,sql,ro,18,true);
    sql=qualify_commit_loss(&f,sql,ro,19,false);
    /* A server duplicate-key error cannot be replayed as successful work. */
    op=issue(&f,TW_DB_EXECUTE,sql,put,sizeof put);
    receipt(&f.instance,op,TW_DB_OUTCOME_UNKNOWN,0);single(&f.instance,DROP,op,TW_DB_OK);
    assert(submit(&f.instance,TW_DB_EXECUTE,sql,put,sizeof put,TW_DB_WRONG_STATE)==0);
    close_ok(&f,sql,TW_DB_CLOSE);
    sql=open_alias(&f,mysql_alias,sizeof mysql_alias);

    /* Real abandoned transaction and a child snapshot. No commit on shutdown. */
    tx=begin(&f,sql);command(&f,tx,13);cursor=query(&f,tx,13,true);
    assert(cursor);
    close_ok(&f,ro,TW_DB_CLOSE);
#ifdef TW_DB_TEST_MIR
    turbowasm_instance_impl *p=f.instance.impl;
    assert(p->jit_functions[SUBMIT].state==TURBOWASM_JIT_COMPILED);
    assert(p->jit_functions[AWAIT].state==TURBOWASM_JIT_COMPILED);
    assert(p->jit_functions[READ].state==TURBOWASM_JIT_COMPILED);
#endif
    tw_db_bridge_stop(&f.bridge);
    turbowasm_instance_destroy(&f.instance);turbowasm_linker_destroy(&f.linker);
    turbowasm_module_destroy(&f.module);assert(tw_db_bridge_detach(&f.bridge)==TW_DB_OK);
    const tw_db_kind order[]={TW_DB_CURSOR,TW_DB_TRANSACTION,TW_DB_SQL};
    tw_db_shutdown_action action;
    for(size_t i=0;i<sizeof order/sizeof order[0];++i) {
        assert(tw_db_bridge_shutdown_step(&f.bridge,&action)==TW_DB_OK&&
            action.kind==TW_DB_SHUTDOWN_DISPATCH&&action.work.native_kind==order[i]);
        assert(tw_db_bridge_shutdown_step(&f.bridge,&action)==TW_DB_OK&&action.kind==TW_DB_SHUTDOWN_WAIT);
        deliver(&f.worker,&f.wake);
        assert(tw_db_bridge_shutdown_step(&f.bridge,&action)==TW_DB_OK&&
            action.kind==TW_DB_SHUTDOWN_RETIRED&&action.receipt.outcome==TW_DB_SUCCESS);
    }
    assert(tw_db_bridge_shutdown_step(&f.bridge,&action)==TW_DB_OK&&action.kind==TW_DB_SHUTDOWN_DONE);
    cflow_waitable wait=tw_db_worker_waitable(&f.worker);cflow_waitable_cancel(&wait);
    assert(tw_db_worker_destroy(&f.worker)==TW_DB_OK);
    assert(tw_db_bridge_destroy(&f.bridge)==TW_DB_OK);
    assert(tw_db_native_destroy(&f.provider)==TW_DB_OK);
    sync_cond_destroy(&f.wake.cond);sync_mutex_destroy(&f.wake.mutex);
    sync_cond_destroy(&f.gate_cond);sync_mutex_destroy(&f.gate_mutex);
#ifdef TW_DB_TEST_COMPONENT
    /* The real TLS endpoint, writable and SELECT-only accounts, and exact
       approved statements are reused after the Core provider joins.
       The separate CI server oracle verifies the additional committed row. */
    qualify_component_guest(&policy,&cap,&composition,database_component_mysql_bytes,
        sizeof database_component_mysql_bytes,"run",DATABASE_COMPONENT_MYSQL_WAITS,
        DATABASE_COMPONENT_MYSQL_FAILED,DATABASE_COMPONENT_MYSQL_RUN_CORE_INDEX);
#endif
    return 0;
}
