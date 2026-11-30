#include "database_c_client.h"
#include <string.h>

static void require(bool condition)
{
    if (!condition)
        __builtin_trap();
}

static turbodb_database_resources_borrow_operation_t await_operation(
    turbodb_database_resources_own_operation_t operation)
{
    turbodb_database_resources_borrow_operation_t borrowed =
        turbodb_database_resources_borrow_operation(operation);
    turbodb_database_resources_operation_state_t state;
    turbodb_database_resources_status_t status;
    require(turbodb_database_resources_method_operation_await(borrowed, &state, &status));
    require(state == TURBODB_DATABASE_RESOURCES_OPERATION_STATE_TERMINAL);
    return borrowed;
}

static void finish_control(turbodb_database_resources_own_operation_t operation)
{
    turbodb_database_resources_receipt_t receipt;
    turbodb_database_resources_status_t status;
    require(turbodb_database_resources_method_operation_receipt(
        await_operation(operation), &receipt, &status));
    require(receipt.outcome == TURBODB_DATABASE_RESOURCES_OUTCOME_SUCCESS);
    turbodb_database_resources_operation_drop_own(operation);
}

static void verify_page(turbodb_database_resources_borrow_cursor_t cursor,
    int64_t id, const uint8_t *payload, size_t payload_size,
    wasi_clocks_wall_clock_datetime_t recorded, bool eof)
{
    turbodb_database_resources_own_operation_t operation;
    turbodb_database_resources_status_t status;
    turbodb_database_resources_db_error_t error;
    turbodb_database_resources_row_page_t page;
    require(turbodb_database_resources_method_cursor_fetch(cursor, 1, &operation, &status));
    require(turbodb_database_resources_method_operation_page(
        await_operation(operation), &page, &error));
    turbodb_database_resources_operation_drop_own(operation);

    require(page.eof == eof && page.rows.len == 1);
    const turbodb_database_resources_list_value_t *row = &page.rows.ptr[0];
    require(row->len == 4);
    require(row->ptr[0].tag == TURBODB_DATABASE_RESOURCES_VALUE_SIGNED &&
        row->ptr[0].val.signed_ == id);
    require(row->ptr[1].tag == TURBODB_DATABASE_RESOURCES_VALUE_BLOB &&
        row->ptr[1].val.blob.len == payload_size &&
        memcmp(row->ptr[1].val.blob.ptr, payload, payload_size) == 0);
    require(row->ptr[2].tag == TURBODB_DATABASE_RESOURCES_VALUE_SIGNED &&
        row->ptr[2].val.signed_ == (int64_t)recorded.seconds);
    require(row->ptr[3].tag == TURBODB_DATABASE_RESOURCES_VALUE_SIGNED &&
        row->ptr[3].val.signed_ == (int64_t)recorded.nanoseconds);
    turbodb_database_resources_row_page_free(&page);
}

