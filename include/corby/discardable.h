/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

#pragma once

#include <stddef.h>

#include "corby/types.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma region --Types--
/*!
 @struct cor_discardable_allocator_t

 @abstract Discardable memory allocator.

 @discussion An allocator provides host memory, up to a fixed byte limit, that Corby can reclaim when it is not
 in use. The host process creates an allocator and makes it the default, and the models in the process share it
 by passing `NULL` where an allocator is expected.

 On systems with a supported GPU, protected memory is ready for asynchronous copies between host and device.
 Do not register or unregister allocator memory with the device yourself.

 Handles and pointers are valid only in the process that obtained them. Distinct handles can be used from
 different threads at once. A call that consumes a handle MUST be synchronized against every other use of that
 handle. Copying a handle does not retain it.
*/
typedef struct cor_discardable_allocator cor_discardable_allocator_t;

/*!
 @struct cor_discardable_ref_t

 @abstract Discardable allocation reference.

 @discussion An owned weak reference to an allocation. It identifies the allocation but does not keep its memory
 alive. Once the memory is reclaimed, the reference stays valid and every lock on it misses.
 Call `cor_discardable_free` even after a miss.
*/
typedef struct cor_discardable_ref cor_discardable_ref_t;

/*!
 @struct cor_discardable_access_t

 @abstract Discardable allocation access.

 @discussion Owned protection for an allocation's memory. While any access exists, the memory cannot be reclaimed
 or moved. Every access MUST be unlocked exactly once. Several accesses can exist at once, and they do not
 serialize reads or writes. An access stays valid after the allocation's reference is freed.

 An access protects the lifetime of memory and nothing else. Initializing and synchronizing its contents is the
 caller's responsibility. Keep an access alive through every CPU and GPU use of its memory, including queued work
 and asynchronous copies.
*/
typedef struct cor_discardable_access cor_discardable_access_t;

/*!
 @typedef cor_discardable_discard_fn

 @abstract Discard callback.

 @discussion Tell the owner that an allocation's memory was reclaimed.
 The callback runs at most once, after the memory is invalid, and can run on any thread.
 It does not run when the reference is freed. Return promptly and do not throw across the C boundary.
 The callback can call Corby, but freeing its own reference returns `COR_BUSY` until the callback returns.

 @param context
 The allocation's `discard_context`. Can be `NULL`.
*/
typedef void (*cor_discardable_discard_fn)(void* context);

/*!
 @struct cor_discardable_alloc_options_t

 @abstract Allocation options.

 @discussion Optional settings for an allocation.
*/
typedef struct cor_discardable_alloc_options {

    /*!
     @abstract Alignment of the allocation's base address, in bytes.

     @discussion Zero selects alignment suitable for `max_align_t`.
     Any other value MUST be a power of two.
    */
    uint64_t alignment;

    /*!
     @abstract Called after Corby reclaims this allocation. Can be `NULL`.
    */
    cor_discardable_discard_fn on_discard;

    /*!
     @abstract Passed unchanged to `on_discard`.

     @discussion MUST remain valid until `cor_discardable_free` succeeds.
    */
    void* discard_context;
} cor_discardable_alloc_options_t;

/*!
 @struct cor_discardable_memory_stats_t

 @abstract Allocator statistics.

 @discussion A consistent snapshot of the allocator's memory accounting.
*/
typedef struct cor_discardable_memory_stats {

    /*!
     @abstract Configured memory limit, in bytes.
    */
    uint64_t limit_bytes;

    /*!
     @abstract Memory currently held by the allocator, in bytes.

     @discussion Never exceeds `limit_bytes`.
    */
    uint64_t committed_bytes;

    /*!
     @abstract Memory charged to allocations that have not been reclaimed, in bytes.
    */
    uint64_t resident_bytes;

    /*!
     @abstract The part of `resident_bytes` protected by at least one access, in bytes.
    */
    uint64_t protected_bytes;

    /*!
     @abstract Memory available for new allocations, in bytes.
    */
    uint64_t free_bytes;

    /*!
     @abstract Memory used by the allocator itself, in bytes.
    */
    uint64_t overhead_bytes;
} cor_discardable_memory_stats_t;
#pragma endregion


#pragma region --Allocator--
/*!
 @function cor_discardable_allocator_create

 @abstract Create an allocator.

 @discussion Create an allocator with a fixed memory limit.

 @param limit_bytes
 Memory limit in bytes. MUST be nonzero.

 @param result
 Created allocator. MUST NOT be `NULL`. Receives `NULL` on failure.
*/
cor_status_t cor_discardable_allocator_create(
    uint64_t limit_bytes,
    cor_discardable_allocator_t** result
);

