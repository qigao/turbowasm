#include <turbodb/db.h>

/* Real readonly SQLite qualification, entered as a resumable guest. No CRT,
 * test-only imports, direct host DB access, or fabricated provider response. */
static const tw_db_bytes denied={(const uint8_t *)"secret",6};
static const tw_db_bytes readonly={(const uint8_t *)"readonly",8};
static const tw_db_bytes query={(const uint8_t *)"item.get",8};

#define CHECK(expr) do {if(!(expr))return __LINE__;} while(0)
static int terminal(uint64_t operation,uint64_t *size) {
    tw_db_operation_state state;tw_db_outcome outcome;
    CHECK(tw_db_guest_poll(operation,&state)==TW_DB_OK&&state==TW_DB_RUNNING);
    CHECK(tw_db_guest_await(operation,&state)==TW_DB_OK&&state==TW_DB_TERMINAL);
    CHECK(tw_db_guest_receipt(operation,&outcome,size)==TW_DB_OK&&outcome==TW_DB_SUCCESS);
    return 0;
}
static int close_resource(uint64_t resource) {
    uint64_t operation,size;
    CHECK(tw_db_guest_close(resource,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    return 0;
}
int qualify_database(void) {
    uint64_t operation=99,connection,cursor,size,copied;
    uint8_t bytes[112],scratch[64];
    CHECK(tw_db_guest_open_sql(readonly,scratch,1,&operation)==TW_DB_INVALID_REQUEST&&operation==0);
    CHECK(tw_db_guest_open_sql(denied,scratch,sizeof scratch,&operation)==TW_DB_DENIED&&operation==0);
    CHECK(tw_db_guest_open_sql(readonly,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_take(operation,&connection)==TW_DB_OK&&connection);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_cancel(operation)==TW_DB_INVALID_HANDLE);
    const tw_db_parameter id={.kind=TW_DB_I64,.as.i64=7};
    CHECK(tw_db_guest_query(connection,query,&id,1,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size>=16&&size<=sizeof bytes);
    CHECK(tw_db_guest_read(operation,0,bytes,16,&copied)==TW_DB_OK&&copied==16);
    CHECK(tw_db_guest_read(operation,16,bytes+16,(size_t)size-16,&copied)==TW_DB_OK&&copied==size-16);
    tw_db_reader metadata={bytes,(size_t)size};
    uint32_t columns,flags;
    uint64_t rows;
    CHECK(tw_db_read_u32(&metadata,&columns)&&columns==7);
    CHECK(tw_db_read_u32(&metadata,&flags)&&flags==1);
    CHECK(tw_db_read_u64(&metadata,&rows)&&rows==2);
    for(uint32_t i=0;i<columns;++i) {
        tw_db_bytes column;
        CHECK(tw_db_read_bytes(&metadata,64,&column)&&column.size);
        if(i==0)CHECK(column.size==2&&column.data[0]=='i'&&column.data[1]=='d');
    }
    CHECK(!metadata.remaining);
    CHECK(tw_db_guest_take(operation,&cursor)==TW_DB_OK&&cursor);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_fetch(cursor,1,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size>=34&&size<=sizeof bytes);
    CHECK(tw_db_guest_read(operation,0,bytes,17,&copied)==TW_DB_OK&&copied==17);
    CHECK(tw_db_guest_read(operation,17,bytes+17,(size_t)size-17,&copied)==TW_DB_OK&&copied==size-17);
    tw_db_reader page={bytes,(size_t)size};
    uint32_t count,eof;
    CHECK(tw_db_read_u32(&page,&count)&&count==1);
    CHECK(tw_db_read_u32(&page,&eof)&&eof==0);
    CHECK(tw_db_read_u32(&page,&columns)&&columns==7);
    tw_db_parameter value;
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_I64&&value.as.i64==7);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_BLOB&&value.as.bytes.size==4);
    CHECK(value.as.bytes.data[0]==0&&value.as.bytes.data[1]==0xff&&
        value.as.bytes.data[2]==0x61&&value.as.bytes.data[3]==0);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_NULL);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_BLOB&&!value.as.bytes.size);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_TEXT&&!value.as.bytes.size);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_F64&&value.as.f64==1.5);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_TEXT&&value.as.bytes.size==3);
    CHECK(value.as.bytes.data[0]==0xe4&&value.as.bytes.data[1]==0xb8&&value.as.bytes.data[2]==0xad&&!page.remaining);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(close_resource(cursor)==0);
    CHECK(close_resource(connection)==0);
    return 0;
}
/* The same compiled module is instantiated with the actual mixed provider
 * and its host-owned aliases. The SQL text and credentials never enter C. */
