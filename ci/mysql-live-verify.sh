#!/usr/bin/env bash
set -euo pipefail
# Independent server-side persistence oracle after both real guest executions.
# Require exactly the Core and Component committed binary rows; rolled-back,
# abandoned and cancelled-before-dispatch rows must be absent (including
# Component rollback id28). The test account may only SELECT.
for table in items_interp items_mir; do
  result=$(MYSQL_PWD="$TW_MYSQL_READ_PASSWORD" mysql --protocol=tcp \
    --host="$TW_MYSQL_HOST" --port="$TW_MYSQL_PORT" --user="$TW_MYSQL_READ_USER" \
    --ssl-mode=VERIFY_IDENTITY --ssl-ca="$TW_MYSQL_CA_FILE" --batch --skip-column-names \
    "$TW_MYSQL_DATABASE" -e "SELECT id,HEX(payload),n IS NULL FROM $table ORDER BY id")
  expected=$(printf '7\t00FF6100\t1\n11\t00FF6100\t1\n15\t00FF6100\t1\n17\t00FF6100\t1\n18\t00FF6100\t1\n27\t00FF6100\t1')
  if [ "$result" != "$expected" ]; then
    printf 'Unexpected committed rows in %s:\n%s\n' "$table" "$result" >&2
    exit 1
  fi
done

# Independent MySQL-side evidence: the dedicated fault account runs exactly
# one COMMIT per guest executor (reply-loss case), and none from the
# request-loss case. Neither fault session issues ROLLBACK; row 19 must
# be absent from both tables. No inferred SQL command count from TLS bytes.
controls=$(MYSQL_PWD=root mysql --protocol=socket -uroot --batch --skip-column-names <<'SQL'
SELECT COUNT(*), COUNT(DISTINCT thread_id)
FROM mysql.general_log
WHERE user_host LIKE 'twci_fault[twci_fault] @ %'
  AND command_type='Query' AND argument='COMMIT';
SELECT COUNT(*) FROM mysql.general_log
WHERE user_host LIKE 'twci_fault[twci_fault] @ %'
  AND command_type='Query' AND argument='ROLLBACK';
SQL
)
expected_controls=$(printf '2\t2\n0')
if [ "$controls" != "$expected_controls" ]; then
  printf 'Unexpected fault-account transaction controls:\n%s\n' "$controls" >&2
  exit 1
fi