/*!
 @function cor_discardable_allocator_release

 @abstract Release an allocator.

 @discussion Release an allocator and its memory.
 Only `COR_OK` consumes the handle.

 @param allocator
 Allocator. Can be `NULL`, which does nothing.

 @returns
 `COR_BUSY` while any reference or access to one of its allocations exists, or while it is the default allocator.
*/
cor_status_t cor_discardable_allocator_release(
    cor_discardable_allocator_t* allocator
);

/*!
 @function cor_discardable_allocator_set_default

 @abstract Set the default allocator.

 @discussion Make an allocator the process's default, which is the allocator that a `NULL` argument refers to.
 The default MUST be unset before its allocator can be released.
 Replacing the default affects later calls only. An allocation stays with the allocator that made it.

 @param allocator
 Allocator. Can be `NULL`, which leaves the process with no default.
*/
cor_status_t cor_discardable_allocator_set_default(
    cor_discardable_allocator_t* allocator
);

/*!
 @function cor_discardable_allocator_stats

 @abstract Get the allocator statistics.

 @discussion Get the allocator statistics.

 @param allocator
 Allocator. Can be `NULL`, which selects the default allocator.

 @param result
 Allocator statistics. MUST NOT be `NULL`.

 @returns
 `COR_NOT_FOUND` if `allocator` is `NULL` and the process has no default.
*/
cor_status_t cor_discardable_allocator_stats(
    const cor_discardable_allocator_t* allocator,
    cor_discardable_memory_stats_t* result
);
#pragma endregion


#pragma region --Allocation--
/*!
 @function cor_discardable_alloc

 @abstract Allocate discardable memory.

 @discussion Allocate discardable memory, already protected by an access.
 Unlock the access when done with the memory, after which Corby may reclaim it.
 Initial contents are unspecified. Allocating may reclaim other unprotected allocations, but never waits.

 @param allocator
 Allocator. Can be `NULL`, which selects the default allocator.

 @param bytes
 Allocation size in bytes. MUST be nonzero.

 @param options
 Allocation options. Can be `NULL`, which selects alignment suitable for `max_align_t` and no callback.

 @param reference
 Owned weak reference. MUST NOT be `NULL`. Receives `NULL` on failure.

 @param access
 Owned access. MUST NOT be `NULL`. Receives `NULL` on failure.

 @returns
 `COR_BUSY` if there is not enough unprotected memory to satisfy the request.
 `COR_LIMIT_EXCEEDED` if the request can never fit within the allocator's limit.
 `COR_NOT_FOUND` if `allocator` is `NULL` and the process has no default.
*/
cor_status_t cor_discardable_alloc(
    cor_discardable_allocator_t* allocator,
    uint64_t bytes,
    const cor_discardable_alloc_options_t* options,
    cor_discardable_ref_t** reference,
    cor_discardable_access_t** access
);

/*!
 @function cor_discardable_free

 @abstract Free a discardable allocation.

 @discussion Free a weak reference, including one whose memory was already reclaimed.
 Existing accesses stay valid, and the memory is released once the last one is unlocked.
 Once the call succeeds, no discard callback is running and none can start.
 Only `COR_OK` consumes the reference.

 @param reference
 Weak reference. Can be `NULL`, which does nothing.

 @returns
 `COR_BUSY` while a discard callback for this reference is running; retry after it returns.
*/
cor_status_t cor_discardable_free(cor_discardable_ref_t* reference);

/*!
 @function cor_discardable_lock

 @abstract Lock a discardable allocation.

 @discussion Protect an allocation's memory, or report that it was reclaimed.
 A reclaimed reference stays valid and owned by the caller.
 Success says nothing about whether the contents are initialized.
 Several threads can lock the same reference at once.

 @param reference
 Weak reference.

 @param access
 Owned access. MUST NOT be `NULL`. Receives `NULL` on failure.

 @returns
 `COR_NOT_FOUND` if the memory was reclaimed.
*/
cor_status_t cor_discardable_lock(
    const cor_discardable_ref_t* reference,
    cor_discardable_access_t** access
);

/*!
 @function cor_discardable_data

 @abstract Get the allocation data.

 @discussion Get the base address of the memory an access protects.
 The address holds the requested number of bytes at the requested alignment, and stays valid until the access is
 unlocked, even if the allocation's reference is freed first.

 @param access
 Access. MUST NOT be `NULL` or unlocked.

 @returns Base address of the protected memory.
*/
void* cor_discardable_data(const cor_discardable_access_t* access);

/*!
 @function cor_discardable_unlock

 @abstract Unlock a discardable allocation.

 @discussion Remove an access's protection. Call it only after every CPU and GPU use of the memory has finished.
 It does not wait for outstanding work. Pointers obtained through this access MUST NOT be used afterwards.
 Only `COR_OK` consumes the access.

 @param access
 Access. Can be `NULL`, which does nothing.
*/
cor_status_t cor_discardable_unlock(cor_discardable_access_t* access);
#pragma endregion

#ifdef __cplusplus
}
#endif