static const tw_db_bytes local_alias={(const uint8_t *)"local",5};
static const tw_db_bytes mysql_alias={(const uint8_t *)"mysql",5};
static const tw_db_bytes cache_alias={(const uint8_t *)"cache",5};
static const tw_db_bytes put_name={(const uint8_t *)"item.put",8};
static const uint8_t binary[]={0,0xff,'a',0};
static const uint8_t mixed_key[]={0,'c',':',0xff,'g'};
static const tw_db_bytes binary_value={binary,sizeof binary};
static const tw_db_bytes empty_value={NULL,0};
static const tw_db_bytes ok_value={(const uint8_t *)"OK",2};

static bool same_bytes(tw_db_bytes a,tw_db_bytes b) {
    if(a.size!=b.size)return false;
    for(size_t i=0;i<a.size;++i)if(a.data[i]!=b.data[i])return false;
    return true;
}

static int take_resource(uint64_t operation,uint64_t *resource) {
    uint64_t size;
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_take(operation,resource)==TW_DB_OK&&*resource);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    return 0;
}

static int read_success(uint64_t operation,uint8_t *bytes,size_t capacity,tw_db_reader *reader) {
    uint64_t size,copied;
    CHECK(terminal(operation,&size)==0&&size<=capacity);
    CHECK(tw_db_guest_read(operation,0,bytes,(size_t)size,&copied)==TW_DB_OK&&copied==size);
    reader->data=bytes;reader->remaining=(size_t)size;
    return 0;
}

