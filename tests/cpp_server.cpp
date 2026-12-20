/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

// Runs the C++ wrappers against a server, loaded the way a host does. The
// server path is the first argument, under its versioned file name.

#include <array>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <dlfcn.h>

#include "corby/corby.hpp"

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1;                                                   \
        }                                                               \
    } while (0)

static int discardable() {
    auto allocator = corby::Allocator::create(uint64_t{ 1 } << 20);
    CHECK(allocator);
    CHECK(corby::allocate(4096).status == COR_NOT_FOUND);
    CHECK(allocator.value.set_default() == COR_OK);
    {
        auto allocation = corby::allocate(4096);
        CHECK(allocation);
        CHECK(allocation.value.access.data() != nullptr);
        auto second = allocation.value.reference.lock();
        CHECK(second);
        CHECK(second.value.data() == allocation.value.access.data());

        auto stats = corby::allocator_stats();
        CHECK(stats && stats.value.resident_bytes == 4096 && stats.value.protected_bytes == 4096);
        CHECK(allocator.value.close() == COR_BUSY);

        // Releasing every access leaves the allocation reclaimable.
        CHECK(allocation.value.access.close() == COR_OK);
        CHECK(second.value.close() == COR_OK);
        stats = allocator.value.stats();
        CHECK(stats && stats.value.protected_bytes == 0);
    }
    CHECK(allocator.value.close() == COR_BUSY);
    CHECK(corby::Allocator::unset_default() == COR_OK);
    CHECK(allocator.value.close() == COR_OK);
    CHECK(!allocator.value);
    return 0;
}

static int stream() {
    const auto devices = std::array<int32_t, 1>{ 0 };
    auto scheduler = corby::Scheduler::create(devices);
    CHECK(scheduler);
    CHECK(corby::Scheduler::create().status == COR_CONFLICT);
    CHECK(corby::Client::create("model").status == COR_NOT_FOUND);
    CHECK(scheduler.value.set_default() == COR_OK);
    {
        const auto objectives = std::array{
            corby::objective(COR_STREAM_OBJECTIVE_TYPE_RATE, 30.0),
            corby::objective(COR_STREAM_OBJECTIVE_TYPE_FIRST_UNIT, 0.5)
        };
        // Only the rate objective is scheduled so far.
        CHECK(scheduler.value.set_objectives("model", objectives) == COR_UNSUPPORTED);
        CHECK(scheduler.value.set_objectives("model", std::array{ objectives[0] }) == COR_OK);
        auto client = corby::Client::create("model");
        CHECK(client);
        CHECK(client.value.create_queue(1, COR_STREAM_TYPE_COMPUTE).status == COR_INVALID_ARGUMENT);
        auto compute = client.value.create_queue(0, COR_STREAM_TYPE_COMPUTE);
        auto transfer = client.value.create_queue(0, COR_STREAM_TYPE_TRANSFER);
        CHECK(compute && transfer);

        CHECK(scheduler.value.generation());
        auto clients = scheduler.value.clients();
        CHECK(clients && clients.value.size() == 1);
        const auto& observed = clients.value[0];
        CHECK(observed.id().value == client.value.id().value);
        const auto label = observed.label();
        CHECK(label && std::string_view(label.value) == "model");
        const auto devices = observed.devices();
        CHECK(devices && devices.value == std::vector<int32_t>{ 0 });
        const auto rate = observed.objective(COR_STREAM_OBJECTIVE_TYPE_RATE);
        CHECK(rate && rate.value.data.f64 == 30.0);
        CHECK(observed.objective(COR_STREAM_OBJECTIVE_TYPE_COMPLETION).status == COR_NOT_FOUND);
        CHECK(observed.create_queue(0, COR_STREAM_TYPE_COMPUTE).status == COR_INVALID_ARGUMENT);

        auto work = corby::Work::create(7);
        CHECK(work);
        CHECK(work.value.set(COR_STREAM_KEY_STEP, 1) == COR_OK);
        CHECK(work.value.set(COR_STREAM_KEY_UNITS, 8.0) == COR_OK);
        CHECK(work.value.set(COR_STREAM_KEY_UNITS, 8) == COR_INVALID_ARGUMENT);
        CHECK(work.value.set("phase", "decode") == COR_OK);

        // The queue owns each callable until a wait confirms its submission,
        // or a later one on the same queue, has completed.
        auto marker = std::make_shared<int>(0);
        int32_t launches = 0;
        auto copied = corby::submit(
            transfer.value,
            [marker, &launches](corby::Stream) {
                ++launches;
            }
        );
        CHECK(copied);
        CHECK(marker.use_count() == 2);
        auto launched = corby::submit(
            compute.value,
            work.value,
            corby::after(copied.value),
            [&launches](corby::Stream) {
                ++launches;
                return COR_OK;
            }
        );
        CHECK(launched);
        CHECK(corby::wait(launched.value) == COR_OK);
        CHECK(launches == 2);
        CHECK(marker.use_count() == 2);
        CHECK(corby::wait(copied.value) == COR_OK);
        auto next = corby::submit(transfer.value, [](corby::Stream) {});
        CHECK(next);
        CHECK(marker.use_count() == 1);

        // A throwing callable reports COR_INTERNAL instead of unwinding into
        // the server, and its dependents are skipped.
        auto thrown = corby::submit(
            compute.value,
            [](corby::Stream) {
                throw std::runtime_error("launch");
            }
        );
        CHECK(thrown);
        CHECK(thrown.value.wait() == COR_INTERNAL);
        auto skipped = corby::submit(
            compute.value,
            corby::after(thrown.value),
            [&launches](corby::Stream) {
                ++launches;
            }
        );
        CHECK(skipped);
        CHECK(skipped.value.wait() == COR_INTERNAL);
        CHECK(launches == 2);

        CHECK(client.value.close() == COR_BUSY);
        CHECK(compute.value.close() == COR_OK);
        CHECK(transfer.value.close() == COR_OK);
        CHECK(client.value.close() == COR_OK);
        CHECK(corby::Scheduler::unset_default() == COR_OK);
        // Tokens outlive their queue but not their scheduler.
        CHECK(scheduler.value.close() == COR_BUSY);
    }
    CHECK(scheduler.value.close() == COR_OK);
    return 0;
}

int main(
    int argc,
    char** argv
) {
    CHECK(argc == 2);
    CHECK(dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) != nullptr);
    CHECK(corby::compatible());
    return discardable() || stream();
}
