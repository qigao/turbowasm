#ifndef TURBOWASM_DATABASE_LIFECYCLE_INTERNAL_H
#define TURBOWASM_DATABASE_LIFECYCLE_INTERNAL_H
#include "database_lifecycle.h"

/* Before the first admission, select the Component token space. All
 * published tokens remain nonzero and fit u32, without a translation table.
 * Internal cleanup IDs retain the full u64 counter range. A lower ceiling
 * is also useful when a host wants a finite lifetime admission budget.
 * Component mode retains consumed native owners as logical token records
 * until the canonical owner is dropped. */
tw_db_status tw_db_manager_component_tokens(tw_db_manager *manager,uint32_t ceiling);
/* Trusted provider-side inspection. Closed logical resources retain their
 * kind until drop, but cannot admit native operations. Relinquished tokens
 * and internal cleanup operations are not guest-visible. */
tw_db_status tw_db_manager_check_resource(tw_db_manager *manager,uint64_t token,tw_db_kind kind);
tw_db_status tw_db_manager_operation_opcode(tw_db_manager *manager,uint64_t token,tw_db_opcode *out);
#endif
