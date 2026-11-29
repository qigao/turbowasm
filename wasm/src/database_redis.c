#include "database_redis.h"
#include "database_policy.h"
#include "runtime_alloc.h"
#include <redis_pool.h>
#include <core/error.h>
#include <threads/threads.h>
#include <stdlib.h>
#include <string.h>

typedef struct redis_slot {
    redis_pool pool;
    redis_pool_stream stream;
    size_t alias;
    uint64_t operation;
    tw_db_worker_result reply;
    bool live, opening, entered, item, cleanup_blocked;
} redis_slot;

typedef struct redis_provider {
    tw_db_redis_config config;
    const tw_db_policy *policy;
    redis_io_runtime runtime;
    redis_slot *slots;
    uint8_t *key;
    size_t live;
    const void *lane;
} redis_provider;

static tw_db_worker_step terminal(tw_db_outcome outcome) {
    return tw_db_worker_done((tw_db_worker_result){outcome,0,0});
}

static bool identity_valid(tw_db_bytes id) {
    return id.data&&id.size&&id.size<=UINT32_MAX;
}

/* The six length-counted fields make the mapping injective even if a
   logical key contains NUL, delimiters or another tenant's encoded prefix. */
static bool encode_key(redis_provider *p,size_t alias,tw_db_bytes key,size_t *size) {
    static const uint8_t domain[]={'T','W','D','B','R','E','D','1'};
    const char *name=p->policy->aliases[alias].name;
    tw_db_writer w={p->key,p->config.max_key_bytes,0};
    if(!tw_db_write_bytes(&w,(tw_db_bytes){domain,sizeof domain})||
        !tw_db_write_bytes(&w,p->config.tenant)||
        !tw_db_write_bytes(&w,p->config.application)||
        !tw_db_write_bytes(&w,p->config.instance)||
        !tw_db_write_bytes(&w,(tw_db_bytes){(const uint8_t *)name,strlen(name)})||
        !tw_db_write_bytes(&w,key))return false;
    *size=w.size;
    return true;
}

tw_db_status tw_db_redis_init(tw_db_redis *provider,const tw_db_policy *policy,
    const tw_db_redis_config *config) {
    if(!provider||provider->impl||!policy||!config||!policy->aliases||
        !config->aliases||!config->alias_count||config->alias_count!=policy->alias_count||
        !identity_valid(config->tenant)||!identity_valid(config->application)||
        !identity_valid(config->instance)||!config->connections||
        policy->limits.value_bytes<8u||!config->max_key_bytes||
        config->max_key_bytes>UINT32_MAX||!config->max_command_bytes||
        !config->max_reply_bytes||!config->receive_chunk_bytes||
        config->max_buffer_bytes<config->receive_chunk_bytes||
        config->max_buffer_bytes<config->max_reply_bytes||!config->drain_timeout_ns)
        return TW_DB_INVALID_REQUEST;
    size_t budget=config->host_bytes;
    if(!tw_db_budget_take(&budget,1,sizeof(redis_provider))||
        !tw_db_budget_take(&budget,config->connections,sizeof(redis_slot))||
        !tw_db_budget_take(&budget,config->max_key_bytes,1u))return TW_DB_LIMIT;
    for(size_t i=0;i<config->alias_count;++i) {
        const tw_db_redis_alias *a=config->aliases[i];
        if(!a)continue; /* shared native composition validates exact alias ownership */
        const tw_db_alias *grant=&policy->aliases[i];
        if(grant->kind!=TW_DB_REDIS||!grant->name||!grant->name[0]||
            !a->port||!a->username||!a->username[0]||!a->password||!a->password[0]||
            strlen(a->username)>config->max_command_bytes||
            strlen(a->password)>config->max_command_bytes)return TW_DB_INVALID_REQUEST;
        /* Six counted fields: fixed domain, tenant, app, instance, alias, key.
           Require room for every admitted key, without overflowing size_t. */
        size_t room=config->max_key_bytes;
        if(!tw_db_budget_take(&room,1,32u)||
            !tw_db_budget_take(&room,1,config->tenant.size)||
            !tw_db_budget_take(&room,1,config->application.size)||
            !tw_db_budget_take(&room,1,config->instance.size)||
            !tw_db_budget_take(&room,1,strlen(grant->name))||
            !tw_db_budget_take(&room,1,policy->limits.value_bytes))return TW_DB_LIMIT;
    }
    redis_provider *p=turbowasm_rt_calloc(1,sizeof(*p));
    if(!p)return TW_DB_OUT_OF_MEMORY;
    p->slots=turbowasm_rt_calloc(config->connections,sizeof(*p->slots));
    p->key=turbowasm_rt_malloc(config->max_key_bytes);
    if(!p->slots||!p->key) {
        turbowasm_rt_free(p->key);turbowasm_rt_free(p->slots);turbowasm_rt_free(p);
        return TW_DB_OUT_OF_MEMORY;
    }
    p->config=*config;p->policy=policy;
    provider->impl=p;
    return TW_DB_OK;
}

