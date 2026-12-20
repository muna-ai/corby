/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

// Forwards every Corby call to the server library that the host process
// loaded. The client never loads the server itself: a predictor running
// outside a Corby host sees no server and takes the fallbacks below.

#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>
#include <string.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include "corby/corby.h"

// The server's file name carries its ABI version, so a host running another
// version is never found.
static_assert(COR_ABI_VERSION == 2, "Update the server library name");
#if defined(__APPLE__)
#define COR_SERVER_LIBRARY "libcorby.2.dylib"
#else
#define COR_SERVER_LIBRARY "libcorby.so.2"
#endif

#define COR_SERVER_FUNCTIONS(X)                     \
    X(cor_abi_version)                              \
    X(cor_discardable_allocator_create)             \
    X(cor_discardable_allocator_release)            \
    X(cor_discardable_allocator_set_default)        \
    X(cor_discardable_allocator_stats)              \
    X(cor_discardable_alloc)                        \
    X(cor_discardable_free)                         \
    X(cor_discardable_lock)                         \
    X(cor_discardable_data)                         \
    X(cor_discardable_unlock)                       \
    X(cor_stream_scheduler_create)                  \
    X(cor_stream_scheduler_release)                 \
    X(cor_stream_scheduler_set_default)             \
    X(cor_stream_scheduler_set_objectives)          \
    X(cor_stream_scheduler_generation)              \
    X(cor_stream_scheduler_clients)                 \
    X(cor_stream_client_create)                     \
    X(cor_stream_client_release)                    \
    X(cor_stream_client_id)                         \
    X(cor_stream_client_label)                      \
    X(cor_stream_client_devices)                    \
    X(cor_stream_client_objective)                  \
    X(cor_stream_queue_create)                      \
    X(cor_stream_queue_release)                     \
    X(cor_stream_work_create)                       \
    X(cor_stream_work_release)                      \
    X(cor_stream_work_set)                          \
    X(cor_stream_submit)                            \
    X(cor_stream_token_wait)                        \
    X(cor_stream_token_release)

typedef struct cor_server {
#define COR_SERVER_FIELD(name) typeof(name)* name;
    COR_SERVER_FUNCTIONS(COR_SERVER_FIELD)
#undef COR_SERVER_FIELD
} cor_server_t;

static pthread_once_t server_once = PTHREAD_ONCE_INIT;
static cor_server_t server_table;
static const cor_server_t* server_instance = NULL;

// RTLD_NOLOAD returns a handle only to a library the process already
// loaded. The reference it adds is never dropped, so the server stays
// mapped for as long as clients can call into it.
static void* open_server(void) {
#if defined(__APPLE__)
    // dyld does not match a bare leaf name against an @rpath install name,
    // so find the loaded image by file name and reopen its exact path.
    const uint32_t count = _dyld_image_count();
    for (uint32_t i = 0; i < count; ++i) {
        const char* path = _dyld_get_image_name(i);
        if (!path)
            continue;
        const char* slash = strrchr(path, '/');
        const char* name = slash ? slash + 1 : path;
        if (strcmp(name, COR_SERVER_LIBRARY) == 0)
            return dlopen(path, RTLD_LAZY | RTLD_NOLOAD);
    }
    return NULL;
#else
    return dlopen(COR_SERVER_LIBRARY, RTLD_LAZY | RTLD_NOLOAD);
#endif
}

