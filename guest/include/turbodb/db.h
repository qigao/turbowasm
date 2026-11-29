#ifndef TURBOWASM_GUEST_DATABASE_H
#define TURBOWASM_GUEST_DATABASE_H
#include <database_types.h>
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
#ifdef __cplusplus
}
#endif
#endif
