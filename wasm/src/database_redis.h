#ifndef TURBOWASM_DATABASE_REDIS_H
#define TURBOWASM_DATABASE_REDIS_H

#include "database_native.h"

typedef struct tw_db_redis { void *impl; } tw_db_redis;

/* One provider per instance; config/policy and borrowed strings/identities
 * outlive worker join and provider destroy. Bound aliases are Redis grants.
 * Each admitted handle owns a one-connection TEDIS pool (manager serializes
 * work per handle); independent handles share one bounded NativeIO runtime.
 * host_bytes charges wrapper tables and the shared key scratch. The host also
 * budgets TEDIS connection/runtime storage and configured native byte limits. */
tw_db_status tw_db_redis_init(tw_db_redis *provider,const tw_db_policy *policy,
    const tw_db_redis_config *config);
tw_db_worker_step tw_db_redis_step(void *context,const tw_db_worker_call *call,
    uint8_t *bytes,size_t capacity);
/* After bridge drain and worker join. Native cleanup runs only on DB owner. */
tw_db_status tw_db_redis_destroy(tw_db_redis *provider);

#endif
