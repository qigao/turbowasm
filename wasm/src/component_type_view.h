#ifndef TURBOWASM_COMPONENT_TYPE_VIEW_H
#define TURBOWASM_COMPONENT_TYPE_VIEW_H
#include "component_binary.h"
struct turbowasm_component_exec;

typedef struct turbowasm_component_resource_identity {
    uint64_t declaration;
    const void *runtime;
    struct turbowasm_component_exec *provider;
    uint64_t provider_declaration;
    const void *host_owner;
    uint32_t host_kind;
} turbowasm_component_resource_identity;

/* Private instance view. Only type-node arrays, nested instance headers and
 * identity tokens are owned; all other metadata borrows source. Tokens remain
 * stable until destroy, after every borrower of binary/type_graph has retired. */
typedef struct turbowasm_component_type_view {
    turbowasm_component_binary binary;
    turbowasm_component_resource_identity *identities;
    uint32_t identity_count;
    struct turbowasm_component_exec *exec;
    bool host_bindings_sealed;
} turbowasm_component_type_view;

/* Returns a NULL view for resource-free input. Failure preserves *out == NULL
 * and the decoded source. Inputs are validated immutable decoded metadata. */
turbowasm_status turbowasm_component_type_view_create(
    const turbowasm_component_binary *source, bool generative,
    turbowasm_component_type_view **out);
void turbowasm_component_type_view_destroy(turbowasm_component_type_view *view);
/* Initialization-only alias substitution; lifecycle retention belongs to exec. */
void turbowasm_component_type_view_bind(turbowasm_component_type_view *view,
    uint64_t declaration, const void *runtime);
/* Link-time nominal binding for synchronous host capabilities. The same
 * declaration may be referenced from nested interface graphs. A host kind
 * is nonzero and local to its owner; no provider table is touched. */
bool turbowasm_component_host_resource_bind(const turbowasm_component_type_graph *graph,
    uint64_t declaration,const void *owner,uint32_t kind);
uint32_t turbowasm_component_host_resource_kind(const turbowasm_component_type_graph *graph,
    uint64_t declaration,const void *owner);
void turbowasm_component_type_view_seal_host_bindings(turbowasm_component_type_view *view);
#endif
