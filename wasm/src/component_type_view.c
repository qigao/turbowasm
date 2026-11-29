#include "component_type_view.h"
#include "runtime_alloc.h"
#include <string.h>

static turbowasm_status count_resources(const turbowasm_component_type_graph *graph,
    uint32_t depth, uint32_t *count) {
    uint32_t i;
    if (depth >= TURBOWASM_COMPONENT_VALUE_MAX_DEPTH) return TURBOWASM_UNSUPPORTED;
    for (i = 0u; i < graph->count; ++i) {
        const turbowasm_component_type *type = &graph->types[i];
        if (type->kind == TURBOWASM_COMPONENT_TYPE_RESOURCE) {
            if (*count == UINT32_MAX) return TURBOWASM_OUT_OF_MEMORY;
            ++*count;
        } else if (type->kind == TURBOWASM_COMPONENT_TYPE_INSTANCE && type->as.instance != NULL) {
            turbowasm_status status = count_resources(&type->as.instance->type_graph, depth + 1u, count);
            if (status != TURBOWASM_OK) return status;
        }
    }
    return TURBOWASM_OK;
}

static void destroy_graph(turbowasm_component_type_graph *graph) {
    uint32_t i;
    for (i = 0u; i < graph->count; ++i) {
        turbowasm_component_type *type = &graph->types[i];
        if (type->kind == TURBOWASM_COMPONENT_TYPE_INSTANCE && type->as.instance != NULL) {
            destroy_graph(&type->as.instance->type_graph);
            turbowasm_rt_free(type->as.instance);
        }
    }
    turbowasm_rt_free(graph->types);
    memset(graph, 0, sizeof(*graph));
}

static const void *instance_identity(turbowasm_component_type_view *view, uint64_t declaration) {
    uint32_t i;
    for (i = 0u; i < view->identity_count; ++i)
        if (view->identities[i].declaration == declaration) return view->identities[i].runtime;
    /* The exact-size token array never grows. Pointer identity represents the
     * runtime resource type, matching its generative instance lifetime. */
    view->identities[i].declaration = declaration;
    view->identities[i].runtime = &view->identities[i];
    ++view->identity_count;
    return view->identities[i].runtime;
}

static turbowasm_status copy_graph(turbowasm_component_type_view *view,
    const turbowasm_component_type_graph *source, turbowasm_component_type_graph *destination,
    bool generative) {
    uint32_t i;
    destination->view = view;
    if (source->count == 0u) return TURBOWASM_OK;
    if ((size_t)source->count > SIZE_MAX / sizeof(*destination->types)) return TURBOWASM_OUT_OF_MEMORY;
    destination->types = turbowasm_rt_calloc(source->count, sizeof(*destination->types));
    if (destination->types == NULL) return TURBOWASM_OUT_OF_MEMORY;
    destination->count = source->count;
    for (i = 0u; i < source->count; ++i) {
        const turbowasm_component_type *type = &source->types[i];
        turbowasm_component_type *copy = &destination->types[i];
        *copy = *type;
        if (type->kind == TURBOWASM_COMPONENT_TYPE_RESOURCE) {
            const void *key = instance_identity(view, type->as.resource.identity);
            if (generative) copy->as.resource.instance_key = key;
        } else if (type->kind == TURBOWASM_COMPONENT_TYPE_INSTANCE && type->as.instance != NULL) {
            turbowasm_status status;
            copy->as.instance = turbowasm_rt_calloc(1u, sizeof(*copy->as.instance));
            if (copy->as.instance == NULL) return TURBOWASM_OUT_OF_MEMORY;
            copy->as.instance->exports = type->as.instance->exports;
            copy->as.instance->export_count = type->as.instance->export_count;
            status = copy_graph(view, &type->as.instance->type_graph, &copy->as.instance->type_graph, generative);
            if (status != TURBOWASM_OK) return status;
        }
    }
    return TURBOWASM_OK;
}

