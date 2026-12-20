/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

// Loads a server the way a host does, then drives it through the client.
// The server path is the first argument, and its file name must be the
// versioned name clients look for.

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "corby/corby.h"

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1;                                                   \
        }                                                               \
    } while (0)

static int discards = 0;
static int launches = 0;

static void on_discard(void* context) {
    (void)context;
    ++discards;
}

static cor_status_t launch(
    cor_stream_native_t stream,
    void* context
) {
    (void)stream;
    ++launches;
    return context ? *(const cor_status_t*)context : COR_OK;
}

static int discardable(void) {
    cor_discardable_allocator_t* allocator = NULL;
    CHECK(cor_discardable_allocator_create(8192, &allocator) == COR_OK);
    CHECK(cor_discardable_allocator_set_default(allocator) == COR_OK);

    // Unprotected, so the third allocation reclaims it.
    const cor_discardable_alloc_options_t options = { .alignment = 64, .on_discard = on_discard };
    cor_discardable_ref_t* first = NULL;
    cor_discardable_access_t* access = NULL;
    CHECK(cor_discardable_alloc(NULL, 4096, &options, &first, &access) == COR_OK);
    CHECK(((uintptr_t)cor_discardable_data(access) & 63) == 0);
    CHECK(cor_discardable_unlock(access) == COR_OK);

    cor_discardable_ref_t* second = NULL;
    cor_discardable_access_t* second_access = NULL;
    CHECK(cor_discardable_alloc(NULL, 4096, NULL, &second, &second_access) == COR_OK);
    cor_discardable_ref_t* third = NULL;
    cor_discardable_access_t* third_access = NULL;
    CHECK(cor_discardable_alloc(allocator, 4096, NULL, &third, &third_access) == COR_OK);
    CHECK(discards == 1);
    CHECK(cor_discardable_lock(first, &access) == COR_NOT_FOUND);
    CHECK(access == NULL);

    cor_discardable_ref_t* extra = NULL;
    CHECK(cor_discardable_alloc(NULL, 4096, NULL, &extra, &access) == COR_BUSY);
    CHECK(cor_discardable_alloc(NULL, 16384, NULL, &extra, &access) == COR_LIMIT_EXCEEDED);

    cor_discardable_memory_stats_t stats;
    CHECK(cor_discardable_allocator_stats(NULL, &stats) == COR_OK);
    CHECK(stats.limit_bytes == 8192 && stats.resident_bytes == 8192 && stats.protected_bytes == 8192);

    // An access outlives its reference, and keeps the backing resident.
    CHECK(cor_discardable_free(second) == COR_OK);
    CHECK(cor_discardable_data(second_access) != NULL);
    CHECK(cor_discardable_unlock(second_access) == COR_OK);
    CHECK(cor_discardable_allocator_stats(allocator, &stats) == COR_OK);
    CHECK(stats.resident_bytes == 4096);

    CHECK(cor_discardable_allocator_release(allocator) == COR_BUSY);
    CHECK(cor_discardable_unlock(third_access) == COR_OK);
    CHECK(cor_discardable_free(third) == COR_OK);
    CHECK(cor_discardable_free(first) == COR_OK);
    CHECK(cor_discardable_allocator_release(allocator) == COR_BUSY);
    CHECK(cor_discardable_allocator_set_default(NULL) == COR_OK);
    CHECK(cor_discardable_allocator_release(allocator) == COR_OK);
    return 0;
}

