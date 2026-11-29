#ifndef TURBOWASM_DATABASE_COMPONENT_H
#define TURBOWASM_DATABASE_COMPONENT_H
#include "database_bridge.h"
#include <component_import.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Select Component mode on a fresh bridge, before creating the instance.
 * The constructor copies the descriptor; the context remains borrowed.
 * All database calls deny before bind, including Core start. One bridge
 * per guest; do not mix Core and Component registration. No provider effect
 * at registration. Implements the application-owned database.wit resource
 * interface, including typed SQL/Redis arguments and typed receipt data.
 * Unknown functions or mismatched signatures fail link. */
tw_db_status tw_db_component_imports(tw_db_bridge *bridge,turbowasm_component_host_imports *out);
tw_db_status tw_db_component_bind(tw_db_bridge *bridge,const turbowasm_component_instance *instance);

/* Same owner and worker waitable/progress as Core. Resume requires the
 * exact bound instance; wake records completion, never executes guest code.
 * Destroy a yielded call using the owner entry point. */
turbowasm_status tw_db_component_resume(tw_db_bridge *bridge,turbowasm_component_call *call,
    const turbowasm_execution_options *options);
tw_db_status tw_db_component_wake(tw_db_bridge *bridge,turbowasm_component_call *call);
tw_db_status tw_db_component_destroy_call(tw_db_bridge *bridge,turbowasm_component_call *call);

/* Stop bridge, destroy guest carrier and all retained calls/values first.
 * Detach checks the bridge is the last instance owner, then releases it
 * (canonical drops run before detach). Use existing shutdown_step/destroy.
 * If registration never bound, discard instance/descriptor before stop and
 * ordinary bridge_detach. No native join in resource destructor. */
tw_db_status tw_db_component_detach(tw_db_bridge *bridge);

#ifdef __cplusplus
}
#endif
#endif
