#include "database_component.h"
#include "database_bridge_internal.h"
#include "component_api_internal.h"
#include "runtime_alloc.h"
#include <string.h>

typedef turbowasm_component_host_value host_value;
typedef const turbowasm_component_type_graph graph_t;
typedef turbowasm_component_type_ref type_ref;
enum { OPERATION_KIND=5 };
typedef enum action { SUBMIT, POLL, AWAIT, CANCEL, RECEIPT, TAKE, DATA } action;
typedef enum argument { NO_ARG, ALIAS, LEVEL, ROWS, SQL_PARAMS, REDIS_ARGS } argument;
typedef struct method {
    const char *iface,*name;
    uint32_t owner;
    action action;
    argument argument;
    tw_db_opcode opcode;
    uint32_t produced;
} method;

#define RES "turbodb:database/resources@0.1.0"
#define SQL "turbodb:database/sql@0.1.0"
#define REDIS "turbodb:database/redis@0.1.0"
#define METHOD(name,owner,act,arg,op,produced) {RES,"[method]" name,owner,act,arg,op,produced}
static const method methods[]={
    {SQL,"open",0,SUBMIT,ALIAS,TW_DB_OPEN_SQL,OPERATION_KIND},
    {REDIS,"open",0,SUBMIT,ALIAS,TW_DB_OPEN_REDIS,OPERATION_KIND},
    METHOD("operation.poll",OPERATION_KIND,POLL,NO_ARG,0,0),
    METHOD("operation.await",OPERATION_KIND,AWAIT,NO_ARG,0,0),
    METHOD("operation.cancel",OPERATION_KIND,CANCEL,NO_ARG,0,0),
    METHOD("operation.receipt",OPERATION_KIND,RECEIPT,NO_ARG,0,0),
    METHOD("operation.affected-rows",OPERATION_KIND,DATA,NO_ARG,TW_DB_EXECUTE,0),
    METHOD("operation.metadata",OPERATION_KIND,DATA,NO_ARG,TW_DB_QUERY,0),
    METHOD("operation.page",OPERATION_KIND,DATA,NO_ARG,TW_DB_FETCH,0),
    METHOD("operation.redis-value",OPERATION_KIND,DATA,NO_ARG,TW_DB_REDIS_COMMAND,0),
    METHOD("operation.take-sql",OPERATION_KIND,TAKE,NO_ARG,TW_DB_OPEN_SQL,TW_DB_SQL),
    METHOD("operation.take-redis",OPERATION_KIND,TAKE,NO_ARG,TW_DB_OPEN_REDIS,TW_DB_REDIS),
    METHOD("operation.take-transaction",OPERATION_KIND,TAKE,NO_ARG,TW_DB_BEGIN,TW_DB_TRANSACTION),
    METHOD("operation.take-cursor",OPERATION_KIND,TAKE,NO_ARG,TW_DB_QUERY,TW_DB_CURSOR),
    METHOD("sql-connection.begin",TW_DB_SQL,SUBMIT,LEVEL,TW_DB_BEGIN,OPERATION_KIND),
    METHOD("sql-connection.execute",TW_DB_SQL,SUBMIT,SQL_PARAMS,TW_DB_EXECUTE,OPERATION_KIND),
    METHOD("sql-connection.query",TW_DB_SQL,SUBMIT,SQL_PARAMS,TW_DB_QUERY,OPERATION_KIND),
    METHOD("transaction.execute",TW_DB_TRANSACTION,SUBMIT,SQL_PARAMS,TW_DB_EXECUTE,OPERATION_KIND),
    METHOD("transaction.query",TW_DB_TRANSACTION,SUBMIT,SQL_PARAMS,TW_DB_QUERY,OPERATION_KIND),
    METHOD("redis-connection.command",TW_DB_REDIS,SUBMIT,REDIS_ARGS,TW_DB_REDIS_COMMAND,OPERATION_KIND),
    METHOD("sql-connection.close",TW_DB_SQL,SUBMIT,NO_ARG,TW_DB_CLOSE,OPERATION_KIND),
    METHOD("transaction.commit",TW_DB_TRANSACTION,SUBMIT,NO_ARG,TW_DB_COMMIT,OPERATION_KIND),
    METHOD("transaction.rollback",TW_DB_TRANSACTION,SUBMIT,NO_ARG,TW_DB_ROLLBACK,OPERATION_KIND),
    METHOD("transaction.close",TW_DB_TRANSACTION,SUBMIT,NO_ARG,TW_DB_CLOSE,OPERATION_KIND),
    METHOD("cursor.fetch",TW_DB_CURSOR,SUBMIT,ROWS,TW_DB_FETCH,OPERATION_KIND),
    METHOD("cursor.close",TW_DB_CURSOR,SUBMIT,NO_ARG,TW_DB_CLOSE,OPERATION_KIND),
    METHOD("redis-connection.close",TW_DB_REDIS,SUBMIT,NO_ARG,TW_DB_CLOSE,OPERATION_KIND),
};
#undef METHOD

static const char *const status_labels[]={"invalid-request","denied","invalid-handle","limit",
    "unsupported","pending","wrong-state","busy","out-of-memory"};
static const char *const state_labels[]={"admitted","running","cancel-requested","terminal"};
static const char *const outcome_labels[]={"success","failed-no-effect","cancelled-no-effect","unknown"};
static const char *const isolation_labels[]={"default","read-uncommitted","read-committed",
    "repeatable-read","serializable"};
