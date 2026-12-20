/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

#pragma once

#include <array>
#include <atomic>
#include <concepts>
#include <cstdint>
#include <memory>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "corby/corby.h"

namespace corby {

/**
 * A status with the value it produced. The value is meaningful only when
 * the status is COR_OK.
 */
template <typename T>
struct Result {
    cor_status_t status = COR_INTERNAL;
    T value{};

    explicit operator bool() const noexcept {
        return status == COR_OK;
    }
};

/**
 * Move-only owner of a Corby handle whose release can be refused. The
 * destructor releases the handle and ignores a refusal, which leaves the
 * native object alive. Call close() to see the status instead. A handle
 * must outlive the handles created from it.
 */
template <typename T, cor_status_t (*Release)(T*)>
class Handle {
public:
    Handle() = default;
    explicit Handle(T* raw) noexcept : raw_(raw) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) noexcept : raw_(std::exchange(other.raw_, nullptr)) {}
    // Assignment would have to release the current handle, and could not
    // report a refusal.
    Handle& operator=(Handle&&) = delete;
    ~Handle() noexcept { (void)close(); }

    T* get() const noexcept { return raw_; }

    explicit operator bool() const noexcept { return raw_ != nullptr; }

    cor_status_t close() noexcept {
        const auto status = Release(raw_);
        if (status == COR_OK)
            raw_ = nullptr;
        return status;
    }

protected:
    T* raw_ = nullptr;
};

/**
 * Whether the Corby implementation in this process matches these headers.
 */
inline bool compatible() noexcept {
    return cor_abi_version() == COR_ABI_VERSION;
}

/**
 * An access to an allocation's backing. Finish every use of data(),
 * including asynchronous copies, before it is destroyed.
 */
class Access : public Handle<cor_discardable_access_t, cor_discardable_unlock> {
public:
    using Handle::Handle;

    void* data() const noexcept {
        return cor_discardable_data(get());
    }
};

/**
 * A weak reference to an allocation. Destroying it frees the allocation
 * once no access protects it.
 */
class Reference : public Handle<cor_discardable_ref_t, cor_discardable_free> {
public:
    using Handle::Handle;

    /**
     * A failed result with COR_NOT_FOUND means the backing was reclaimed.
     */
    Result<Access> lock() const noexcept {
        cor_discardable_access_t* raw = nullptr;
        const auto status = cor_discardable_lock(get(), &raw);
        return { .status = status, .value = Access(raw) };
    }
};

/**
 * A new allocation with its first access held.
 */
struct Allocation {
    Reference reference;
    Access access;
};

namespace detail {

inline Result<Allocation> allocate(
    cor_discardable_allocator_t* allocator,
    uint64_t bytes,
    const cor_discardable_alloc_options_t* options
) noexcept {
    cor_discardable_ref_t* reference = nullptr;
    cor_discardable_access_t* access = nullptr;
    const auto status = cor_discardable_alloc(
        allocator,
        bytes,
        options,
        &reference,
        &access
    );
    return {
        .status = status,
        .value = { .reference = Reference(reference), .access = Access(access) }
    };
}

inline Result<cor_discardable_memory_stats_t> allocator_stats(
    const cor_discardable_allocator_t* allocator
) noexcept {
    cor_discardable_memory_stats_t stats{};
    const auto status = cor_discardable_allocator_stats(allocator, &stats);
    return { .status = status, .value = stats };
}

}  // namespace detail

/**
 * Allocate from the process's default allocator.
 */
inline Result<Allocation> allocate(
    uint64_t bytes,
    const cor_discardable_alloc_options_t* options = nullptr
) noexcept {
    return detail::allocate(nullptr, bytes, options);
}

/**
 * Read the statistics of the process's default allocator.
 */
inline Result<cor_discardable_memory_stats_t> allocator_stats() noexcept {
    return detail::allocator_stats(nullptr);
}

/**
 * An allocator of discardable host memory. The host process creates one and
 * makes it the default. Unset the default before destroying it.
 */
class Allocator : public Handle<cor_discardable_allocator_t, cor_discardable_allocator_release> {
public:
    using Handle::Handle;

