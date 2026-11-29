#ifndef TURBOWASM_DATABASE_NATIVE_H
#define TURBOWASM_DATABASE_NATIVE_H

#include "database_orm.h"
#include "database_redis.h"

typedef struct tw_db_native { void *impl; } tw_db_native;

/* One immutable host composition per guest policy. Each non-NULL backend
 * config has a policy-indexed alias pointer table; exactly one backend owns
 * each granted alias. NULL backend/alias entries do not enable fallback.
 * The manager enforces aggregate guest connection/transaction/cursor limits;
 * each configured backend separately bounds its native resources and memory.
 * All config/alias storage is borrowed through worker join and destroy. */
typedef struct tw_db_native_config {
    const tw_db_orm_config *sqlite,*mysql;
    const tw_db_redis_config *redis;
    size_t host_bytes; /* composition wrapper; backend budgets are separate */
} tw_db_native_config;

tw_db_status tw_db_native_init(tw_db_native *provider,const tw_db_policy *policy,
    const tw_db_native_config *config);
tw_db_worker_step tw_db_native_step(void *context,const tw_db_worker_call *call,
    uint8_t *bytes,size_t capacity);
tw_db_status tw_db_native_destroy(tw_db_native *provider);

#endif