static const char *const redis_labels[]={"get","set","del","exists","hget","hset"};

static bool name_is(turbowasm_component_name name,const char *expected) {
    size_t n=strlen(expected);
    return name.size==n&&memcmp(name.bytes,expected,n)==0;
}
static const method *find_method(turbowasm_component_name iface,turbowasm_component_name name) {
    for(size_t i=0;i<sizeof methods/sizeof methods[0];++i)
        if(name_is(iface,methods[i].iface)&&name_is(name,methods[i].name))return &methods[i];
    return NULL;
}
static uint32_t resource_kind(void *context,turbowasm_component_name iface,turbowasm_component_name name) {
    (void)context;
    if(!name_is(iface,RES))return 0u;
    if(name_is(name,"sql-connection"))return TW_DB_SQL;
    if(name_is(name,"redis-connection"))return TW_DB_REDIS;
    if(name_is(name,"transaction"))return TW_DB_TRANSACTION;
    if(name_is(name,"cursor"))return TW_DB_CURSOR;
    if(name_is(name,"operation"))return OPERATION_KIND;
    return 0u;
}
static bool shape(graph_t *g,type_ref r,turbowasm_component_type_kind kind,uint32_t count) {
    turbowasm_component_import_type_info info;
    return turbowasm_component_import_type_get(g,r,&info)&&info.kind==kind&&info.child_count==count;
}
static bool enum_shape(graph_t *g,type_ref r,const char *const *labels,uint32_t count) {
    if(!shape(g,r,TURBOWASM_COMPONENT_TYPE_ENUM,count))return false;
    for(uint32_t i=0;i<count;++i) {
        turbowasm_component_import_type_child c;
        if(!turbowasm_component_import_type_child_get(g,r,i,&c)||c.has_type||!name_is(c.name,labels[i]))return false;
    }
    return true;
}
#define ENUM(g,r,labels) enum_shape(g,r,labels,(uint32_t)(sizeof labels/sizeof labels[0]))
static bool error_shape(graph_t *g,type_ref r) {
    turbowasm_component_import_type_child a,b;
    return shape(g,r,TURBOWASM_COMPONENT_TYPE_VARIANT,2)&&
        turbowasm_component_import_type_child_get(g,r,0,&a)&&a.has_type&&name_is(a.name,"admission")&&
        ENUM(g,a.type,status_labels)&&
        turbowasm_component_import_type_child_get(g,r,1,&b)&&b.has_type&&name_is(b.name,"execution")&&
        ENUM(g,b.type,outcome_labels);
}
static bool receipt_shape(graph_t *g,type_ref r) {
    turbowasm_component_import_type_child a,b;
    return shape(g,r,TURBOWASM_COMPONENT_TYPE_RECORD,2)&&
        turbowasm_component_import_type_child_get(g,r,0,&a)&&a.has_type&&name_is(a.name,"outcome")&&
        ENUM(g,a.type,outcome_labels)&&
        turbowasm_component_import_type_child_get(g,r,1,&b)&&b.has_type&&name_is(b.name,"byte-count")&&
        shape(g,b.type,TURBOWASM_COMPONENT_TYPE_U64,0);
}
static bool child_type(graph_t *g,type_ref r,uint32_t i,const char *name,type_ref *out) {
    turbowasm_component_import_type_child child;
    if(!turbowasm_component_import_type_child_get(g,r,i,&child)||!child.has_type||
        (name!=NULL&&!name_is(child.name,name)))return false;
    *out=child.type;
    return true;
}
static bool list_element(graph_t *g,type_ref r,type_ref *out) {
    return shape(g,r,TURBOWASM_COMPONENT_TYPE_LIST,1)&&child_type(g,r,0,NULL,out);
}
static bool bytes_shape(graph_t *g,type_ref r) {
    type_ref element;
    return list_element(g,r,&element)&&shape(g,element,TURBOWASM_COMPONENT_TYPE_U8,0);
}
static bool value_shape(graph_t *g,type_ref r) {
    static const char *const names[]={"null","boolean","signed","unsigned","floating","text","blob"};
    static const turbowasm_component_type_kind kinds[]={TURBOWASM_COMPONENT_TYPE_UNDEFINED,
        TURBOWASM_COMPONENT_TYPE_BOOL,TURBOWASM_COMPONENT_TYPE_S64,TURBOWASM_COMPONENT_TYPE_U64,
        TURBOWASM_COMPONENT_TYPE_F64,TURBOWASM_COMPONENT_TYPE_STRING,TURBOWASM_COMPONENT_TYPE_LIST};
    if(!shape(g,r,TURBOWASM_COMPONENT_TYPE_VARIANT,7))return false;
    for(uint32_t i=0;i<7;++i) {
        turbowasm_component_import_type_child c;
        if(!turbowasm_component_import_type_child_get(g,r,i,&c)||!name_is(c.name,names[i])||
            c.has_type!=(i!=TW_DB_NULL))return false;
        if(i==TW_DB_NULL)continue;
        if(i==TW_DB_BLOB) { if(!bytes_shape(g,c.type))return false; }
        else if(!shape(g,c.type,kinds[i],0))return false;
    }
    return true;
}
static bool data_shape(graph_t *g,type_ref r,tw_db_opcode opcode) {
    type_ref a,b,c,element;
    switch(opcode) {
    case TW_DB_EXECUTE:return shape(g,r,TURBOWASM_COMPONENT_TYPE_U64,0);
    case TW_DB_REDIS_COMMAND:return value_shape(g,r);
    case TW_DB_QUERY:
        return shape(g,r,TURBOWASM_COMPONENT_TYPE_RECORD,3)&&
            child_type(g,r,0,"column-count",&a)&&shape(g,a,TURBOWASM_COMPONENT_TYPE_U32,0)&&
            child_type(g,r,1,"column-names",&b)&&shape(g,b,TURBOWASM_COMPONENT_TYPE_OPTION,1)&&
            child_type(g,b,0,NULL,&element)&&list_element(g,element,&a)&&shape(g,a,TURBOWASM_COMPONENT_TYPE_STRING,0)&&
            child_type(g,r,2,"row-count",&c)&&shape(g,c,TURBOWASM_COMPONENT_TYPE_U64,0);
    case TW_DB_FETCH:
        return shape(g,r,TURBOWASM_COMPONENT_TYPE_RECORD,2)&&
            child_type(g,r,0,"rows",&a)&&list_element(g,a,&b)&&list_element(g,b,&element)&&value_shape(g,element)&&
            child_type(g,r,1,"eof",&c)&&shape(g,c,TURBOWASM_COMPONENT_TYPE_BOOL,0);
    default:return false;
    }
}
static bool data_error(const method *m) { return m->action==TAKE||m->action==DATA; }