    static Result<Allocator> create(uint64_t limit_bytes) noexcept {
        cor_discardable_allocator_t* raw = nullptr;
        const auto status = cor_discardable_allocator_create(limit_bytes, &raw);
        return { .status = status, .value = Allocator(raw) };
    }

    static cor_status_t unset_default() noexcept {
        return cor_discardable_allocator_set_default(nullptr);
    }

    cor_status_t set_default() const noexcept {
        return get() ? cor_discardable_allocator_set_default(get()) : COR_INVALID_ARGUMENT;
    }

    Result<cor_discardable_memory_stats_t> stats() const noexcept {
        if (!get())
            return { .status = COR_INVALID_ARGUMENT };
        return detail::allocator_stats(get());
    }

    Result<Allocation> allocate(
        uint64_t bytes,
        const cor_discardable_alloc_options_t* options = nullptr
    ) const noexcept {
        if (!get())
            return { .status = COR_INVALID_ARGUMENT };
        return detail::allocate(get(), bytes, options);
    }
};

using Stream = cor_stream_native_t;
using Value = cor_stream_value_t;
using Dependencies = std::span<const cor_stream_token_t* const>;

template <std::integral T>
requires (!std::same_as<T, bool>)
constexpr Value value(T number) noexcept {
    return {
        .type = COR_STREAM_VALUE_TYPE_INT64,
        .data = { .i64 = static_cast<int64_t>(number) }
    };
}

constexpr Value value(float number) noexcept {
    return {
        .type = COR_STREAM_VALUE_TYPE_FLOAT32,
        .data = { .f32 = number }
    };
}

constexpr Value value(double number) noexcept {
    return {
        .type = COR_STREAM_VALUE_TYPE_FLOAT64,
        .data = { .f64 = number }
    };
}

constexpr Value value(bool flag) noexcept {
    return {
        .type = COR_STREAM_VALUE_TYPE_BOOL,
        .data = { .boolean = flag }
    };
}

/**
 * The string is borrowed until the value is handed to Corby.
 */
constexpr Value value(const char* string) noexcept {
    return {
        .type = COR_STREAM_VALUE_TYPE_STRING,
        .data = { .string = string }
    };
}

constexpr cor_stream_objective_t objective(
    cor_stream_objective_type_t type,
    double target
) noexcept {
    return { .type = type, .target = value(target) };
}

/**
 * Describes a kind of submission. One descriptor can be reused for every
 * submission of that kind.
 */
class Work {
public:
    static Result<Work> create(uint64_t id = 0) noexcept {
        cor_stream_work_t* raw = nullptr;
        const auto status = cor_stream_work_create(id, &raw);
        Work work;
        work.raw_.reset(raw);
        return { .status = status, .value = std::move(work) };
    }

    const cor_stream_work_t* get() const noexcept { return raw_.get(); }

    cor_status_t set(
        const char* key,
        Value entry
    ) noexcept {
        return cor_stream_work_set(raw_.get(), key, entry);
    }

    template <typename T>
    requires requires(T entry) { { corby::value(entry) } -> std::same_as<Value>; }
    cor_status_t set(
        const char* key,
        T entry
    ) noexcept {
        return set(key, corby::value(entry));
    }

private:
    std::unique_ptr<cor_stream_work_t, decltype(&cor_stream_work_release)> raw_{
        nullptr, cor_stream_work_release
    };
};

namespace detail {

struct QueueProgress {
    std::atomic<uint64_t> completed = 0;
};

template <typename Callable>
cor_status_t invoke_enqueue(
    Callable& enqueue,
    Stream stream
) noexcept {
    using Return = std::invoke_result_t<Callable&, Stream>;
    static_assert(
        std::is_same_v<Return, void> || std::is_same_v<Return, cor_status_t>,
        "Enqueue must return void or cor_status_t"
    );
    try {
        if constexpr (std::is_same_v<Return, cor_status_t>) {
            return enqueue(stream);
        } else {
            enqueue(stream);
            return COR_OK;
        }
    } catch (...) {
        return COR_INTERNAL;
    }
}

}  // namespace detail

class Client;
class Queue;

/**
 * An owned handle to one submission. Destroying it never waits.
 */
class Token {
public:
    Token() = default;

    const cor_stream_token_t* get() const noexcept {
        return raw_.get();
    }

