#ifndef TURBOWASM_GUEST_DATABASE_H
#define TURBOWASM_GUEST_DATABASE_H
#include <database_codec.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Core wasm32 guest ABI; all output pointers must refer to writable guest
 * objects. Request/result buffers use the canonical counted LE wire format.
 * Only status OK admits an operation or transfers a resource. The output
 * values on failure follow the underlying import contract. Await can suspend
 * a resumable execution; cancel is notification, not proof of no effect. */
tw_db_status tw_db_guest_submit(tw_db_opcode opcode,uint64_t owner,
    const void *request,size_t size,uint64_t *operation);
tw_db_status tw_db_guest_poll(uint64_t operation,tw_db_operation_state *state);
tw_db_status tw_db_guest_await(uint64_t operation,tw_db_operation_state *state);
tw_db_status tw_db_guest_receipt(uint64_t operation,tw_db_outcome *outcome,uint64_t *size);
tw_db_status tw_db_guest_read(uint64_t operation,uint64_t offset,void *dst,
    size_t capacity,uint64_t *copied);
tw_db_status tw_db_guest_take(uint64_t operation,uint64_t *resource);
tw_db_status tw_db_guest_cancel(uint64_t operation);
tw_db_status tw_db_guest_drop(uint64_t operation);

/* Typed submission API. Request scratch belongs to the caller and is needed
 * only until submit returns. Local encoding failure (including insufficient
 * scratch) returns INVALID_REQUEST with operation=0 and never calls the host.
 * Other statuses and terminal receipts are exactly the Core import contract.
 * No implicit await, take, commit, cancellation or retry. */
tw_db_status tw_db_guest_open_sql(tw_db_bytes alias,uint8_t *scratch,size_t capacity,uint64_t *operation);
tw_db_status tw_db_guest_open_redis(tw_db_bytes alias,uint8_t *scratch,size_t capacity,uint64_t *operation);
tw_db_status tw_db_guest_execute(uint64_t owner,tw_db_bytes name,const tw_db_parameter *parameters,
    uint32_t count,uint8_t *scratch,size_t capacity,uint64_t *operation);
tw_db_status tw_db_guest_query(uint64_t owner,tw_db_bytes name,const tw_db_parameter *parameters,
    uint32_t count,uint8_t *scratch,size_t capacity,uint64_t *operation);
tw_db_status tw_db_guest_redis(uint64_t owner,tw_db_redis_command command,const tw_db_bytes *arguments,
    uint32_t count,uint8_t *scratch,size_t capacity,uint64_t *operation);
tw_db_status tw_db_guest_begin(uint64_t connection,uint32_t isolation,uint64_t *operation);
tw_db_status tw_db_guest_fetch(uint64_t cursor,uint32_t rows,uint64_t *operation);
tw_db_status tw_db_guest_commit(uint64_t transaction,uint64_t *operation);
tw_db_status tw_db_guest_rollback(uint64_t transaction,uint64_t *operation);
tw_db_status tw_db_guest_close(uint64_t resource,uint64_t *operation);
#ifdef __cplusplus
}
#endif
#endif