static bool handle_shape(graph_t *g,type_ref r,const void *context,turbowasm_component_type_kind kind,uint32_t resource) {
    return shape(g,r,kind,1)&&turbowasm_component_import_resource_type_kind(g,r,context)==resource;
}
static bool can_bind(void *context,turbowasm_component_name iface,turbowasm_component_name name,
    graph_t *g,turbowasm_component_type_id type) {
    const method *m=find_method(iface,name);
    turbowasm_component_import_signature sig;
    turbowasm_component_import_type_child ok,error;
    if(!m||!turbowasm_component_import_signature_get(g,type,&sig)||sig.is_async||!sig.has_result||
        sig.parameter_count!=(uint32_t)(m->owner!=0)+(m->argument==NO_ARG?0u:
            (m->argument==SQL_PARAMS||m->argument==REDIS_ARGS?2u:1u)))return false;
    if(m->owner&&!handle_shape(g,sig.parameters[0],context,TURBOWASM_COMPONENT_TYPE_BORROW,m->owner))return false;
    if(m->argument!=NO_ARG) {
        type_ref r=sig.parameters[m->owner!=0];
        if(m->argument==ALIAS&&!shape(g,r,TURBOWASM_COMPONENT_TYPE_STRING,0))return false;
        if(m->argument==LEVEL&&!ENUM(g,r,isolation_labels))return false;
        if(m->argument==ROWS&&!shape(g,r,TURBOWASM_COMPONENT_TYPE_U32,0))return false;
        if(m->argument==SQL_PARAMS||m->argument==REDIS_ARGS) {
            type_ref element;
            if(!list_element(g,sig.parameters[2],&element))return false;
            if(m->argument==SQL_PARAMS) {
                if(!shape(g,r,TURBOWASM_COMPONENT_TYPE_STRING,0)||!value_shape(g,element))return false;
            } else if(!ENUM(g,r,redis_labels)||!bytes_shape(g,element))return false;
        }
    }
    if(!shape(g,sig.result,TURBOWASM_COMPONENT_TYPE_RESULT,2)||
        !turbowasm_component_import_type_child_get(g,sig.result,0,&ok)||
        !turbowasm_component_import_type_child_get(g,sig.result,1,&error)||!error.has_type||
        (data_error(m)?!error_shape(g,error.type):!ENUM(g,error.type,status_labels)))return false;
    switch(m->action) {
    case SUBMIT:case TAKE:return ok.has_type&&handle_shape(g,ok.type,context,TURBOWASM_COMPONENT_TYPE_OWN,m->produced);
    case POLL:case AWAIT:return ok.has_type&&ENUM(g,ok.type,state_labels);
    case CANCEL:return !ok.has_type;
    case RECEIPT:return ok.has_type&&receipt_shape(g,ok.type);
    case DATA:return ok.has_type&&data_shape(g,ok.type,m->opcode);
    }
    return false;
}
#undef ENUM

