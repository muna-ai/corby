/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

// Compiled only. Instantiates every wrapper in corby.hpp.

#include <array>

#include "corby/corby.hpp"

cor_status_t corby_cpp_host() {
    if (!corby::compatible())
        return COR_UNSUPPORTED;

    auto allocator = corby::Allocator::create(uint64_t{ 1 } << 30);
    if (!allocator)
        return allocator.status;
    if (const auto status = allocator.value.set_default(); status != COR_OK)
        return status;

    const auto devices = std::array<int32_t, 2>{ 0, 1 };
    auto scheduler = corby::Scheduler::create(devices);
    if (!scheduler)
        return scheduler.status;
    if (const auto status = scheduler.value.set_default(); status != COR_OK)
        return status;
    const auto objectives = std::array{
        corby::objective(COR_STREAM_OBJECTIVE_TYPE_RATE, 30.0),
        corby::objective(COR_STREAM_OBJECTIVE_TYPE_FIRST_UNIT, 0.5)
    };
    (void)scheduler.value.set_objectives("model", objectives);
    auto client = scheduler.value.create_client("host");
    (void)scheduler.value.generation();
    if (auto clients = scheduler.value.clients()) {
        for (const auto& observed : clients.value) {
            (void)observed.id();
            (void)observed.label();
            (void)observed.devices();
            (void)observed.objective(COR_STREAM_OBJECTIVE_TYPE_RATE);
        }
    }
    (void)allocator.value.stats();
    (void)allocator.value.allocate(4096);

    (void)client.value.close();
    (void)corby::Scheduler::unset_default();
    (void)corby::Allocator::unset_default();
    return scheduler.value.close();
}

cor_status_t corby_cpp_model() {
    auto allocation = corby::allocate(4096);
    if (!allocation)
        return allocation.status;
    auto access = allocation.value.reference.lock();
    if (access)
        (void)access.value.data();
    (void)corby::allocator_stats();

    auto client = corby::Client::create("model");
    if (!client)
        return client.status;

    auto compute = client.value.create_queue(0, COR_STREAM_TYPE_COMPUTE);
    auto transfer = client.value.create_queue(0, COR_STREAM_TYPE_TRANSFER);
    if (!compute || !transfer)
        return COR_INTERNAL;

    auto work = corby::Work::create(7);
    if (!work)
        return work.status;
    (void)work.value.set(COR_STREAM_KEY_STEP, 1);
    (void)work.value.set(COR_STREAM_KEY_SESSIONS, int64_t{ 8 });
    (void)work.value.set(COR_STREAM_KEY_UNITS, 8.0);
    (void)work.value.set("half", 0.5f);
    (void)work.value.set("warm", true);
    (void)work.value.set("phase", "decode");

    auto copied = corby::submit(transfer.value, [](corby::Stream) {});
    if (!copied)
        return copied.status;
    auto launched = corby::submit(
        compute.value,
        work.value,
        corby::after(copied.value),
        [](corby::Stream) { return COR_OK; }
    );
    if (!launched)
        return launched.status;
    auto plain = corby::submit(compute.value, work.value, [](corby::Stream) {});
    auto bare = corby::submit(compute.value, corby::Dependencies{}, [](corby::Stream) {});
    (void)plain;
    (void)bare;
    return corby::wait(launched.value);
}