    cor_status_t wait() const noexcept {
        if (!raw_)
            return COR_INVALID_ARGUMENT;
        const auto status = cor_stream_token_wait(raw_.get());
        if (status == COR_OK && progress_) {
            auto completed = progress_->completed.load(std::memory_order_relaxed);
            while (completed < sequence_ && !progress_->completed.compare_exchange_weak(
                completed,
                sequence_,
                std::memory_order_release,
                std::memory_order_relaxed
            )) {}
        }
        return status;
    }

private:
    friend class Queue;

    Token(
        cor_stream_token_t* raw,
        std::shared_ptr<detail::QueueProgress> progress,
        uint64_t sequence
    ) noexcept : raw_(raw, cor_stream_token_release), progress_(std::move(progress)), sequence_(sequence) {}

    std::unique_ptr<cor_stream_token_t, decltype(&cor_stream_token_release)> raw_{
        nullptr, cor_stream_token_release
    };
    std::shared_ptr<detail::QueueProgress> progress_;
    uint64_t sequence_ = 0;
};

/**
 * Borrow the tokens until the consuming submission returns.
 */
template <std::same_as<Token>... Tokens>
auto after(const Tokens&... tokens) noexcept {
    return std::array<const cor_stream_token_t*, sizeof...(Tokens)>{ tokens.get()... };
}

inline cor_status_t wait(const Token& token) noexcept {
    return token.wait();
}

/**
 * An ordered queue that owns the callables submitted to it. One host thread
 * submits to a queue. Callbacks run on a Corby thread with the stream
 * chosen for each submission.
 *
 * The queue keeps each callable until a wait on its token, or on a later
 * token from the same queue, succeeds. A caller that never waits keeps
 * every callable alive until the queue closes.
 */
class Queue {
public:
    Queue() = default;
    Queue(const Queue&) = delete;
    Queue& operator=(const Queue&) = delete;
    Queue& operator=(Queue&&) = delete;

    Queue(Queue&& other) noexcept
        : raw_(std::exchange(other.raw_, nullptr)), pending_(std::move(other.pending_)),
          progress_(std::move(other.progress_)), accepted_(other.accepted_),
          released_(other.released_)
    {
    }

    ~Queue() noexcept {
        if (close() == COR_OK)
            return;
        // A refused close leaves the native queue alive, and it may still
        // call into callables whose completion was never confirmed. Leak
        // those instead of freeing storage a callback can reach.
        reclaim_completed();
        for (auto& context : pending_)
            (void)context.release();
    }

    cor_stream_queue_t* get() const noexcept {
        return raw_;
    }

    explicit operator bool() const noexcept {
        return raw_ != nullptr;
    }

    cor_status_t close() noexcept {
        if (!raw_)
            return COR_OK;
        const auto status = cor_stream_queue_release(raw_);
        if (status == COR_OK) {
            raw_ = nullptr;
            pending_.clear();
        }
        return status;
    }

private:
    friend class Client;

    template <typename Callable>
    friend Result<Token> submit(
        Queue& queue,
        const Work& work,
        Dependencies dependencies,
        Callable&& enqueue
    ) noexcept;

    template <typename Callable>
    friend Result<Token> submit(
        Queue& queue,
        Dependencies dependencies,
        Callable&& enqueue
    ) noexcept;

    struct Pending {
        virtual ~Pending() noexcept = default;
    };

    template <typename Callable>
    struct Invocation : Pending {
        static_assert(std::is_nothrow_destructible_v<Callable>);

        template <typename F>
        explicit Invocation(F&& enqueue) : enqueue(std::forward<F>(enqueue)) {}

        static cor_status_t call(
            Stream stream,
            void* context
        ) noexcept {
            auto& invocation = *static_cast<Invocation*>(context);
            return detail::invoke_enqueue(invocation.enqueue, stream);
        }

        // A transfer can read captured host storage after the enqueue call
        // returns, so captures retire with the completion token.
        Callable enqueue;
    };

    explicit Queue(cor_stream_queue_t* raw) noexcept : raw_(raw) {}