static turbowasm_status resource_check(void *context,uint32_t kind,uint32_t handle) {
    tw_db_bridge *bridge=context;bridge_impl *p=bridge->impl;
    if(!p->bound||p->detached)return TURBOWASM_TRAPPED;
    tw_db_opcode opcode;
    tw_db_status s=kind==OPERATION_KIND?tw_db_manager_operation_opcode(&p->manager,handle,&opcode):
        tw_db_manager_check_resource(&p->manager,handle,(tw_db_kind)kind);
    return s==TW_DB_OK?TURBOWASM_OK:TURBOWASM_TRAPPED;
}
static turbowasm_status resource_drop(void *context,uint32_t kind,uint32_t handle) {
    tw_db_bridge *bridge=context;bridge_impl *p=bridge->impl;
    tw_db_status s=kind==OPERATION_KIND?tw_db_manager_relinquish_operation(&p->manager,handle):
        tw_db_manager_relinquish_resource(&p->manager,handle,(tw_db_kind)kind);
    return s==TW_DB_OK?TURBOWASM_OK:TURBOWASM_TRAPPED;
}
static host_value enum_value(uint32_t index) {
    return (host_value){.kind=TURBOWASM_COMPONENT_HOST_ENUM,.as.enum_index=index};
}
static turbowasm_status result_value(graph_t *g,turbowasm_component_type_id type,
    turbowasm_component_value *out,bool error,host_value *value) {
    host_value result={.kind=TURBOWASM_COMPONENT_HOST_RESULT,.as.result={(uint32_t)error,value}};
    return turbowasm_component_import_result_set(g,type,out,&result);
}
static turbowasm_status result_error(graph_t *g,turbowasm_component_type_id type,
    turbowasm_component_value *out,const method *m,tw_db_status status,tw_db_outcome outcome) {
    host_value label=enum_value(status!=TW_DB_OK?(uint32_t)status-1u:(uint32_t)outcome-1u);
    host_value err={.kind=TURBOWASM_COMPONENT_HOST_VARIANT,.as.variant={status==TW_DB_OK?1u:0u,&label}};
    return result_value(g,type,out,true,data_error(m)?&err:&label);
}
static turbowasm_status publish(tw_db_bridge *bridge,graph_t *g,turbowasm_component_type_id type,
    turbowasm_component_value *out,uint32_t kind,uint64_t token) {
    /* Reservation enforces the ceiling before any provider effect. */
    if(token>UINT32_MAX||token==0)return TURBOWASM_INVALID_ARGUMENT;
    turbowasm_status status=turbowasm_component_import_result_own(g,type,out,bridge,kind,(uint32_t)token);
    if(status!=TURBOWASM_OK) {
        /* Setter failure leaves ownership here; publication failure after
           setter success is handled by canonical rollback calling drop. */
        turbowasm_status dropped=resource_drop(bridge,kind,(uint32_t)token);
        if(dropped!=TURBOWASM_OK)return dropped;
    }
    return status;
}

/* Canonical list<u8> is a sequence of typed cells, not packed storage.
 * Snapshot blobs into one temporary bounded byte buffer; the shared codec
 * remains the only wire writer. */
typedef struct request_bytes {
    uint8_t *data;
    size_t capacity,used;
} request_bytes;

static tw_db_status copy_byte_list(const turbowasm_component_value *value,request_bytes *storage,tw_db_bytes *out) {
    uint64_t count;
    if(!turbowasm_component_import_sequence_size(value,&count))return TW_DB_INVALID_REQUEST;
    if(count>storage->capacity-storage->used)return TW_DB_LIMIT;
    if(!count){*out=(tw_db_bytes){NULL,0};return TW_DB_OK;}
    if(!storage->data) {
        storage->data=turbowasm_rt_malloc(storage->capacity);
        if(!storage->data)return TW_DB_OUT_OF_MEMORY;
    }
    uint8_t *dst=storage->data+storage->used;
    for(size_t i=0;i<(size_t)count;++i) {
        host_value byte={0};
        if(turbowasm_component_import_scalar_get(turbowasm_component_import_sequence_at(value,i),&byte)!=TURBOWASM_OK||
            byte.kind!=TURBOWASM_COMPONENT_HOST_U8)return TW_DB_INVALID_REQUEST;
        dst[i]=byte.as.u8;
    }
    storage->used+=(size_t)count;
    *out=(tw_db_bytes){dst,(size_t)count};
    return TW_DB_OK;
}

static tw_db_status read_argument(const turbowasm_component_value *value,request_bytes *storage,tw_db_parameter *out) {
    uint32_t tag;
    const turbowasm_component_value *payload;
    host_value scalar={0};
    if(!turbowasm_component_import_variant_get(value,&tag,&payload)||tag>TW_DB_BLOB)return TW_DB_INVALID_REQUEST;
    out->kind=(tw_db_value_kind)tag;
    if(tag==TW_DB_NULL)return payload==NULL?TW_DB_OK:TW_DB_INVALID_REQUEST;
    if(tag==TW_DB_BLOB)return copy_byte_list(payload,storage,&out->as.bytes);
    if(tag==TW_DB_TEXT)return turbowasm_component_import_string_get(payload,&out->as.bytes.data,&out->as.bytes.size)?
        TW_DB_OK:TW_DB_INVALID_REQUEST;
    if(turbowasm_component_import_scalar_get(payload,&scalar)!=TURBOWASM_OK)return TW_DB_INVALID_REQUEST;
    switch(tag) {
    case TW_DB_BOOL:out->as.boolean=scalar.as.boolean;break;
    case TW_DB_I64:out->as.i64=scalar.as.s64;break;
    case TW_DB_U64:out->as.u64=scalar.as.u64;break;
    case TW_DB_F64:out->as.f64=scalar.as.f64;break;
    default:return TW_DB_INVALID_REQUEST;
    }
    return TW_DB_OK;
}