static int stream(void) {
    const int32_t devices[] = { 0 };
    cor_stream_scheduler_t* scheduler = NULL;
    CHECK(cor_stream_scheduler_create(devices, 1, &scheduler) == COR_OK);
    cor_stream_scheduler_t* other = NULL;
    CHECK(cor_stream_scheduler_create(NULL, 0, &other) == COR_CONFLICT);
    CHECK(cor_stream_client_create(NULL, "model", &(cor_stream_client_t*){ NULL }) == COR_NOT_FOUND);
    CHECK(cor_stream_scheduler_set_default(scheduler) == COR_OK);

    // The host sets a label's objectives before its model loads.
    const cor_stream_objective_t objectives[] = {
        { .type = COR_STREAM_OBJECTIVE_TYPE_RATE, .target = { .type = COR_STREAM_VALUE_TYPE_FLOAT64, .data = { .f64 = 30.0 } } },
        { .type = COR_STREAM_OBJECTIVE_TYPE_FIRST_UNIT, .target = { .type = COR_STREAM_VALUE_TYPE_INT64, .data = { .i64 = 1 } } }
    };
    // Only the rate objective is scheduled so far.
    CHECK(cor_stream_scheduler_set_objectives(NULL, "model", objectives, 2) == COR_UNSUPPORTED);
    CHECK(cor_stream_scheduler_set_objectives(NULL, "model", objectives, 1) == COR_OK);
    const cor_stream_objective_t repeated[] = { objectives[0], objectives[0] };
    CHECK(cor_stream_scheduler_set_objectives(scheduler, "model", repeated, 2) == COR_INVALID_ARGUMENT);
    CHECK(cor_stream_scheduler_set_objectives(scheduler, "", objectives, 1) == COR_INVALID_ARGUMENT);

    cor_stream_client_t* client = NULL;
    CHECK(cor_stream_client_create(NULL, "model", &client) == COR_OK);

    cor_stream_queue_t* compute = NULL;
    cor_stream_queue_t* transfer = NULL;
    CHECK(cor_stream_queue_create(client, 1, COR_STREAM_TYPE_COMPUTE, 0, &compute) == COR_INVALID_ARGUMENT);
    CHECK(cor_stream_queue_create(client, 0, COR_STREAM_TYPE_COMPUTE, 0, &compute) == COR_OK);
    CHECK(cor_stream_queue_create(client, 0, COR_STREAM_TYPE_TRANSFER, 0, &transfer) == COR_OK);

    // The host reads back what loaded, and what each label is held to.
    uint64_t generation = 0;
    CHECK(cor_stream_scheduler_generation(NULL, &generation) == COR_OK && generation > 0);
    uint32_t count = 0;
    CHECK(cor_stream_scheduler_clients(NULL, NULL, &count) == COR_OK && count == 1);
    cor_stream_client_t* observed[4] = { NULL };
    count = 4;
    CHECK(cor_stream_scheduler_clients(scheduler, observed, &count) == COR_OK && count == 1);
    CHECK(observed[0] != NULL && observed[0] != client && observed[1] == NULL);
    uint64_t id = 0;
    uint64_t own_id = 0;
    CHECK(cor_stream_client_id(observed[0], &id) == COR_OK);
    CHECK(cor_stream_client_id(client, &own_id) == COR_OK && id == own_id);
    const char* label = NULL;
    CHECK(cor_stream_client_label(observed[0], &label) == COR_OK);
    CHECK(label && strcmp(label, "model") == 0);
    int32_t device_ids[4] = { -1, -1, -1, -1 };
    // The input count is ignored without an array.
    uint32_t device_count = 99;
    CHECK(cor_stream_client_devices(observed[0], NULL, &device_count) == COR_OK && device_count == 1);
    device_count = 4;
    CHECK(cor_stream_client_devices(observed[0], device_ids, &device_count) == COR_OK);
    CHECK(device_count == 1 && device_ids[0] == 0 && device_ids[1] == -1);
    cor_stream_value_t target;
    CHECK(cor_stream_client_objective(observed[0], COR_STREAM_OBJECTIVE_TYPE_RATE, &target) == COR_OK);
    CHECK(target.type == COR_STREAM_VALUE_TYPE_FLOAT64 && target.data.f64 == 30.0);
    CHECK(cor_stream_client_objective(observed[0], COR_STREAM_OBJECTIVE_TYPE_FIRST_UNIT, &target) == COR_NOT_FOUND);

    // An observing handle cannot create queues, and releasing it leaves the
    // client attached.
    cor_stream_queue_t* stray = NULL;
    CHECK(cor_stream_queue_create(observed[0], 0, COR_STREAM_TYPE_COMPUTE, 0, &stray) == COR_INVALID_ARGUMENT);

    // Clearing a label's objectives does not change the generation.
    CHECK(cor_stream_scheduler_set_objectives(scheduler, "model", NULL, 0) == COR_OK);
    uint64_t cleared = 0;
    CHECK(cor_stream_scheduler_generation(scheduler, &cleared) == COR_OK && cleared == generation);
    CHECK(cor_stream_client_objective(observed[0], COR_STREAM_OBJECTIVE_TYPE_RATE, &target) == COR_NOT_FOUND);
    CHECK(cor_stream_client_release(observed[0]) == COR_OK);
    CHECK(cor_stream_scheduler_clients(scheduler, NULL, &count) == COR_OK && count == 1);

    cor_stream_work_t* work = NULL;
    CHECK(cor_stream_work_create(7, &work) == COR_OK);
    const cor_stream_value_t step = { .type = COR_STREAM_VALUE_TYPE_INT64, .data = { .i64 = 1 } };
    CHECK(cor_stream_work_set(work, COR_STREAM_KEY_STEP, step) == COR_OK);
    CHECK(cor_stream_work_set(work, COR_STREAM_KEY_UNITS, step) == COR_INVALID_ARGUMENT);
    CHECK(cor_stream_work_set(work, "cor.unknown", step) == COR_INVALID_ARGUMENT);
    CHECK(cor_stream_work_set(work, "batch", step) == COR_OK);

    cor_stream_token_t* copied = NULL;
    CHECK(cor_stream_submit(transfer, NULL, NULL, 0, launch, NULL, &copied) == COR_OK);
    cor_stream_token_t* launched = NULL;
    const cor_stream_token_t* after[] = { copied };
    CHECK(cor_stream_submit(compute, work, after, 1, launch, NULL, &launched) == COR_OK);
    CHECK(cor_stream_token_wait(launched) == COR_OK);
    CHECK(launches == 2);

    // A failed enqueue skips the dependent callback and passes its status on.
    const cor_status_t failure = COR_INTERNAL;
    cor_stream_token_t* failed = NULL;
    CHECK(cor_stream_submit(compute, work, NULL, 0, launch, (void*)&failure, &failed) == COR_OK);
    cor_stream_token_t* skipped = NULL;
    const cor_stream_token_t* failed_after[] = { failed };
    CHECK(cor_stream_submit(compute, NULL, failed_after, 1, launch, NULL, &skipped) == COR_OK);
    CHECK(cor_stream_token_wait(failed) == COR_INTERNAL);
    CHECK(cor_stream_token_wait(skipped) == COR_INTERNAL);
    CHECK(launches == 3);

    // A failure skips its dependents alone. The queue still takes work.
    cor_stream_token_t* resumed = NULL;
    CHECK(cor_stream_submit(compute, work, NULL, 0, launch, NULL, &resumed) == COR_OK);
    CHECK(cor_stream_token_wait(resumed) == COR_OK);
    CHECK(launches == 4);
    cor_stream_token_release(resumed);
    cor_stream_work_release(work);

    CHECK(cor_stream_client_release(client) == COR_BUSY);
    CHECK(cor_stream_queue_release(compute) == COR_OK);
    CHECK(cor_stream_queue_release(transfer) == COR_OK);
    CHECK(cor_stream_client_release(client) == COR_OK);
    CHECK(cor_stream_scheduler_set_default(NULL) == COR_OK);
    // Tokens outlive their queue but not their scheduler.
    CHECK(cor_stream_scheduler_release(scheduler) == COR_BUSY);
    cor_stream_token_release(copied);
    cor_stream_token_release(launched);
    cor_stream_token_release(failed);
    cor_stream_token_release(skipped);
    CHECK(cor_stream_scheduler_release(scheduler) == COR_OK);
    return 0;
}

int main(
    int argc,
    char** argv
) {
    CHECK(argc == 2);
    CHECK(dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) != NULL);
    CHECK(cor_abi_version() == COR_ABI_VERSION);
    return discardable() || stream();
}
