#ifndef TURBOWASM_DATABASE_NATIVE_H
#define TURBOWASM_DATABASE_NATIVE_H

#include "database_worker.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Host-only configuration. SQL text, driver paths, endpoints and credentials
 * remain outside the guest. Templates follow policy order; the host supplies
 * trusted single-statement DML or side-effect-free SELECT, not guest SQL.
 * QUERY grants cannot contain state-changing functions or RETURNING commands.
 * SQLite accepts default isolation; MySQL requires explicit advertised isolation.
 * Read-only MySQL grants require a server-side SELECT-only account. */
typedef enum tw_db_orm_driver {
    TW_DB_ORM_SQLITE=1, TW_DB_ORM_MYSQL
} tw_db_orm_driver;

typedef struct tw_db_mysql_settings {
    const char *host, *username, *password, *database;
    const char *ca_file, *server_name;
    uint16_t port;
} tw_db_mysql_settings;

typedef struct tw_db_orm_alias {
    bool read_only;
    const char *const *statements;
    size_t statement_count;
    union {
        const char *filename; /* SQLite: pre-existing absolute path. */
        tw_db_mysql_settings mysql; /* MySQL: verified TLS, host-owned account. */
    } source;
} tw_db_orm_alias;

typedef struct tw_db_orm_config {
    tw_db_orm_driver driver;
    const char *driver_path;
    const tw_db_orm_alias *const *aliases; /* indexed by shared policy; NULL for other backends */
    size_t alias_count;
    uint32_t connections, cursors, transactions;
    size_t host_bytes;
    uint32_t timeout_ms;
    uint32_t max_columns;
    size_t max_sql_bytes, max_parameter_bytes, max_result_bytes;
} tw_db_orm_config;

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

/* One concrete native provider; no public per-driver dispatch API. */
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

#ifdef __cplusplus
}
#endif

#endif