static tw_db_status encode_arguments(tw_db_writer *writer,const method *m,
    const turbowasm_component_value *first,const turbowasm_component_value *list) {
    uint64_t count;
    if(!turbowasm_component_import_sequence_size(list,&count))return TW_DB_INVALID_REQUEST;
    request_bytes storage={.capacity=writer->capacity};
    tw_db_status status=TW_DB_OK;
    if(m->argument==SQL_PARAMS) {
        tw_db_bytes statement;
        if(!turbowasm_component_import_string_get(first,&statement.data,&statement.size)||
            !tw_db_name_valid(statement))return TW_DB_INVALID_REQUEST;
        /* Each wire value has at least a tag and a u32 length. Bound the
           temporary descriptor array before allocation. */
        if(count>UINT32_MAX||count>writer->capacity/5u||count>SIZE_MAX/sizeof(tw_db_parameter))
            return TW_DB_LIMIT;
        tw_db_parameter *params=count?turbowasm_rt_calloc((size_t)count,sizeof(*params)):NULL;
        if(count&&!params)return TW_DB_OUT_OF_MEMORY;
        for(size_t i=0;i<(size_t)count&&status==TW_DB_OK;++i)
            status=read_argument(turbowasm_component_import_sequence_at(list,i),&storage,&params[i]);
        if(status==TW_DB_OK&&!tw_db_write_sql_request(writer,statement,params,(uint32_t)count))status=TW_DB_LIMIT;
        turbowasm_rt_free(params);
    } else {
        host_value cmd={0};
        if(turbowasm_component_import_scalar_get(first,&cmd)!=TURBOWASM_OK||
            cmd.kind!=TURBOWASM_COMPONENT_HOST_ENUM||cmd.as.enum_index>=TW_DB_HSET)return TW_DB_INVALID_REQUEST;
        tw_db_redis_command command=(tw_db_redis_command)(cmd.as.enum_index+1u);
        tw_db_bytes args[3]={{0}};
        if(count!=tw_db_redis_arity((uint32_t)command))return TW_DB_INVALID_REQUEST;
        for(size_t i=0;i<(size_t)count&&status==TW_DB_OK;++i)
            status=copy_byte_list(turbowasm_component_import_sequence_at(list,i),&storage,&args[i]);
        if(status==TW_DB_OK) {
            if(!args[0].size)status=TW_DB_INVALID_REQUEST;
            else if(!tw_db_write_redis_request(writer,command,args,(uint32_t)count))status=TW_DB_LIMIT;
        }
    }
    if(storage.data) {
        memset(storage.data,0,storage.used);
        turbowasm_rt_free(storage.data);
    }
    return status;
}

/* Temporary public-value views borrow receipt strings from bridge scratch.
 * Arrays/payload cells are bounded by actual receipt bytes, allocated using
 * the active Runtime allocator, then all released after result_set copies
 * the typed tree. No persistent data store or alternate result codec. */
typedef struct value_block {
    struct value_block *next;
    host_value cells[];
} value_block;
typedef struct result_builder { value_block *blocks; } result_builder;

static host_value *cells(result_builder *builder,size_t count) {
    if(!count||count>(SIZE_MAX-sizeof(value_block))/sizeof(host_value))return NULL;
    value_block *block=turbowasm_rt_calloc(1,sizeof(*block)+count*sizeof(host_value));
    if(!block)return NULL;
    block->next=builder->blocks;builder->blocks=block;
    return block->cells;
}
static void free_cells(result_builder *builder) {
    while(builder->blocks) {
        value_block *block=builder->blocks;builder->blocks=block->next;turbowasm_rt_free(block);
    }
}
static turbowasm_status list_value(result_builder *builder,host_value *out,size_t count) {
    host_value *items=count?cells(builder,count):NULL;
    if(count&&!items)return TURBOWASM_OUT_OF_MEMORY;
    *out=(host_value){.kind=TURBOWASM_COMPONENT_HOST_LIST,.as.list={items,count}};
    return TURBOWASM_OK;
}
static host_value text_value(tw_db_bytes bytes) {
    return (host_value){.kind=TURBOWASM_COMPONENT_HOST_STRING,
        .as.string={(uint8_t *)bytes.data,bytes.size}};
}
static turbowasm_status decode_parameter(result_builder *builder,tw_db_reader *reader,host_value *out) {
    tw_db_parameter parameter;
    if(!tw_db_read_parameter(reader,UINT32_MAX,&parameter))return TURBOWASM_INVALID_ARGUMENT;
    host_value *payload=parameter.kind==TW_DB_NULL?NULL:cells(builder,1);
    if(parameter.kind!=TW_DB_NULL&&!payload)return TURBOWASM_OUT_OF_MEMORY;
    *out=(host_value){.kind=TURBOWASM_COMPONENT_HOST_VARIANT,.as.variant={(uint32_t)parameter.kind,payload}};
    switch(parameter.kind) {
    case TW_DB_NULL:break;
    case TW_DB_BOOL:*payload=(host_value){.kind=TURBOWASM_COMPONENT_HOST_BOOL,.as.boolean=parameter.as.boolean};break;
    case TW_DB_I64:*payload=(host_value){.kind=TURBOWASM_COMPONENT_HOST_S64,.as.s64=parameter.as.i64};break;
    case TW_DB_U64:*payload=(host_value){.kind=TURBOWASM_COMPONENT_HOST_U64,.as.u64=parameter.as.u64};break;
    case TW_DB_F64:*payload=(host_value){.kind=TURBOWASM_COMPONENT_HOST_F64,.as.f64=parameter.as.f64};break;
    case TW_DB_TEXT:*payload=text_value(parameter.as.bytes);break;
    case TW_DB_BLOB:{
        turbowasm_status status=list_value(builder,payload,parameter.as.bytes.size);
        if(status!=TURBOWASM_OK)return status;
        for(size_t i=0;i<parameter.as.bytes.size;++i)
            payload->as.list.items[i]=(host_value){.kind=TURBOWASM_COMPONENT_HOST_U8,.as.u8=parameter.as.bytes.data[i]};
        break;
    }
    default:return TURBOWASM_INVALID_ARGUMENT;
    }
    return TURBOWASM_OK;
}