static int insert_row(uint64_t owner,int64_t id) {
    tw_db_parameter params[2];
    params[0].kind=TW_DB_I64;params[0].as.i64=id;
    params[1].kind=TW_DB_BLOB;params[1].as.bytes=binary_value;
    uint8_t scratch[64],bytes[8];
    uint64_t operation,affected;
    tw_db_reader result;
    CHECK(tw_db_guest_execute(owner,put_name,params,2,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(read_success(operation,bytes,sizeof bytes,&result)==0);
    CHECK(tw_db_read_u64(&result,&affected)&&affected==1&&!result.remaining);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    return 0;
}

/* Query the actual SQL result snapshot. Even an empty snapshot is taken,
 * fetched to EOF and explicitly closed. */
static int query_blob(uint64_t owner,int64_t id,bool exists) {
    uint8_t scratch[64],bytes[128];
    const tw_db_parameter parameter={.kind=TW_DB_I64,.as.i64=id};
    uint64_t operation,cursor,rows;
    uint32_t columns,flags,count,eof;
    tw_db_reader result;
    CHECK(tw_db_guest_query(owner,query,&parameter,1,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(read_success(operation,bytes,sizeof bytes,&result)==0);
    CHECK(tw_db_read_u32(&result,&columns)&&columns==1);
    CHECK(tw_db_read_u32(&result,&flags)&&flags==(exists?1u:0u));
    CHECK(tw_db_read_u64(&result,&rows)&&rows==(exists?1u:0u));
    if(exists) {
        tw_db_bytes column;
        CHECK(tw_db_read_bytes(&result,64,&column)&&
            same_bytes(column,(tw_db_bytes){(const uint8_t *)"payload",7}));
    }
    CHECK(!result.remaining);
    CHECK(tw_db_guest_take(operation,&cursor)==TW_DB_OK&&cursor);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_fetch(cursor,1,&operation)==TW_DB_OK&&operation);
    CHECK(read_success(operation,bytes,sizeof bytes,&result)==0);
    CHECK(tw_db_read_u32(&result,&count)&&count==(exists?1u:0u));
    CHECK(tw_db_read_u32(&result,&eof)&&eof==1);
    if(exists) {
        tw_db_parameter value;
        CHECK(tw_db_read_u32(&result,&columns)&&columns==1);
        CHECK(tw_db_read_parameter(&result,64,&value)&&value.kind==TW_DB_BLOB&&
            same_bytes(value.as.bytes,binary_value));
    }
    CHECK(!result.remaining);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(close_resource(cursor)==0);
    return 0;
}

static int redis_result(uint64_t owner,tw_db_redis_command command,const tw_db_bytes *args,
    uint32_t count,tw_db_value_kind expected,tw_db_bytes data,int64_t number) {
    uint8_t scratch[64],bytes[128];
    uint64_t operation;
    tw_db_reader result;
    tw_db_parameter value;
    CHECK(tw_db_guest_redis(owner,command,args,count,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(read_success(operation,bytes,sizeof bytes,&result)==0);
    CHECK(tw_db_read_parameter(&result,64,&value)&&value.kind==expected&&!result.remaining);
    if(expected==TW_DB_BLOB||expected==TW_DB_TEXT)CHECK(same_bytes(value.as.bytes,data));
    if(expected==TW_DB_I64)CHECK(value.as.i64==number);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    return 0;
}

int qualify_mixed_database(void) {
    uint8_t scratch[64];
    uint64_t operation,sqlite,mysql,redis,tx,size;
    CHECK(tw_db_guest_open_sql(local_alias,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(take_resource(operation,&sqlite)==0);
    CHECK(tw_db_guest_open_sql(mysql_alias,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(take_resource(operation,&mysql)==0);
    CHECK(tw_db_guest_open_redis(cache_alias,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(take_resource(operation,&redis)==0);
    CHECK(sqlite!=mysql&&sqlite!=redis&&mysql!=redis);

    CHECK(tw_db_guest_begin(sqlite,TW_DB_ISOLATION_DEFAULT,&operation)==TW_DB_OK&&operation);
    CHECK(take_resource(operation,&tx)==0);
    CHECK(insert_row(tx,17)==0);
    CHECK(tw_db_guest_commit(tx,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_commit(tx,&operation)==TW_DB_INVALID_HANDLE&&!operation);
    CHECK(query_blob(sqlite,17,true)==0);

    CHECK(tw_db_guest_begin(sqlite,TW_DB_ISOLATION_DEFAULT,&operation)==TW_DB_OK&&operation);
    CHECK(take_resource(operation,&tx)==0);
    CHECK(insert_row(tx,18)==0);
    CHECK(tw_db_guest_rollback(tx,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_rollback(tx,&operation)==TW_DB_INVALID_HANDLE&&!operation);
    CHECK(query_blob(sqlite,18,false)==0);

    /* MySQL is the actual TLS SELECT-only alias; a typed write is denied
       before dispatch. Its committed fixture row is read through the
       identical SQL query/receipt/fetch API used for SQLite. */
    const tw_db_parameter id={.kind=TW_DB_I64,.as.i64=7};
    CHECK(tw_db_guest_execute(mysql,put_name,&id,1,scratch,sizeof scratch,&operation)==TW_DB_DENIED&&!operation);
    CHECK(tw_db_guest_query(redis,query,&id,1,scratch,sizeof scratch,&operation)==TW_DB_INVALID_HANDLE&&!operation);
    CHECK(query_blob(mysql,7,true)==0);

    tw_db_bytes args[2];
    args[0]=(tw_db_bytes){mixed_key,sizeof mixed_key};
    args[1]=binary_value;
    CHECK(tw_db_guest_redis(sqlite,TW_DB_GET,args,1,scratch,sizeof scratch,&operation)==TW_DB_INVALID_HANDLE&&!operation);
    CHECK(redis_result(redis,TW_DB_GET,args,1,TW_DB_NULL,empty_value,0)==0);
    CHECK(redis_result(redis,TW_DB_SET,args,2,TW_DB_TEXT,ok_value,0)==0);
    CHECK(redis_result(redis,TW_DB_GET,args,1,TW_DB_BLOB,binary_value,0)==0);
    args[1]=empty_value;
    CHECK(redis_result(redis,TW_DB_SET,args,2,TW_DB_TEXT,ok_value,0)==0);
    CHECK(redis_result(redis,TW_DB_GET,args,1,TW_DB_BLOB,empty_value,0)==0);
    CHECK(redis_result(redis,TW_DB_DEL,args,1,TW_DB_I64,empty_value,1)==0);
    CHECK(redis_result(redis,TW_DB_GET,args,1,TW_DB_NULL,empty_value,0)==0);

    CHECK(close_resource(redis)==0);
    CHECK(close_resource(mysql)==0);
    CHECK(close_resource(sqlite)==0);
    CHECK(tw_db_guest_close(redis,&operation)==TW_DB_INVALID_HANDLE&&!operation);
    return 0;
}

#undef CHECK