    void reclaim_completed() noexcept {
        if (!progress_)
            return;
        const auto completed = progress_->completed.load(std::memory_order_acquire);
        if (completed > released_) {
            pending_.erase(pending_.begin(), pending_.begin() + (completed - released_));
            released_ = completed;
        }
    }

    template <typename Callable>
    Result<Token> submit_impl(
        const cor_stream_work_t* work,
        Dependencies dependencies,
        Callable&& enqueue
    ) noexcept {
        if (!raw_ || dependencies.size() > UINT32_MAX)
            return { .status = COR_INVALID_ARGUMENT };
        const auto* after = dependencies.empty() ? nullptr : dependencies.data();
        const auto after_count = static_cast<uint32_t>(dependencies.size());

        reclaim_completed();
        using Task = Invocation<std::decay_t<Callable>>;
        Task* context;
        try {
            if (!progress_)
                progress_ = std::make_shared<detail::QueueProgress>();
            auto task = std::make_unique<Task>(std::forward<Callable>(enqueue));
            context = task.get();
            pending_.push_back(std::move(task));
        } catch (...) {
            return { .status = COR_INTERNAL };
        }
        cor_stream_token_t* token = nullptr;
        const auto status = cor_stream_submit(
            raw_,
            work,
            after,
            after_count,
            Task::call,
            context,
            &token
        );
        if (status != COR_OK) {
            pending_.pop_back();
            return { .status = status };
        }
        return { .status = status, .value = Token(token, progress_, ++accepted_) };
    }

    cor_stream_queue_t* raw_ = nullptr;
    std::vector<std::unique_ptr<Pending>> pending_;
    std::shared_ptr<detail::QueueProgress> progress_;
    uint64_t accepted_ = 0;
    uint64_t released_ = 0;
};

/**
 * A handle to one loaded model's membership of a scheduler. The model's own
 * handle owns the membership: destroy its queues first. A handle from
 * Scheduler::clients() only observes it.
 */
class Client : public Handle<cor_stream_client_t, cor_stream_client_release> {
public:
    using Handle::Handle;

    /**
     * Create a client of the process's default scheduler.
     */
    static Result<Client> create(const char* label = nullptr) noexcept {
        cor_stream_client_t* raw = nullptr;
        const auto status = cor_stream_client_create(nullptr, label, &raw);
        return { .status = status, .value = Client(raw) };
    }

    Result<Queue> create_queue(
        int32_t device_id,
        cor_stream_type_t type,
        uint32_t flags = 0
    ) const noexcept {
        cor_stream_queue_t* raw = nullptr;
        const auto status = cor_stream_queue_create(get(), device_id, type, flags, &raw);
        return { .status = status, .value = Queue(raw) };
    }

    Result<uint64_t> id() const noexcept {
        Result<uint64_t> result;
        result.status = cor_stream_client_id(get(), &result.value);
        return result;
    }

    /**
     * The value is nullptr for an unlabeled client, and lives as long as
     * this handle.
     */
    Result<const char*> label() const noexcept {
        Result<const char*> result;
        result.status = cor_stream_client_label(get(), &result.value);
        return result;
    }

    Result<std::vector<int32_t>> devices() const noexcept {
        Result<std::vector<int32_t>> result;
        try {
            uint32_t count = 0;
            do {
                result.value.resize(count);
                result.status = cor_stream_client_devices(get(), result.value.data(), &count);
            } while (result.status == COR_OK && count > result.value.size());
            result.value.resize(count);
        } catch (...) {
            result.status = COR_INTERNAL;
        }
        return result;
    }

    /**
     * A failed result with COR_NOT_FOUND means the client has no objective
     * of that type.
     */
    Result<Value> objective(cor_stream_objective_type_t type) const noexcept {
        Result<Value> result;
        result.status = cor_stream_client_objective(get(), type, &result.value);
        return result;
    }
};

/**
 * Schedules the stream work of every client on a set of devices. The host
 * process creates one and makes it the default. Unset the default before
 * destroying it.
 */
class Scheduler : public Handle<cor_stream_scheduler_t, cor_stream_scheduler_release> {
public:
    using Handle::Handle;

