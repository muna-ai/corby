/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

// Runs without a server loaded and checks every fallback in client.c.

#include <stdio.h>

#include "corby/corby.h"

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1;                                                   \
        }                                                               \
    } while (0)

static cor_status_t enqueue(
    cor_stream_native_t stream,
    void* context
) {
    (void)stream;
    (void)context;
    return COR_OK;
}

int main(void) {
    // Stand-ins for handles that no server issued.
    int fake = 0;
    void* handle = &fake;

    CHECK(cor_abi_version() == 0);

    cor_discardable_allocator_t* allocator = handle;
    CHECK(cor_discardable_allocator_create(1 << 20, &allocator) == COR_UNSUPPORTED);
    CHECK(allocator == NULL);
    CHECK(cor_discardable_allocator_set_default(NULL) == COR_OK);
    CHECK(cor_discardable_allocator_set_default(handle) == COR_INVALID_ARGUMENT);
    CHECK(cor_discardable_allocator_release(NULL) == COR_OK);
    CHECK(cor_discardable_allocator_release(handle) == COR_INVALID_ARGUMENT);
    cor_discardable_memory_stats_t stats;
    CHECK(cor_discardable_allocator_stats(NULL, &stats) == COR_NOT_FOUND);
    CHECK(cor_discardable_allocator_stats(handle, &stats) == COR_INVALID_ARGUMENT);

    cor_discardable_ref_t* reference = handle;
    cor_discardable_access_t* access = handle;
    CHECK(cor_discardable_alloc(NULL, 4096, NULL, &reference, &access) == COR_NOT_FOUND);
    CHECK(reference == NULL && access == NULL);
    CHECK(cor_discardable_alloc(handle, 4096, NULL, &reference, &access) == COR_INVALID_ARGUMENT);
    access = handle;
    CHECK(cor_discardable_lock(handle, &access) == COR_INVALID_ARGUMENT);
    CHECK(access == NULL);
    CHECK(cor_discardable_data(handle) == NULL);
    CHECK(cor_discardable_unlock(NULL) == COR_OK);
    CHECK(cor_discardable_free(NULL) == COR_OK);
    CHECK(cor_discardable_free(handle) == COR_INVALID_ARGUMENT);

    cor_stream_scheduler_t* scheduler = handle;
    CHECK(cor_stream_scheduler_create(NULL, 0, &scheduler) == COR_UNSUPPORTED);
    CHECK(scheduler == NULL);
    CHECK(cor_stream_scheduler_set_default(NULL) == COR_OK);
    CHECK(cor_stream_scheduler_release(NULL) == COR_OK);
    CHECK(cor_stream_scheduler_release(handle) == COR_INVALID_ARGUMENT);
    CHECK(cor_stream_scheduler_set_objectives(NULL, "model", NULL, 0) == COR_NOT_FOUND);
    CHECK(cor_stream_scheduler_set_objectives(handle, "model", NULL, 0) == COR_INVALID_ARGUMENT);

    uint64_t generation = 0;
    CHECK(cor_stream_scheduler_generation(NULL, &generation) == COR_NOT_FOUND);
    CHECK(cor_stream_scheduler_generation(handle, &generation) == COR_INVALID_ARGUMENT);
    uint32_t count = 0;
    CHECK(cor_stream_scheduler_clients(NULL, NULL, &count) == COR_NOT_FOUND);
    CHECK(cor_stream_scheduler_clients(handle, NULL, &count) == COR_INVALID_ARGUMENT);

    cor_stream_client_t* client = handle;
    CHECK(cor_stream_client_create(NULL, "model", &client) == COR_NOT_FOUND);
    CHECK(client == NULL);
    CHECK(cor_stream_client_create(handle, "model", &client) == COR_INVALID_ARGUMENT);
    CHECK(cor_stream_client_release(NULL) == COR_OK);
    uint64_t id = 0;
    CHECK(cor_stream_client_id(handle, &id) == COR_INVALID_ARGUMENT);
    const char* label = NULL;
    CHECK(cor_stream_client_label(handle, &label) == COR_INVALID_ARGUMENT);
    CHECK(cor_stream_client_devices(handle, NULL, &count) == COR_INVALID_ARGUMENT);
    cor_stream_value_t target;
    CHECK(cor_stream_client_objective(handle, COR_STREAM_OBJECTIVE_TYPE_RATE, &target) == COR_INVALID_ARGUMENT);

    cor_stream_queue_t* queue = handle;
    CHECK(cor_stream_queue_create(handle, 0, COR_STREAM_TYPE_COMPUTE, 0, &queue) == COR_INVALID_ARGUMENT);
    CHECK(queue == NULL);
    CHECK(cor_stream_queue_release(NULL) == COR_OK);

    cor_stream_work_t* work = handle;
    CHECK(cor_stream_work_create(1, &work) == COR_UNSUPPORTED);
    CHECK(work == NULL);
    const cor_stream_value_t value = { .type = COR_STREAM_VALUE_TYPE_INT64, .data = { .i64 = 1 } };
    CHECK(cor_stream_work_set(handle, COR_STREAM_KEY_STEP, value) == COR_INVALID_ARGUMENT);
    cor_stream_work_release(NULL);

    cor_stream_token_t* token = handle;
    CHECK(cor_stream_submit(handle, NULL, NULL, 0, enqueue, NULL, &token) == COR_INVALID_ARGUMENT);
    CHECK(token == NULL);
    CHECK(cor_stream_token_wait(handle) == COR_INVALID_ARGUMENT);
    cor_stream_token_release(NULL);
    return 0;
}