static turbowasm_status decode_data(result_builder *builder,tw_db_opcode opcode,tw_db_reader *reader,host_value *out) {
    uint32_t count,flag;
    uint64_t number;
    turbowasm_status status;
    switch(opcode) {
    case TW_DB_EXECUTE:
        if(!tw_db_read_u64(reader,&number))return TURBOWASM_INVALID_ARGUMENT;
        *out=(host_value){.kind=TURBOWASM_COMPONENT_HOST_U64,.as.u64=number};
        return TURBOWASM_OK;
    case TW_DB_REDIS_COMMAND:return decode_parameter(builder,reader,out);
    case TW_DB_QUERY:{
        if(!tw_db_read_u32(reader,&count)||!count||!tw_db_read_u32(reader,&flag)||flag>1||
            !tw_db_read_u64(reader,&number)||flag!=(uint32_t)(number!=0)||
            (flag&&count>reader->remaining/4u))return TURBOWASM_INVALID_ARGUMENT;
        host_value *fields=cells(builder,3);
        if(!fields)return TURBOWASM_OUT_OF_MEMORY;
        *out=(host_value){.kind=TURBOWASM_COMPONENT_HOST_RECORD,.as.record={fields,3}};
        fields[0]=(host_value){.kind=TURBOWASM_COMPONENT_HOST_U32,.as.u32=count};
        fields[1]=(host_value){.kind=TURBOWASM_COMPONENT_HOST_OPTION,.as.option={flag,NULL}};
        fields[2]=(host_value){.kind=TURBOWASM_COMPONENT_HOST_U64,.as.u64=number};
        if(flag) {
            host_value *names=cells(builder,1);
            if(!names)return TURBOWASM_OUT_OF_MEMORY;
            fields[1].as.option.payload=names;
            status=list_value(builder,names,count);
            if(status!=TURBOWASM_OK)return status;
            for(uint32_t i=0;i<count;++i) {
                tw_db_bytes name;
                if(!tw_db_read_bytes(reader,UINT32_MAX,&name))return TURBOWASM_INVALID_ARGUMENT;
                names->as.list.items[i]=text_value(name);
            }
        }
        return TURBOWASM_OK;
    }
    case TW_DB_FETCH:{
        if(!tw_db_read_u32(reader,&count)||!tw_db_read_u32(reader,&flag)||flag>1||
            (!count&&!flag)||count>reader->remaining/4u)return TURBOWASM_INVALID_ARGUMENT;
        host_value *fields=cells(builder,2);
        if(!fields)return TURBOWASM_OUT_OF_MEMORY;
        *out=(host_value){.kind=TURBOWASM_COMPONENT_HOST_RECORD,.as.record={fields,2}};
        status=list_value(builder,&fields[0],count);
        if(status!=TURBOWASM_OK)return status;
        fields[1]=(host_value){.kind=TURBOWASM_COMPONENT_HOST_BOOL,.as.boolean=flag!=0};
        uint32_t columns=0;
        for(uint32_t i=0;i<count;++i) {
            uint32_t n;
            if(!tw_db_read_u32(reader,&n)||!n||n>reader->remaining/5u||(i&&n!=columns))
                return TURBOWASM_INVALID_ARGUMENT;
            columns=n;
            host_value *row=&fields[0].as.list.items[i];
            status=list_value(builder,row,n);
            if(status!=TURBOWASM_OK)return status;
            for(uint32_t j=0;j<n;++j) {
                status=decode_parameter(builder,reader,&row->as.list.items[j]);
                if(status!=TURBOWASM_OK)return status;
            }
        }
        return TURBOWASM_OK;
    }
    default:return TURBOWASM_INVALID_ARGUMENT;
    }
}

static turbowasm_status typed_receipt(bridge_impl *p,uint32_t operation,const method *m,
    graph_t *g,turbowasm_component_type_id type,turbowasm_component_value *out) {
    tw_db_opcode opcode;
    tw_db_status db=tw_db_manager_operation_opcode(&p->manager,operation,&opcode);
    if(db!=TW_DB_OK)return result_error(g,type,out,m,db,0);
    if(opcode!=m->opcode)return result_error(g,type,out,m,TW_DB_WRONG_STATE,0);
    tw_db_receipt receipt;
    db=tw_db_manager_receipt(&p->manager,operation,&receipt);
    if(db!=TW_DB_OK)return result_error(g,type,out,m,db,0);
    if(receipt.outcome!=TW_DB_SUCCESS)return result_error(g,type,out,m,TW_DB_OK,receipt.outcome);
    size_t copied=0;
    db=tw_db_manager_read(&p->manager,operation,0,p->scratch,p->result_capacity,&copied);
    if(db!=TW_DB_OK)return result_error(g,type,out,m,db,0);
    result_builder builder={0};
    tw_db_reader reader={p->scratch,copied};
    host_value value={0};
    turbowasm_status status=copied==receipt.size?decode_data(&builder,opcode,&reader,&value):TURBOWASM_INVALID_ARGUMENT;
    if(status==TURBOWASM_OK)status=reader.remaining?TURBOWASM_INVALID_ARGUMENT:result_value(g,type,out,false,&value);
    free_cells(&builder);
    if(copied)memset(p->scratch,0,copied);
    /* Invalid successful native receipts are producer errors, not a new
       invented database outcome. Propagate directly, never retry. */
    return status;
}

