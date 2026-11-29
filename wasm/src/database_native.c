#include "database_native.h"
#include "database_orm.h"
#include "database_redis.h"
#include "database_policy.h"
#include "runtime_alloc.h"
#include <stdlib.h>

typedef struct native_impl {
    tw_db_native_config config;
    size_t alias_count;
    tw_db_orm sqlite,mysql;
    tw_db_redis redis;
} native_impl;

static bool valid_sql(const tw_db_orm_config *config,tw_db_orm_driver driver,size_t count) {
    return !config||(config->driver==driver&&config->aliases&&config->alias_count==count);
}

tw_db_status tw_db_native_init(tw_db_native *provider,const tw_db_policy *policy,
    const tw_db_native_config *config) {
    if(!provider||provider->impl||!policy||!policy->aliases||!policy->alias_count||!config||
        !valid_sql(config->sqlite,TW_DB_ORM_SQLITE,policy->alias_count)||
        !valid_sql(config->mysql,TW_DB_ORM_MYSQL,policy->alias_count)||
        (config->redis&&(!config->redis->aliases||config->redis->alias_count!=policy->alias_count)))
        return TW_DB_INVALID_REQUEST;
    bool has_sqlite=false,has_mysql=false,has_redis=false;
    for(size_t i=0;i<policy->alias_count;++i) {
        const bool sqlite=config->sqlite&&config->sqlite->aliases[i];
        const bool mysql=config->mysql&&config->mysql->aliases[i];
        const bool redis=config->redis&&config->redis->aliases[i];
        /* Do not infer a route from a failed native operation, resource
           number, or guest bytes. The admitted alias has one backend. */
        if((unsigned)sqlite+(unsigned)mysql+(unsigned)redis!=1u||
            policy->aliases[i].kind!=(redis?TW_DB_REDIS:TW_DB_SQL))
            return TW_DB_INVALID_REQUEST;
        has_sqlite|=sqlite;has_mysql|=mysql;has_redis|=redis;
    }
    if(has_sqlite!=(config->sqlite!=NULL)||has_mysql!=(config->mysql!=NULL)||
        has_redis!=(config->redis!=NULL))return TW_DB_INVALID_REQUEST;
    if(config->host_bytes<sizeof(native_impl))return TW_DB_LIMIT;
    native_impl *p=turbowasm_rt_calloc(1,sizeof(*p));
    if(!p)return TW_DB_OUT_OF_MEMORY;
    p->config=*config;p->alias_count=policy->alias_count;
    tw_db_status status=TW_DB_OK;
    if(has_sqlite)status=tw_db_orm_init(&p->sqlite,policy,config->sqlite);
    if(status==TW_DB_OK&&has_mysql)status=tw_db_orm_init(&p->mysql,policy,config->mysql);
    if(status==TW_DB_OK&&has_redis)status=tw_db_redis_init(&p->redis,policy,config->redis);
    if(status!=TW_DB_OK) {
        /* No backend has started native work during configuration. */
        if(tw_db_redis_destroy(&p->redis)!=TW_DB_OK||
            tw_db_orm_destroy(&p->mysql)!=TW_DB_OK||
            tw_db_orm_destroy(&p->sqlite)!=TW_DB_OK)abort();
        turbowasm_rt_free(p);return status;
    }
    provider->impl=p;
    return TW_DB_OK;
}

tw_db_worker_step tw_db_native_step(void *context,const tw_db_worker_call *call,
    uint8_t *bytes,size_t capacity) {
    tw_db_native *provider=context;
    native_impl *p=provider->impl;
    const size_t i=call->work.request.alias_index;
    if(i>=p->alias_count)abort(); /* admitted policy index */
    if(p->config.sqlite&&p->config.sqlite->aliases[i])
        return tw_db_orm_step(&p->sqlite,call,bytes,capacity);
    if(p->config.mysql&&p->config.mysql->aliases[i])
        return tw_db_orm_step(&p->mysql,call,bytes,capacity);
    if(p->config.redis&&p->config.redis->aliases[i])
        return tw_db_redis_step(&p->redis,call,bytes,capacity);
    abort(); /* configuration is immutable and covers every grant */
}

tw_db_status tw_db_native_destroy(tw_db_native *provider) {
    native_impl *p=provider->impl;
    if(!p)return TW_DB_OK;
    /* The caller has stopped admission, drained the manager and joined
       the worker. Destroying a backend only releases host allocations;
       no native close is run on the guest owner. A BUSY backend remains
       owned; any previously empty backend has already been released. */
    tw_db_status status=tw_db_redis_destroy(&p->redis);
    if(status==TW_DB_OK)status=tw_db_orm_destroy(&p->mysql);
    if(status==TW_DB_OK)status=tw_db_orm_destroy(&p->sqlite);
    if(status!=TW_DB_OK)return status;
    turbowasm_rt_free(p);provider->impl=NULL;
    return TW_DB_OK;
}