static void release_runtime(redis_provider *p) {
    if(redis_io_runtime_close(&p->runtime)!=SALTS_OK||
        redis_io_runtime_destroy(&p->runtime)!=SALTS_OK)abort();
}

static void release_slot(redis_provider *p,redis_slot *s) {
    *s=(redis_slot){0};
    if(--p->live==0)release_runtime(p);
}

static tw_db_worker_step finish_open(redis_provider *p,redis_slot *s,
    tw_db_outcome outcome) {
    if(outcome==TW_DB_SUCCESS) {
        s->opening=false;s->operation=0;
        return tw_db_worker_done((tw_db_worker_result){TW_DB_SUCCESS,(uintptr_t)(s-p->slots+1),0});
    }
    /* No published handle exists to own a failed native drain. Fail fast
       rather than fabricate a terminal result or abandon the pool. */
    if(redis_pool_destroy(&s->pool)!=SALTS_OK)abort();
    release_slot(p,s);
    return terminal(outcome);
}

static tw_db_worker_step progress_open(redis_provider *p,redis_slot *s,
    const tw_db_worker_call *call) {
    if(call->phase==TW_DB_WORKER_WAIT_FAILED)
        return finish_open(p,s,TW_DB_FAILED_NO_EFFECT);
    if(call->interrupted(call->interrupt_context))
        return finish_open(p,s,TW_DB_CANCELLED_NO_EFFECT);
    redis_pool_connect_step step=redis_pool_connect_next(&s->pool);
    switch(step.kind) {
    case REDIS_POOL_CONNECT_WAIT:
        return (tw_db_worker_step){.kind=TW_DB_WORKER_WAIT,.waitable=step.waitable};
    case REDIS_POOL_CONNECT_DONE:
        return finish_open(p,s,TW_DB_SUCCESS);
    case REDIS_POOL_CONNECT_ERROR:
        /* Explicit failed OPEN; no hidden reconnect or command replay. */
        return finish_open(p,s,TW_DB_FAILED_NO_EFFECT);
    default:abort();
    }
}

static tw_db_worker_step open_pool(redis_provider *p,const tw_db_worker_call *call) {
    size_t i=0;
    if(call->phase!=TW_DB_WORKER_START) {
        for(;i<p->config.connections;++i)
            if(p->slots[i].opening&&p->slots[i].operation==call->work.operation)
                return progress_open(p,&p->slots[i],call);
        abort();
    }
    const size_t alias=call->work.request.alias_index;
    if(alias>=p->config.alias_count||!p->config.aliases[alias])abort();
    for(;i<p->config.connections&&p->slots[i].live;++i){}
    if(i==p->config.connections)return terminal(TW_DB_FAILED_NO_EFFECT);
    if(call->interrupted(call->interrupt_context))return terminal(TW_DB_CANCELLED_NO_EFFECT);
    if(!p->live) {
        const redis_io_runtime_config runtime={redis_io_default_backend_kind(),
            p->config.connections,p->config.connections};
        if(redis_io_runtime_init(&p->runtime,&runtime)!=SALTS_OK)
            return terminal(TW_DB_FAILED_NO_EFFECT);
    }
    redis_pool_config config=REDIS_POOL_CONFIG_INIT;
    const tw_db_redis_alias *a=p->config.aliases[alias];
    config.runtime=&p->runtime;config.host="127.0.0.1";config.port=a->port;
    config.username=a->username;config.password=a->password;
    config.connection_capacity=1u;config.address_capacity=1u;
    config.max_command_bytes=p->config.max_command_bytes;
    config.initial_buffer_bytes=p->config.receive_chunk_bytes;
    config.max_buffer_bytes=p->config.max_buffer_bytes;
    config.receive_chunk_bytes=p->config.receive_chunk_bytes;
    config.prepare_reply_bytes=p->config.max_reply_bytes;
    config.cancel_timeout_ns=p->config.drain_timeout_ns;
    redis_slot *s=&p->slots[i];
    if(redis_pool_init(&s->pool,&config)!=SALTS_OK) {
        if(!p->live)release_runtime(p);
        return terminal(TW_DB_FAILED_NO_EFFECT);
    }
    ++p->live;s->live=true;s->alias=alias;s->opening=true;s->operation=call->work.operation;
    return (tw_db_worker_step){.kind=TW_DB_WORKER_AGAIN};
}

