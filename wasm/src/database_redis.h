#ifndef TURBOWASM_DATABASE_REDIS_H
#define TURBOWASM_DATABASE_REDIS_H

#include "database_worker.h"

typedef struct tw_db_redis { void *impl; } tw_db_redis;

/* Host-only endpoint. Initial transport is deliberately IPv4 loopback, DB 0,
 * with explicit ACL credentials. TEDIS 0.1.9 has no TLS option. */
typedef struct tw_db_redis_alias {
    uint16_t port;
    const char *username, *password;
} tw_db_redis_alias;

typedef struct tw_db_redis_config {
    const tw_db_redis_alias *const *aliases; /* shared policy indices; NULL for SQL */
    size_t alias_count;
    /* Host-issued immutable identities; instance must be unique within the
       tenant/application. Reopening a handle retains that instance namespace. */
    tw_db_bytes tenant, application, instance;
    uint32_t connections;
    size_t host_bytes, max_key_bytes, max_command_bytes, max_reply_bytes;
    size_t max_buffer_bytes, receive_chunk_bytes;
    uint64_t drain_timeout_ns;
} tw_db_redis_config;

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