static turbowasm_status invoke(void *context,turbowasm_host_call *call,
    turbowasm_component_name iface,turbowasm_component_name name,graph_t *g,
    turbowasm_component_type_id type,const turbowasm_component_value *args,size_t count,
    turbowasm_component_value *out,turbowasm_trap *trap) {
    tw_db_bridge *bridge=context;bridge_impl *p=bridge->impl;
    const method *m=find_method(iface,name);
    *trap=TURBOWASM_TRAP_NONE;
    if(!m)return TURBOWASM_LINK_ERROR;
    const turbowasm_component_instance_public_impl *instance=p->instance_identity;
    if(!p->bound||p->stopped||p->detached||!g->view||g->view->exec!=&instance->exec)
        return result_error(g,type,out,m,TW_DB_DENIED,0);
    uint32_t owner=0;
    if(m->owner) {
        turbowasm_status s=turbowasm_component_import_borrow_get(g,
            turbowasm_component_import_argument_at(args,count,0),bridge,m->owner,&owner);
        if(s!=TURBOWASM_OK)return s;
    }
    tw_db_status db;
    switch(m->action) {
    case SUBMIT:{
        tw_db_writer writer={p->scratch,p->request_capacity,0};
        const turbowasm_component_value *arg=turbowasm_component_import_argument_at(args,count,m->owner!=0);
        if(m->argument==ALIAS) {
            tw_db_bytes alias;
            if(!turbowasm_component_import_string_get(arg,&alias.data,&alias.size))return TURBOWASM_TYPE_MISMATCH;
            if(!tw_db_name_valid(alias))return result_error(g,type,out,m,TW_DB_INVALID_REQUEST,0);
            if(!tw_db_write_open_request(&writer,alias))return result_error(g,type,out,m,TW_DB_LIMIT,0);
        } else if(m->argument==SQL_PARAMS||m->argument==REDIS_ARGS) {
            db=encode_arguments(&writer,m,arg,turbowasm_component_import_argument_at(args,count,2));
            if(db!=TW_DB_OK) {
                memset(writer.data,0,writer.capacity);
                return result_error(g,type,out,m,db,0);
            }
        } else if(m->argument!=NO_ARG) {
            host_value scalar={0};
            turbowasm_status status=turbowasm_component_import_scalar_get(arg,&scalar);
            if(status!=TURBOWASM_OK)return status;
            uint32_t n=m->argument==LEVEL?scalar.as.enum_index:scalar.as.u32;
            if(!tw_db_write_u32(&writer,n))return result_error(g,type,out,m,TW_DB_LIMIT,0);
        }
        uint64_t op=0;
        turbowasm_status status=tw_db_bridge_submit_request(bridge,owner,m->opcode,writer.data,writer.size,&op,&db);
        if(writer.size)memset(writer.data,0,writer.size);
        if(status!=TURBOWASM_OK)return status;
        return db==TW_DB_OK?publish(bridge,g,type,out,OPERATION_KIND,op):
            result_error(g,type,out,m,db,0);
    }
    case POLL:case AWAIT:{
        tw_db_operation_state state=0;
        if(m->action==POLL)db=tw_db_manager_poll(&p->manager,owner,&state);
        else {
            turbowasm_status status=tw_db_bridge_await_request(bridge,call,owner,&state,&db);
            if(status!=TURBOWASM_OK)return status;
        }
        if(db!=TW_DB_OK)return result_error(g,type,out,m,db,0);
        host_value value=enum_value((uint32_t)state-1u);
        return result_value(g,type,out,false,&value);
    }
    case CANCEL:
        db=tw_db_bridge_cancel_request(bridge,owner);
        return db==TW_DB_OK?result_value(g,type,out,false,NULL):result_error(g,type,out,m,db,0);
    case RECEIPT:{
        tw_db_receipt rec;
        db=tw_db_manager_receipt(&p->manager,owner,&rec);
        if(db!=TW_DB_OK)return result_error(g,type,out,m,db,0);
        host_value fields[]={enum_value((uint32_t)rec.outcome-1u),
            {.kind=TURBOWASM_COMPONENT_HOST_U64,.as.u64=rec.size}};
        host_value value={.kind=TURBOWASM_COMPONENT_HOST_RECORD,.as.record={fields,2}};
        return result_value(g,type,out,false,&value);
    }
    case DATA:return typed_receipt(p,owner,m,g,type,out);
    case TAKE:{
        tw_db_opcode opcode;
        tw_db_receipt rec;
        db=tw_db_manager_operation_opcode(&p->manager,owner,&opcode);
        if(db!=TW_DB_OK)return result_error(g,type,out,m,db,0);
        if(opcode!=m->opcode)return result_error(g,type,out,m,TW_DB_WRONG_STATE,0);
        db=tw_db_manager_receipt(&p->manager,owner,&rec);
        if(db!=TW_DB_OK)return result_error(g,type,out,m,db,0);
        if(rec.outcome!=TW_DB_SUCCESS)return result_error(g,type,out,m,TW_DB_OK,rec.outcome);
        uint64_t token=0;
        db=tw_db_manager_take(&p->manager,owner,&token);
        return db==TW_DB_OK?publish(bridge,g,type,out,m->produced,token):result_error(g,type,out,m,db,0);
    }
    }
    return TURBOWASM_LINK_ERROR;
}

