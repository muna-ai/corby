/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

// Compiled only. Checks that the C headers are valid C23 on their own.

#include "corby/corby.h"

static cor_status_t enqueue(
    cor_stream_native_t stream,
    void* context
) {
    (void)stream;
    (void)context;
    return COR_OK;
}

cor_status_t corby_c_api(void) {
    if (cor_abi_version() != COR_ABI_VERSION)
        return COR_UNSUPPORTED;

    cor_discardable_ref_t* reference = NULL;
    cor_discardable_access_t* access = NULL;
    cor_status_t status = cor_discardable_alloc(NULL, 4096, NULL, &reference, &access);
    if (status != COR_OK)
        return status;
    (void)cor_discardable_data(access);
    (void)cor_discardable_unlock(access);
    (void)cor_discardable_free(reference);

    const cor_stream_objective_t objective = {
        .type = COR_STREAM_OBJECTIVE_TYPE_RATE,
        .target = {
            .type = COR_STREAM_VALUE_TYPE_FLOAT64,
            .data = { .f64 = 30.0 }
        }
    };
    (void)cor_stream_scheduler_set_objectives(NULL, "test", &objective, 1);

    cor_stream_client_t* client = NULL;
    status = cor_stream_client_create(NULL, "test", &client);
    if (status != COR_OK)
        return status;

    uint64_t generation = 0;
    (void)cor_stream_scheduler_generation(NULL, &generation);
    cor_stream_client_t* clients[8] = { NULL };
    uint32_t count = 8;
    if (cor_stream_scheduler_clients(NULL, clients, &count) == COR_OK) {
        for (uint32_t i = 0; i < count && i < 8; ++i) {
            uint64_t id = 0;
            const char* label = NULL;
            int32_t device_ids[8];
            uint32_t device_count = 8;
            cor_stream_value_t target;
            (void)cor_stream_client_id(clients[i], &id);
            (void)cor_stream_client_label(clients[i], &label);
            (void)cor_stream_client_devices(clients[i], device_ids, &device_count);
            (void)cor_stream_client_objective(clients[i], COR_STREAM_OBJECTIVE_TYPE_RATE, &target);
            (void)cor_stream_client_release(clients[i]);
        }
    }

    cor_stream_queue_t* queue = NULL;
    status = cor_stream_queue_create(client, 0, COR_STREAM_TYPE_COMPUTE, 0, &queue);
    if (status == COR_OK) {
        cor_stream_token_t* token = NULL;
        status = cor_stream_submit(queue, NULL, NULL, 0, enqueue, NULL, &token);
        if (status == COR_OK)
            status = cor_stream_token_wait(token);
        cor_stream_token_release(token);
        (void)cor_stream_queue_release(queue);
    }
    (void)cor_stream_client_release(client);
    return status;
}