static const char *command_name(uint32_t command) {
    switch(command) {
    case TW_DB_GET:return "GET";
    case TW_DB_SET:return "SET";
    case TW_DB_DEL:return "DEL";
    case TW_DB_EXISTS:return "EXISTS";
    case TW_DB_HGET:return "HGET";
    case TW_DB_HSET:return "HSET";
    default:abort(); /* admitted command enum */
    }
}

static bool read_command(uint32_t command) {
    return command==TW_DB_GET||command==TW_DB_HGET||command==TW_DB_EXISTS;
}

/* One canonical counted guest value; no raw RESP or error strings.
   Exact shape is checked even on successful server replies. */
static tw_db_worker_result encode_reply(redis_provider *p,uint32_t command,
    const redis_reply_t *reply,uint8_t *bytes,size_t capacity) {
    tw_db_value value={0};
    uint8_t integer[8];
    if(command==TW_DB_GET||command==TW_DB_HGET) {
        if(reply->type==REDIS_REPLY_NULL)value.kind=TW_DB_NULL;
        else if(reply->type==REDIS_REPLY_BULK_STRING)
            value=(tw_db_value){TW_DB_BLOB,{(const uint8_t *)reply->str,reply->len}};
        else return (tw_db_worker_result){TW_DB_OUTCOME_UNKNOWN,0,0};
    } else if(command==TW_DB_SET) {
        if(reply->type!=REDIS_REPLY_STRING||reply->len!=2u||
            memcmp(reply->str,"OK",2u))return (tw_db_worker_result){TW_DB_OUTCOME_UNKNOWN,0,0};
        value=(tw_db_value){TW_DB_TEXT,{(const uint8_t *)reply->str,reply->len}};
    } else {
        if(reply->type!=REDIS_REPLY_INTEGER||reply->integer<0||reply->integer>1)
            return (tw_db_worker_result){TW_DB_OUTCOME_UNKNOWN,0,0};
        const uint64_t n=(uint64_t)reply->integer;
        for(unsigned i=0;i<8;++i)integer[i]=(uint8_t)(n>>(8u*i));
        value=(tw_db_value){TW_DB_I64,{integer,sizeof integer}};
    }
    tw_db_writer w={bytes,capacity,0};
    if(!tw_db_write_value(&w,p->policy->limits.value_bytes,value))
        return (tw_db_worker_result){read_command(command)?TW_DB_FAILED_NO_EFFECT:TW_DB_OUTCOME_UNKNOWN,0,0};
    return (tw_db_worker_result){TW_DB_SUCCESS,0,w.size};
}

static tw_db_worker_step finish_command(redis_slot *s,tw_db_worker_result receipt) {
    if(redis_pool_stream_destroy(&s->stream)!=SALTS_OK)abort();
    redis_pool_stats stats;
    redis_pool_get_stats(&s->pool,&stats);
    /* Retire an invalid or ambiguous transport before terminal publication.
       Retain the guest logical slot for explicit CLOSE; never repair/replay. */
    if(stats.invalid_connections||receipt.outcome==TW_DB_OUTCOME_UNKNOWN) {
        if(redis_pool_destroy(&s->pool)!=SALTS_OK)abort();
    }
    s->operation=0;s->entered=false;s->item=false;s->reply=(tw_db_worker_result){0};
    return tw_db_worker_done(receipt);
}

static tw_db_worker_step progress_command(redis_provider *p,redis_slot *s,
    const tw_db_worker_call *call,uint8_t *bytes,size_t capacity) {
    if(!s->stream.impl||s->operation!=call->work.operation)abort();
    if(!s->item&&(call->phase==TW_DB_WORKER_WAIT_FAILED||
        call->interrupted(call->interrupt_context))) {
        const tw_db_outcome outcome=s->entered?TW_DB_OUTCOME_UNKNOWN:
            (call->phase==TW_DB_WORKER_WAIT_FAILED?TW_DB_FAILED_NO_EFFECT:TW_DB_CANCELLED_NO_EFFECT);
        return finish_command(s,(tw_db_worker_result){outcome,0,0});
    }
    s->entered=true;
    redis_cflow_stream_step step=redis_pool_stream_next(&s->stream);
    switch(step.kind) {
    case REDIS_CFLOW_STREAM_WAIT:
        return (tw_db_worker_step){.kind=TW_DB_WORKER_WAIT,.waitable=step.waitable};
    case REDIS_CFLOW_STREAM_ITEM:
        if(s->item||!step.item)abort();
        s->reply=encode_reply(p,call->work.request.command,step.item,bytes,capacity);
        s->item=true;
        redis_reply_free(step.item);
        return (tw_db_worker_step){.kind=TW_DB_WORKER_AGAIN};
    case REDIS_CFLOW_STREAM_DONE: {
        if(!s->item||step.outcome!=REDIS_COMMAND_REPLIED)abort();
        return finish_command(s,s->reply);
    }
    case REDIS_CFLOW_STREAM_ERROR: {
        const bool no_effect=step.outcome==REDIS_COMMAND_NOT_SENT||
            (step.outcome==REDIS_COMMAND_REPLIED&&
             (step.server_error==REDIS_SERVER_ERROR_WRONG_TYPE||
              step.server_error==REDIS_SERVER_ERROR_NO_AUTH));
        redis_reply_free(step.item);
        return finish_command(s,(tw_db_worker_result){
            no_effect?TW_DB_FAILED_NO_EFFECT:TW_DB_OUTCOME_UNKNOWN,0,0});
    }
    default:abort();
    }
}