turbowasm_status turbowasm_component_type_view_create(
    const turbowasm_component_binary *source, bool generative,
    turbowasm_component_type_view **out) {
    turbowasm_component_type_view *view;
    turbowasm_status status;
    uint32_t resources = 0u;
    if (source == NULL || out == NULL || *out != NULL) return TURBOWASM_INVALID_ARGUMENT;
    status = count_resources(&source->type_graph, 0u, &resources);
    if (status != TURBOWASM_OK || resources == 0u) return status;
    if ((size_t)resources > SIZE_MAX / sizeof(*view->identities)) return TURBOWASM_OUT_OF_MEMORY;
    view = turbowasm_rt_calloc(1u, sizeof(*view));
    if (view == NULL) return TURBOWASM_OUT_OF_MEMORY;
    view->binary = *source;
    memset(&view->binary.type_graph, 0, sizeof(view->binary.type_graph));
    view->identities = turbowasm_rt_calloc(resources, sizeof(*view->identities));
    if (view->identities == NULL) status = TURBOWASM_OUT_OF_MEMORY;
    else status = copy_graph(view, &source->type_graph, &view->binary.type_graph, generative);
    if (status != TURBOWASM_OK) { turbowasm_component_type_view_destroy(view); return status; }
    *out = view;
    return TURBOWASM_OK;
}

void turbowasm_component_type_view_destroy(turbowasm_component_type_view *view) {
    if (view == NULL) return;
    destroy_graph(&view->binary.type_graph);
    turbowasm_rt_free(view->identities);
    turbowasm_rt_free(view);
}

static void bind_graph(turbowasm_component_type_graph *graph, uint64_t declaration, const void *runtime) {
    uint32_t i;
    for (i = 0u; i < graph->count; ++i) {
        turbowasm_component_type *type = &graph->types[i];
        if (type->kind == TURBOWASM_COMPONENT_TYPE_RESOURCE && type->as.resource.identity == declaration)
            type->as.resource.instance_key = runtime;
        else if (type->kind == TURBOWASM_COMPONENT_TYPE_INSTANCE && type->as.instance != NULL)
            bind_graph(&type->as.instance->type_graph, declaration, runtime);
    }
}

void turbowasm_component_type_view_bind(turbowasm_component_type_view *view,
    uint64_t declaration, const void *runtime) {
    bind_graph(&view->binary.type_graph, declaration, runtime);
}

bool turbowasm_component_host_resource_bind(const turbowasm_component_type_graph *graph,
    uint64_t declaration,const void *owner,uint32_t kind) {
    turbowasm_component_resource_identity *target = NULL;
    turbowasm_component_type_view *view;
    if (graph == NULL || graph->view == NULL || declaration == 0u || owner == NULL || kind == 0u)
        return false;
    view = graph->view;
    for (uint32_t i = 0u; i < view->identity_count; ++i) {
        turbowasm_component_resource_identity *identity = &view->identities[i];
        if (identity->declaration == declaration) target = identity;
        else if (identity->host_owner == owner && identity->host_kind == kind) return false;
    }
    if (target == NULL || target->provider != NULL) return false;
    if (target->host_owner != NULL)
        return target->host_owner == owner && target->host_kind == kind;
    if (view->host_bindings_sealed) return false;
    target->host_owner = owner;
    target->host_kind = kind;
    return true;
}

uint32_t turbowasm_component_host_resource_kind(const turbowasm_component_type_graph *graph,
    uint64_t declaration,const void *owner) {
    const turbowasm_component_type_view *view;
    if (graph == NULL || graph->view == NULL || declaration == 0u || owner == NULL) return 0u;
    view = graph->view;
    for (uint32_t i = 0u; i < view->identity_count; ++i) {
        const turbowasm_component_resource_identity *identity = &view->identities[i];
        if (identity->declaration == declaration)
            return identity->host_owner == owner ? identity->host_kind : 0u;
    }
    return 0u;
}

void turbowasm_component_type_view_seal_host_bindings(turbowasm_component_type_view *view) {
    if (view != NULL) view->host_bindings_sealed = true;
}
