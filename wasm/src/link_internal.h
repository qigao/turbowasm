#ifndef TURBOWASM_LINK_INTERNAL_H
#define TURBOWASM_LINK_INTERNAL_H

#include <link.h>

struct turbowasm_instance_impl;
struct turbowasm_module_impl;

/* Exact Core function alias within a mixed inline provider namespace.
 * Borrowed provider must outlive consumer, just as define_instance. */
turbowasm_status turbowasm_linker_define_function_alias(
    turbowasm_linker *linker,turbowasm_name module_name,turbowasm_name name,
    const turbowasm_instance *provider,uint32_t function_index);

turbowasm_status turbowasm_linker_bind_instance(
    struct turbowasm_instance_impl *instance,
    const struct turbowasm_module_impl *module,
    const turbowasm_linker *linker);

#endif /* TURBOWASM_LINK_INTERNAL_H */