static void discover_server(void) {
    void* handle = open_server();
    if (!handle)
        return;
    // A server missing any entry point is treated as absent, so every call
    // below either forwards or falls back, never a mix of the two.
#define COR_SERVER_LOAD(name)                                       \
    server_table.name = (typeof(server_table.name))dlsym(handle, #name); \
    if (!server_table.name)                                         \
        return;
    COR_SERVER_FUNCTIONS(COR_SERVER_LOAD)
#undef COR_SERVER_LOAD
    if (server_table.cor_abi_version() != COR_ABI_VERSION)
        return;
    server_instance = &server_table;
}

// Discovery runs once per client copy. A host loads its server before it
// loads predictors, so a later load is never picked up.
static const cor_server_t* server(void) {
    (void)pthread_once(&server_once, discover_server);
    return server_instance;
}

// Fallback status for a call on a handle when there is no server. No server
// could have issued a non-NULL handle.
static cor_status_t absent_handle(const void* handle) {
    return handle ? COR_INVALID_ARGUMENT : COR_OK;
}

uint32_t cor_abi_version(void) {
    const cor_server_t* s = server();
    return s ? s->cor_abi_version() : 0;
}

cor_status_t cor_discardable_allocator_create(
    uint64_t limit_bytes,
    cor_discardable_allocator_t** result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_discardable_allocator_create(limit_bytes, result);
    if (result)
        *result = NULL;
    return COR_UNSUPPORTED;
}

cor_status_t cor_discardable_allocator_release(cor_discardable_allocator_t* allocator) {
    const cor_server_t* s = server();
    return s ? s->cor_discardable_allocator_release(allocator) : absent_handle(allocator);
}

cor_status_t cor_discardable_allocator_set_default(cor_discardable_allocator_t* allocator) {
    const cor_server_t* s = server();
    return s ? s->cor_discardable_allocator_set_default(allocator) : absent_handle(allocator);
}

cor_status_t cor_discardable_allocator_stats(
    const cor_discardable_allocator_t* allocator,
    cor_discardable_memory_stats_t* result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_discardable_allocator_stats(allocator, result);
    return allocator ? COR_INVALID_ARGUMENT : COR_NOT_FOUND;
}

cor_status_t cor_discardable_alloc(
    cor_discardable_allocator_t* allocator,
    uint64_t bytes,
    const cor_discardable_alloc_options_t* options,
    cor_discardable_ref_t** reference,
    cor_discardable_access_t** access
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_discardable_alloc(allocator, bytes, options, reference, access);
    if (reference)
        *reference = NULL;
    if (access)
        *access = NULL;
    return allocator ? COR_INVALID_ARGUMENT : COR_NOT_FOUND;
}

cor_status_t cor_discardable_free(cor_discardable_ref_t* reference) {
    const cor_server_t* s = server();
    return s ? s->cor_discardable_free(reference) : absent_handle(reference);
}

cor_status_t cor_discardable_lock(
    const cor_discardable_ref_t* reference,
    cor_discardable_access_t** access
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_discardable_lock(reference, access);
    if (access)
        *access = NULL;
    return COR_INVALID_ARGUMENT;
}

void* cor_discardable_data(const cor_discardable_access_t* access) {
    const cor_server_t* s = server();
    return s ? s->cor_discardable_data(access) : NULL;
}

cor_status_t cor_discardable_unlock(cor_discardable_access_t* access) {
    const cor_server_t* s = server();
    return s ? s->cor_discardable_unlock(access) : absent_handle(access);
}

cor_status_t cor_stream_scheduler_create(
    const int32_t* device_ids,
    uint32_t device_count,
    cor_stream_scheduler_t** result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_scheduler_create(device_ids, device_count, result);
    if (result)
        *result = NULL;
    return COR_UNSUPPORTED;
}

cor_status_t cor_stream_scheduler_release(cor_stream_scheduler_t* scheduler) {
    const cor_server_t* s = server();
    return s ? s->cor_stream_scheduler_release(scheduler) : absent_handle(scheduler);
}

cor_status_t cor_stream_scheduler_set_default(cor_stream_scheduler_t* scheduler) {
    const cor_server_t* s = server();
    return s ? s->cor_stream_scheduler_set_default(scheduler) : absent_handle(scheduler);
}

cor_status_t cor_stream_scheduler_set_objectives(
    cor_stream_scheduler_t* scheduler,
    const char* label,
    const cor_stream_objective_t* objectives,
    uint32_t objective_count
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_scheduler_set_objectives(scheduler, label, objectives, objective_count);
    return scheduler ? COR_INVALID_ARGUMENT : COR_NOT_FOUND;
}

cor_status_t cor_stream_scheduler_generation(
    cor_stream_scheduler_t* scheduler,
    uint64_t* result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_scheduler_generation(scheduler, result);
    return scheduler ? COR_INVALID_ARGUMENT : COR_NOT_FOUND;
}

cor_status_t cor_stream_scheduler_clients(
    cor_stream_scheduler_t* scheduler,
    cor_stream_client_t** clients,
    uint32_t* count
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_scheduler_clients(scheduler, clients, count);
    return scheduler ? COR_INVALID_ARGUMENT : COR_NOT_FOUND;
}

cor_status_t cor_stream_client_id(
    const cor_stream_client_t* client,
    uint64_t* result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_client_id(client, result);
    return COR_INVALID_ARGUMENT;
}

cor_status_t cor_stream_client_label(
    const cor_stream_client_t* client,
    const char** result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_client_label(client, result);
    return COR_INVALID_ARGUMENT;
}

cor_status_t cor_stream_client_devices(
    const cor_stream_client_t* client,
    int32_t* device_ids,
    uint32_t* count
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_client_devices(client, device_ids, count);
    return COR_INVALID_ARGUMENT;
}

cor_status_t cor_stream_client_objective(
    const cor_stream_client_t* client,
    cor_stream_objective_type_t type,
    cor_stream_value_t* result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_client_objective(client, type, result);
    return COR_INVALID_ARGUMENT;
}

cor_status_t cor_stream_client_create(
    cor_stream_scheduler_t* scheduler,
    const char* label,
    cor_stream_client_t** result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_client_create(scheduler, label, result);
    if (result)
        *result = NULL;
    return scheduler ? COR_INVALID_ARGUMENT : COR_NOT_FOUND;
}

cor_status_t cor_stream_client_release(cor_stream_client_t* client) {
    const cor_server_t* s = server();
    return s ? s->cor_stream_client_release(client) : absent_handle(client);
}

cor_status_t cor_stream_queue_create(
    cor_stream_client_t* client,
    int32_t device_id,
    cor_stream_type_t type,
    uint32_t flags,
    cor_stream_queue_t** result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_queue_create(client, device_id, type, flags, result);
    if (result)
        *result = NULL;
    return COR_INVALID_ARGUMENT;
}

cor_status_t cor_stream_queue_release(cor_stream_queue_t* queue) {
    const cor_server_t* s = server();
    return s ? s->cor_stream_queue_release(queue) : absent_handle(queue);
}

cor_status_t cor_stream_work_create(
    uint64_t id,
    cor_stream_work_t** result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_work_create(id, result);
    if (result)
        *result = NULL;
    return COR_UNSUPPORTED;
}

void cor_stream_work_release(cor_stream_work_t* work) {
    const cor_server_t* s = server();
    if (s)
        s->cor_stream_work_release(work);
}

cor_status_t cor_stream_work_set(
    cor_stream_work_t* work,
    const char* key,
    cor_stream_value_t value
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_work_set(work, key, value);
    return COR_INVALID_ARGUMENT;
}

cor_status_t cor_stream_submit(
    cor_stream_queue_t* queue,
    const cor_stream_work_t* work,
    const cor_stream_token_t* const* after,
    uint32_t after_count,
    cor_stream_enqueue_fn enqueue,
    void* context,
    cor_stream_token_t** result
) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_submit(queue, work, after, after_count, enqueue, context, result);
    if (result)
        *result = NULL;
    return COR_INVALID_ARGUMENT;
}

cor_status_t cor_stream_token_wait(const cor_stream_token_t* token) {
    const cor_server_t* s = server();
    if (s)
        return s->cor_stream_token_wait(token);
    return COR_INVALID_ARGUMENT;
}

void cor_stream_token_release(cor_stream_token_t* token) {
    const cor_server_t* s = server();
    if (s)
        s->cor_stream_token_release(token);
}
