#ifndef TURBOWASM_DATABASE_TYPES_H
#define TURBOWASM_DATABASE_TYPES_H

/* Single numeric Core database ABI contract, shared by host and guest. */
#include <stdint.h>

typedef enum tw_db_opcode {
    TW_DB_OPEN_SQL = 1, TW_DB_OPEN_REDIS = 2, TW_DB_BEGIN = 3,
    TW_DB_EXECUTE = 4, TW_DB_QUERY = 5, TW_DB_FETCH = 6,
    TW_DB_COMMIT = 7, TW_DB_ROLLBACK = 8, TW_DB_REDIS_COMMAND = 9,
    TW_DB_CLOSE = 10
} tw_db_opcode;

typedef enum tw_db_status {
    TW_DB_OK = 0, TW_DB_INVALID_REQUEST = 1, TW_DB_DENIED = 2,
    TW_DB_INVALID_HANDLE = 3, TW_DB_LIMIT = 4, TW_DB_UNSUPPORTED = 5,
    TW_DB_PENDING = 6, TW_DB_WRONG_STATE = 7, TW_DB_BUSY = 8,
    TW_DB_OUT_OF_MEMORY = 9
} tw_db_status;

typedef enum tw_db_outcome {
    TW_DB_SUCCESS = 1, TW_DB_FAILED_NO_EFFECT = 2,
    TW_DB_CANCELLED_NO_EFFECT = 3, TW_DB_OUTCOME_UNKNOWN = 4
} tw_db_outcome;

typedef enum tw_db_kind {
    TW_DB_NONE = 0, TW_DB_SQL = 1, TW_DB_REDIS = 2,
    TW_DB_TRANSACTION = 3, TW_DB_CURSOR = 4
} tw_db_kind;

typedef enum tw_db_value_kind {
    TW_DB_NULL = 0, TW_DB_BOOL = 1, TW_DB_I64 = 2, TW_DB_U64 = 3,
    TW_DB_F64 = 4, TW_DB_TEXT = 5, TW_DB_BLOB = 6
} tw_db_value_kind;

typedef enum tw_db_redis_command {
    TW_DB_GET = 1, TW_DB_SET = 2, TW_DB_DEL = 3,
    TW_DB_EXISTS = 4, TW_DB_HGET = 5, TW_DB_HSET = 6
} tw_db_redis_command;

enum { TW_DB_ISOLATION_DEFAULT = 0, TW_DB_ISOLATION_READ_UNCOMMITTED = 1,
       TW_DB_ISOLATION_READ_COMMITTED = 2, TW_DB_ISOLATION_REPEATABLE_READ = 3,
       TW_DB_ISOLATION_SERIALIZABLE = 4 };

#define TW_DB_MASK(n) (UINT32_C(1) << (n))

typedef enum tw_db_operation_state {
    TW_DB_ADMITTED = 1, TW_DB_RUNNING = 2,
    TW_DB_CANCEL_REQUESTED = 3, TW_DB_TERMINAL = 4
} tw_db_operation_state;

#endif
