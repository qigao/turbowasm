#ifndef TURBOWASM_DATABASE_ORM_H
#define TURBOWASM_DATABASE_ORM_H

#include "database_native.h"

/* Private native SQL backend, one explicitly selected driver per backend group.
 * The host supplies immutable paths and trusted single-statement DML or side-effect-free SELECT templates in the
 * same order as its policy. QUERY grants must not contain mutating functions,
 * RETURNING commands, or other state-changing statements.
 * There is no guest SQL string, native path or credential. Configuration
 * storage is borrowed through worker join and provider destruction. */
typedef struct tw_db_orm { void *impl; } tw_db_orm;

/* OPEN_SQL, named EXECUTE/QUERY, FETCH, BEGIN/COMMIT/ROLLBACK and CLOSE.
 * SQLite admits default isolation only; MySQL admits explicitly advertised
 * READ_COMMITTED, REPEATABLE_READ and SERIALIZABLE only. No default MySQL
 * isolation is invented. Read-only aliases permit SELECT grants only;
 * SQLite opens native read_only, MySQL requires a host-provisioned SELECT-only
 * server account (no client-side claim of server privilege verification).
 * Native ORM limits bound retained snapshots separately from slot storage.
 * Host configuration is immutable and must outlive the worker and provider.
 * Credentials never cross guest memory or appear in guest receipts. */
tw_db_status tw_db_orm_init(tw_db_orm *provider,const tw_db_policy *policy,
    const tw_db_orm_config *config);
tw_db_worker_step tw_db_orm_step(void *context,const tw_db_worker_call *call,
    uint8_t *bytes,size_t capacity);
/* Call only after bridge drain and worker join; no native cleanup on the
 * WASM owner. BUSY preserves a live native connection/runtime. */
tw_db_status tw_db_orm_destroy(tw_db_orm *provider);

#endif