    /**
     * An empty list binds every CUDA device visible to the process.
     */
    static Result<Scheduler> create(std::span<const int32_t> device_ids = {}) noexcept {
        if (device_ids.size() > UINT32_MAX)
            return { .status = COR_INVALID_ARGUMENT };
        cor_stream_scheduler_t* raw = nullptr;
        const auto status = cor_stream_scheduler_create(
            device_ids.empty() ? nullptr : device_ids.data(),
            static_cast<uint32_t>(device_ids.size()),
            &raw
        );
        return { .status = status, .value = Scheduler(raw) };
    }

    static cor_status_t unset_default() noexcept {
        return cor_stream_scheduler_set_default(nullptr);
    }

    cor_status_t set_default() const noexcept {
        return get() ? cor_stream_scheduler_set_default(get()) : COR_INVALID_ARGUMENT;
    }

    Result<Client> create_client(const char* label = nullptr) const noexcept {
        if (!get())
            return { .status = COR_INVALID_ARGUMENT };
        cor_stream_client_t* raw = nullptr;
        const auto status = cor_stream_client_create(get(), label, &raw);
        return { .status = status, .value = Client(raw) };
    }

    /**
     * Replace the objectives of every client with a label, including
     * clients created later. An empty list clears them.
     */
    cor_status_t set_objectives(
        const char* label,
        std::span<const cor_stream_objective_t> objectives
    ) const noexcept {
        if (!get() || objectives.size() > UINT32_MAX)
            return COR_INVALID_ARGUMENT;
        return cor_stream_scheduler_set_objectives(
            get(),
            label,
            objectives.empty() ? nullptr : objectives.data(),
            static_cast<uint32_t>(objectives.size())
        );
    }

    Result<uint64_t> generation() const noexcept {
        if (!get())
            return { .status = COR_INVALID_ARGUMENT };
        Result<uint64_t> result;
        result.status = cor_stream_scheduler_generation(get(), &result.value);
        return result;
    }

    /**
     * Handles that observe the scheduler's clients, in the order they were
     * created.
     */
    Result<std::vector<Client>> clients() const noexcept {
        if (!get())
            return { .status = COR_INVALID_ARGUMENT };
        Result<std::vector<Client>> result;
        std::vector<cor_stream_client_t*> raw;
        // Handles in raw not yet adopted by result.value.
        auto release = [&raw] {
            for (auto* client : raw)
                (void)cor_stream_client_release(client);
            raw.clear();
        };
        try {
            uint32_t count = 0;
            do {
                release();
                // Leave room for clients created between the two calls.
                raw.assign(count + 4, nullptr);
                count = static_cast<uint32_t>(raw.size());
                result.status = cor_stream_scheduler_clients(get(), raw.data(), &count);
                if (result.status != COR_OK)
                    return result;
            } while (count > raw.size());
            raw.resize(count);
            result.value.reserve(count);
            for (auto* client : raw)
                result.value.emplace_back(client);
            raw.clear();
        } catch (...) {
            release();
            result.status = COR_INTERNAL;
        }
        return result;
    }
};

/**
 * Submit a callable that takes the stream and returns void or cor_status_t.
 * The queue owns a copy or move of it. Values its captures refer to must
 * live through the enqueue call, and GPU storage through completion.
 */
template <typename Callable>
Result<Token> submit(
    Queue& queue,
    const Work& work,
    Dependencies dependencies,
    Callable&& enqueue
) noexcept {
    if (!work.get())
        return { .status = COR_INVALID_ARGUMENT };
    return queue.submit_impl(
        work.get(),
        dependencies,
        std::forward<Callable>(enqueue)
    );
}

template <typename Callable>
Result<Token> submit(
    Queue& queue,
    Dependencies dependencies,
    Callable&& enqueue
) noexcept {
    return queue.submit_impl(
        nullptr,
        dependencies,
        std::forward<Callable>(enqueue)
    );
}

template <typename Callable>
Result<Token> submit(
    Queue& queue,
    const Work& work,
    Callable&& enqueue
) noexcept {
    return submit(queue, work, Dependencies{}, std::forward<Callable>(enqueue));
}

template <typename Callable>
Result<Token> submit(
    Queue& queue,
    Callable&& enqueue
) noexcept {
    return submit(queue, Dependencies{}, std::forward<Callable>(enqueue));
}

}  // namespace corby
