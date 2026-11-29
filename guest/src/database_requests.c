#include <turbodb/db.h>

/* Ordinary wasm32 C ABI. Only database_imports.c needs experimental-mv. */
static tw_db_status submit_request(tw_db_opcode code,uint64_t owner,
    const tw_db_writer *w,bool encoded,uint64_t *operation) {
    if(!encoded){*operation=0;return TW_DB_INVALID_REQUEST;}
    return tw_db_guest_submit(code,owner,w->data,w->size,operation);
}

static tw_db_status open_request(tw_db_opcode code,tw_db_bytes alias,
    uint8_t *scratch,size_t capacity,uint64_t *operation) {
    tw_db_writer w={scratch,capacity,0};
    bool encoded=tw_db_write_open_request(&w,alias);
    return submit_request(code,0,&w,encoded,operation);
}
tw_db_status tw_db_guest_open_sql(tw_db_bytes alias,uint8_t *scratch,size_t capacity,uint64_t *operation) {
    return open_request(TW_DB_OPEN_SQL,alias,scratch,capacity,operation);
}
tw_db_status tw_db_guest_open_redis(tw_db_bytes alias,uint8_t *scratch,size_t capacity,uint64_t *operation) {
    return open_request(TW_DB_OPEN_REDIS,alias,scratch,capacity,operation);
}
static tw_db_status sql_request(tw_db_opcode code,uint64_t owner,tw_db_bytes name,
    const tw_db_parameter *parameters,uint32_t count,uint8_t *scratch,size_t capacity,uint64_t *operation) {
    tw_db_writer w={scratch,capacity,0};
    bool encoded=tw_db_write_sql_request(&w,name,parameters,count);
    return submit_request(code,owner,&w,encoded,operation);
}
tw_db_status tw_db_guest_execute(uint64_t owner,tw_db_bytes name,const tw_db_parameter *parameters,
    uint32_t count,uint8_t *scratch,size_t capacity,uint64_t *operation) {
    return sql_request(TW_DB_EXECUTE,owner,name,parameters,count,scratch,capacity,operation);
}
tw_db_status tw_db_guest_query(uint64_t owner,tw_db_bytes name,const tw_db_parameter *parameters,
    uint32_t count,uint8_t *scratch,size_t capacity,uint64_t *operation) {
    return sql_request(TW_DB_QUERY,owner,name,parameters,count,scratch,capacity,operation);
}
tw_db_status tw_db_guest_redis(uint64_t owner,tw_db_redis_command command,const tw_db_bytes *arguments,
    uint32_t count,uint8_t *scratch,size_t capacity,uint64_t *operation) {
    tw_db_writer w={scratch,capacity,0};
    bool encoded=tw_db_write_redis_request(&w,command,arguments,count);
    return submit_request(TW_DB_REDIS_COMMAND,owner,&w,encoded,operation);
}
static tw_db_status u32_request(tw_db_opcode code,uint64_t owner,uint32_t value,uint64_t *operation) {
    uint8_t bytes[4];
    tw_db_writer w={bytes,sizeof bytes,0};
    bool encoded=tw_db_write_u32(&w,value);
    return submit_request(code,owner,&w,encoded,operation);
}
tw_db_status tw_db_guest_begin(uint64_t connection,uint32_t isolation,uint64_t *operation) {
    return u32_request(TW_DB_BEGIN,connection,isolation,operation);
}
tw_db_status tw_db_guest_fetch(uint64_t cursor,uint32_t rows,uint64_t *operation) {
    return u32_request(TW_DB_FETCH,cursor,rows,operation);
}
tw_db_status tw_db_guest_commit(uint64_t transaction,uint64_t *operation) {
    return tw_db_guest_submit(TW_DB_COMMIT,transaction,NULL,0,operation);
}
tw_db_status tw_db_guest_rollback(uint64_t transaction,uint64_t *operation) {
    return tw_db_guest_submit(TW_DB_ROLLBACK,transaction,NULL,0,operation);
}
tw_db_status tw_db_guest_close(uint64_t resource,uint64_t *operation) {
    return tw_db_guest_submit(TW_DB_CLOSE,resource,NULL,0,operation);
}