static tw_db_worker_step start_command(redis_provider *p,redis_slot *s,
    const tw_db_worker_call *call,size_t capacity) {
    const tw_db_request *q=&call->work.request;
    /* Reserve room for the largest fixed reply before any mutating command. */
    if(!s->pool.impl||s->cleanup_blocked||capacity<13u)
        return terminal(TW_DB_FAILED_NO_EFFECT);
    const char *argv[4]={command_name(q->command)};
    size_t lengths[4]={strlen(argv[0])};
    tw_db_reader r={q->arguments.data,q->arguments.size};
    for(uint32_t i=0;i<q->argument_count;++i) {
        tw_db_bytes b;
        if(!tw_db_read_bytes(&r,p->policy->limits.value_bytes,&b))abort();
        if(i==0u) {
            if(!encode_key(p,s->alias,b,&lengths[1]))return terminal(TW_DB_FAILED_NO_EFFECT);
            argv[1]=(const char *)p->key;
        } else {
            argv[i+1]=(const char *)b.data;lengths[i+1]=b.size;
        }
    }
    if(r.remaining)abort();
    if(call->interrupted(call->interrupt_context))return terminal(TW_DB_CANCELLED_NO_EFFECT);
    /* TEDIS copies argv into its bounded RESP source. No guest pointer or
       key scratch survives this call. A rejected open has sent no bytes. */
    if(redis_pool_command_open(&s->pool,(int)(q->argument_count+1u),argv,
        lengths,p->config.max_reply_bytes,&s->stream)!=SALTS_OK)
        return terminal(TW_DB_FAILED_NO_EFFECT);
    s->operation=call->work.operation;
    return (tw_db_worker_step){.kind=TW_DB_WORKER_AGAIN};
}

tw_db_worker_step tw_db_redis_step(void *context,const tw_db_worker_call *call,
    uint8_t *bytes,size_t capacity) {
    tw_db_redis *provider=context;redis_provider *p=provider->impl;
    const void *lane=sync_thread_current_token();
    if(!p->lane)p->lane=lane;
    if(p->lane!=lane)abort();
    if(call->work.request.opcode==TW_DB_OPEN_REDIS)return open_pool(p,call);
    const uintptr_t owner=call->work.native_owner;
    if(call->work.native_kind!=TW_DB_REDIS||!owner||owner>p->config.connections)
        return terminal(TW_DB_FAILED_NO_EFFECT);
    redis_slot *s=&p->slots[owner-1u];
    if(!s->live||s->opening||s->alias!=call->work.request.alias_index)
        return terminal(TW_DB_FAILED_NO_EFFECT);
    if(call->phase!=TW_DB_WORKER_START)
        return progress_command(p,s,call,bytes,capacity);
    if(s->operation||s->stream.impl)abort(); /* manager exclusive admission */
    if(call->work.request.opcode==TW_DB_REDIS_COMMAND)
        return start_command(p,s,call,capacity);
    if(call->work.request.opcode==TW_DB_CLOSE) {
        if(s->cleanup_blocked)return terminal(TW_DB_OUTCOME_UNKNOWN);
        if(s->pool.impl&&redis_pool_destroy(&s->pool)!=SALTS_OK) {
            s->cleanup_blocked=true;
            return terminal(TW_DB_OUTCOME_UNKNOWN);
        }
        release_slot(p,s);
        return terminal(TW_DB_SUCCESS);
    }
    return terminal(TW_DB_FAILED_NO_EFFECT);
}

tw_db_status tw_db_redis_destroy(tw_db_redis *provider) {
    redis_provider *p=provider->impl;
    if(!p)return TW_DB_OK;
    if(p->live||p->runtime.impl)return TW_DB_BUSY;
    turbowasm_rt_free(p->key);turbowasm_rt_free(p->slots);turbowasm_rt_free(p);
    provider->impl=NULL;
    return TW_DB_OK;
}