uint32_t exports_database_c_client_run(void)
{
    const int64_t item_id = 23;
    uint8_t payload[] = {0, 0xff, 0x61, 0};
    wasi_clocks_wall_clock_datetime_t recorded;
    wasi_clocks_wall_clock_now(&recorded);
    require(recorded.seconds <= INT64_MAX);
    database_c_client_string_t alias, insert, select, other_alias, other_statement;
    database_c_client_string_set(&alias, "inventory");
    database_c_client_string_set(&insert, "item.record");
    database_c_client_string_set(&select, "item.get");
    database_c_client_string_set(&other_alias, "local");
    database_c_client_string_set(&other_statement, "item.put");

    turbodb_database_resources_own_operation_t operation;
    turbodb_database_resources_own_sql_connection_t connection;
    turbodb_database_resources_own_transaction_t transaction;
    turbodb_database_resources_own_cursor_t cursor;
    turbodb_database_resources_status_t status;
    turbodb_database_resources_db_error_t error;

    require(!turbodb_database_sql_open(&other_alias, &operation, &status) &&
        status == TURBODB_DATABASE_RESOURCES_STATUS_DENIED);
    require(turbodb_database_sql_open(&alias, &operation, &status));
    require(turbodb_database_resources_method_operation_take_sql(
        await_operation(operation), &connection, &error));
    turbodb_database_resources_operation_drop_own(operation);
    turbodb_database_resources_borrow_sql_connection_t db =
        turbodb_database_resources_borrow_sql_connection(connection);
    require(!turbodb_database_sql_open(&alias, &operation, &status) &&
        status == TURBODB_DATABASE_RESOURCES_STATUS_LIMIT);
    require(turbodb_database_resources_method_sql_connection_begin(
        db, TURBODB_DATABASE_RESOURCES_ISOLATION_DEFAULT, &operation, &status));
    require(turbodb_database_resources_method_operation_take_transaction(
        await_operation(operation), &transaction, &error));
    turbodb_database_resources_operation_drop_own(operation);
    turbodb_database_resources_borrow_transaction_t tx =
        turbodb_database_resources_borrow_transaction(transaction);

    turbodb_database_resources_value_t values[] = {
        {.tag = TURBODB_DATABASE_RESOURCES_VALUE_SIGNED, .val.signed_ = item_id},
        {.tag = TURBODB_DATABASE_RESOURCES_VALUE_BLOB, .val.blob = {payload, sizeof payload}},
        {.tag = TURBODB_DATABASE_RESOURCES_VALUE_SIGNED, .val.signed_ = (int64_t)recorded.seconds},
        {.tag = TURBODB_DATABASE_RESOURCES_VALUE_SIGNED, .val.signed_ = recorded.nanoseconds},
    };
    turbodb_database_resources_list_value_t parameters = {values, 2};
    uint64_t affected;
    require(!turbodb_database_resources_method_transaction_execute(
        tx, &other_statement, &parameters, &operation, &status) &&
        status == TURBODB_DATABASE_RESOURCES_STATUS_DENIED);
    parameters.len = sizeof values / sizeof values[0];
    require(turbodb_database_resources_method_transaction_execute(
        tx, &insert, &parameters, &operation, &status));
    require(turbodb_database_resources_method_operation_affected_rows(
        await_operation(operation), &affected, &error));
    require(affected == 1);
    turbodb_database_resources_operation_drop_own(operation);

    parameters.len = 1;
    require(turbodb_database_resources_method_transaction_query(
        tx, &select, &parameters, &operation, &status));
    turbodb_database_resources_borrow_operation_t query = await_operation(operation);
    turbodb_database_resources_query_metadata_t metadata;
    require(turbodb_database_resources_method_operation_metadata(query, &metadata, &error));
    require(metadata.row_count == 2 && metadata.column_count == 4 &&
        metadata.column_names.is_some && metadata.column_names.val.len == metadata.column_count);
    const database_c_client_string_t *column = &metadata.column_names.val.ptr[0];
    require(column->len == 2 && memcmp(column->ptr, "id", 2) == 0);
    turbodb_database_resources_query_metadata_free(&metadata);
    require(turbodb_database_resources_method_operation_take_cursor(query, &cursor, &error));
    turbodb_database_resources_operation_drop_own(operation);

    turbodb_database_resources_borrow_cursor_t rows = turbodb_database_resources_borrow_cursor(cursor);
    require(!turbodb_database_resources_method_cursor_fetch(rows, 3, &operation, &status) &&
        status == TURBODB_DATABASE_RESOURCES_STATUS_LIMIT);
    verify_page(rows, item_id, payload, sizeof payload, recorded, false);
    verify_page(rows, item_id + 1, payload, sizeof payload, recorded, true);
    require(turbodb_database_resources_method_cursor_close(rows, &operation, &status));
    finish_control(operation);
    turbodb_database_resources_cursor_drop_own(cursor);
    require(turbodb_database_resources_method_transaction_commit(tx, &operation, &status));
    finish_control(operation);
    turbodb_database_resources_transaction_drop_own(transaction);
    require(turbodb_database_resources_method_sql_connection_close(db, &operation, &status));
    finish_control(operation);
    turbodb_database_resources_sql_connection_drop_own(connection);
    return 1;
}