tw_db_status tw_db_component_imports(tw_db_bridge *bridge,turbowasm_component_host_imports *out) {
    if(!bridge||!bridge->impl||!out)return TW_DB_INVALID_REQUEST;
    bridge_impl *p=bridge->impl;
    if(p->bound||p->stopped||p->detached||p->component_mode)return TW_DB_WRONG_STATE;
    tw_db_status s=tw_db_manager_component_tokens(&p->manager,UINT32_MAX);
    if(s!=TW_DB_OK)return s;
    p->component_mode=true;
    *out=(turbowasm_component_host_imports){.context=bridge,.can_bind=can_bind,.invoke=invoke,
        .resource_kind=resource_kind,.resource_check=resource_check,.resource_drop=resource_drop};
    return TW_DB_OK;
}

tw_db_status tw_db_component_bind(tw_db_bridge *bridge,const turbowasm_component_instance *instance) {
    bridge_impl *p=bridge->impl;
    turbowasm_component_instance_public_impl *impl=turbowasm_component_instance_public_impl_get(instance);
    if(!p->component_mode||p->bound||p->stopped||p->detached||!impl||
        !impl->exec.type_view||impl->exec.task_domain.table)return TW_DB_WRONG_STATE;
    uint32_t matches=0;
    for(uint32_t i=0;i<impl->exec.import_set_count;++i) {
        const turbowasm_component_host_imports *h=&impl->exec.import_sets[i].public_host;
        if(h->context==bridge&&h->can_bind==can_bind&&h->invoke==invoke&&h->resource_kind==resource_kind&&
            h->resource_check==resource_check&&h->resource_drop==resource_drop)++matches;
    }
    if(matches!=1||!turbowasm_component_instance_public_impl_retain(impl))return TW_DB_WRONG_STATE;
    p->instance_identity=impl;p->bound=true;
    return TW_DB_OK;
}

static bool call_owner(const bridge_impl *p,const turbowasm_component_call *call) {
    return p->component_mode&&p->bound&&!p->detached&&call&&call->impl&&
        turbowasm_component_call_instance_private(call)==p->instance_identity;
}
turbowasm_status tw_db_component_resume(tw_db_bridge *bridge,turbowasm_component_call *call,
    const turbowasm_execution_options *options) {
    bridge_impl *p=bridge->impl;
    if(!call_owner(p,call)||p->inside_resume||(p->execution_identity&&p->execution_identity!=call->impl))
        return TURBOWASM_INVALID_ARGUMENT;
    p->execution_identity=call->impl;p->inside_resume=true;
    turbowasm_status status=turbowasm_component_call_resume(call,options);
    p->inside_resume=false;
    if(status!=TURBOWASM_YIELDED)p->execution_identity=NULL;
    return status;
}
tw_db_status tw_db_component_wake(tw_db_bridge *bridge,turbowasm_component_call *call) {
    bridge_impl *p=bridge->impl;
    if(!call_owner(p,call))return TW_DB_WRONG_STATE;
    tw_db_status s=tw_db_bridge_wait_ready(p,call->impl);
    if(s!=TW_DB_OK)return s;
    turbowasm_host_wait actual;
    if(!turbowasm_component_call_pending_host_wait(call,&actual)||!tw_db_bridge_wait_matches(p,actual)||
        turbowasm_component_call_complete_host_wait(call,p->wait,0)!=TURBOWASM_OK)return TW_DB_WRONG_STATE;
    p->notified=true;
    return TW_DB_OK;
}
tw_db_status tw_db_component_destroy_call(tw_db_bridge *bridge,turbowasm_component_call *call) {
    bridge_impl *p=bridge->impl;
    if(!call_owner(p,call)||p->inside_resume||(p->execution_identity&&p->execution_identity!=call->impl))
        return TW_DB_WRONG_STATE;
    turbowasm_component_call_destroy(call);
    if(call->impl)return TW_DB_BUSY;
    p->execution_identity=NULL;
    return TW_DB_OK;
}
tw_db_status tw_db_component_detach(tw_db_bridge *bridge) {
    bridge_impl *p=bridge->impl;
    if(!p->component_mode||!p->bound||p->detached)return TW_DB_WRONG_STATE;
    turbowasm_component_instance_public_impl *impl=(turbowasm_component_instance_public_impl *)p->instance_identity;
    if(!p->stopped||p->inside_resume||p->execution_identity||p->waiting||
        impl->ref_count!=1||impl->host_activity)return TW_DB_BUSY;
    turbowasm_component_instance_public_impl_release(impl);
    p->instance_identity=NULL;
    return tw_db_bridge_detach(bridge);
}
