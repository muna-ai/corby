/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "corby/types.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma region --Enumerations--
/*!
 @enum cor_stream_type_t

 @abstract Stream type.

 @discussion The kind of device work a queue carries.

 @constant COR_STREAM_TYPE_COMPUTE
 Kernels, library calls, graph replays and readback of their results.

 @constant COR_STREAM_TYPE_TRANSFER
 Copies between host and device memory.
*/
typedef enum cor_stream_type : uint32_t {
    COR_STREAM_TYPE_COMPUTE     = 0,
    COR_STREAM_TYPE_TRANSFER    = 1,
} cor_stream_type_t;

/*!
 @enum cor_stream_value_type_t

 @abstract Value data type.

 @discussion The data type of a value, which selects the active member of `cor_stream_value_t.data`.

 @constant COR_STREAM_VALUE_TYPE_FLOAT32
 IEEE 754 single precision 32-bit float, in `data.f32`.

 @constant COR_STREAM_VALUE_TYPE_FLOAT64
 IEEE 754 double precision 64-bit float, in `data.f64`.

 @constant COR_STREAM_VALUE_TYPE_INT64
 Signed 64-bit integer, in `data.i64`.

 @constant COR_STREAM_VALUE_TYPE_BOOL
 Boolean, in `data.boolean`.

 @constant COR_STREAM_VALUE_TYPE_STRING
 NUL-terminated UTF-8 string, in `data.string`.
*/
typedef enum cor_stream_value_type : uint32_t {
    COR_STREAM_VALUE_TYPE_FLOAT32    = 1,
    COR_STREAM_VALUE_TYPE_FLOAT64    = 2,
    COR_STREAM_VALUE_TYPE_INT64      = 3,
    COR_STREAM_VALUE_TYPE_BOOL       = 4,
    COR_STREAM_VALUE_TYPE_STRING     = 5,
} cor_stream_value_type_t;

/*!
 @enum cor_stream_objective_type_t

 @abstract Objective type.

 @discussion What an objective measures, which sets the unit of `cor_stream_objective_t.target`.

 @constant COR_STREAM_OBJECTIVE_TYPE_RATE
 Minimum units per second for each session, such as tokens per second.

 @constant COR_STREAM_OBJECTIVE_TYPE_FIRST_UNIT
 Maximum seconds from a session's start to its first unit, such as time to first token.

 @constant COR_STREAM_OBJECTIVE_TYPE_COMPLETION
 Maximum seconds from a session's start to its end, such as embedding latency.
*/
typedef enum cor_stream_objective_type : uint32_t {
    COR_STREAM_OBJECTIVE_TYPE_RATE          = 1,
    COR_STREAM_OBJECTIVE_TYPE_FIRST_UNIT    = 2,
    COR_STREAM_OBJECTIVE_TYPE_COMPLETION    = 3,
} cor_stream_objective_type_t;
#pragma endregion


#pragma region --Definitions--
/*!
 @constant COR_STREAM_KEY_STEP

 @abstract Serving step metadata key.

 @discussion An `INT64` identifier that changes with each serving step.

 Keys that begin with `cor.` are reserved, and describe a client's progress in serving steps, sessions and units.
 A session is one user or stream being served. A unit is whatever the client produces, such as a token, a second
 of audio, or an embedding. Set the reserved keys on every compute submission in a step.
*/
#define COR_STREAM_KEY_STEP         "cor.step"

/*!
 @constant COR_STREAM_KEY_SESSIONS

 @abstract Session count metadata key.

 @discussion An `INT64` count of the sessions being served in the step.
*/
#define COR_STREAM_KEY_SESSIONS     "cor.sessions"

/*!
 @constant COR_STREAM_KEY_UNITS

 @abstract Unit count metadata key.

 @discussion A `FLOAT64` count of the units the step produces across its sessions.
*/
#define COR_STREAM_KEY_UNITS        "cor.units"

/*!
 @constant COR_STREAM_KEY_STARTED

 @abstract Started session metadata key.

 @discussion An `INT64` count of the sessions that begin in the step.
*/
#define COR_STREAM_KEY_STARTED      "cor.started"

/*!
 @constant COR_STREAM_KEY_FINISHED

 @abstract Finished session metadata key.

 @discussion An `INT64` count of the sessions that end with the step.
*/
#define COR_STREAM_KEY_FINISHED     "cor.finished"
#pragma endregion


#pragma region --Types--
/*!
 @struct cor_stream_scheduler_t

 @abstract Stream scheduler.

 @discussion Schedules device work from every client on a set of compute devices.
 The host process creates one scheduler and makes it the default, and each model reaches it by passing `NULL`
 when it creates its client.
*/
typedef struct cor_stream_scheduler cor_stream_scheduler_t;

/*!
 @struct cor_stream_client_t

 @abstract Stream client.

 @discussion One loaded model sharing the scheduler's devices.
 A client owns the model's queues across stream types and devices.
*/
typedef struct cor_stream_client cor_stream_client_t;

/*!
 @struct cor_stream_queue_t

 @abstract Stream queue.

 @discussion An ordered sequence of a client's work, of one stream type, on one device.
 Work on one queue executes on the device in submission order.
*/
typedef struct cor_stream_queue cor_stream_queue_t;

/*!
 @struct cor_stream_work_t

 @abstract Work descriptor.

 @discussion Describes a kind of submission with an identifier and metadata entries.
 One descriptor can be reused for every submission of that kind.
*/
typedef struct cor_stream_work cor_stream_work_t;

/*!
 @struct cor_stream_token_t

 @abstract Submission token.

 @discussion Handle to one accepted submission, used to wait for it or to order later submissions after it.
*/
typedef struct cor_stream_token cor_stream_token_t;

/*!
 @typedef cor_stream_native_t

 @abstract Native compute stream.

 @discussion Currently equivalent to `CUstream` and `cudaStream_t`.
*/
typedef struct CUstream_st* cor_stream_native_t;

/*!
 @struct cor_stream_value_t

 @abstract Typed value.

 @discussion A typed value, used for work metadata entries and objective targets.
*/
typedef struct cor_stream_value {

    /*!
     @abstract Value data type, which selects the active member of `data`.
    */
    cor_stream_value_type_t type;

    /*!
     @abstract Value data.
    */
    union {
        int64_t i64;
        float f32;
        double f64;
        bool boolean;
        const char* string;
    } data;
} cor_stream_value_t;

/*!
 @struct cor_stream_objective_t

 @abstract Client objective.

 @discussion A service level a client needs from the scheduler.
*/
typedef struct cor_stream_objective {

    /*!
     @abstract Objective type.
    */
    cor_stream_objective_type_t type;

    /*!
     @abstract Objective target, in the unit set by `type`.

     @discussion MUST be a finite positive `FLOAT32`, `FLOAT64` or `INT64`.
    */
    cor_stream_value_t target;
} cor_stream_objective_t;

/*!
 @typedef cor_stream_enqueue_fn

 @abstract Enqueue callback.

 @discussion Enqueue device work on the supplied stream.
 Callbacks run with the queue's device current, may run on another host thread, and MUST return promptly.
 The stream is borrowed for the call.

 Work from different queues, including queues of the same client, can execute on the device at the same time.
 A callback MUST therefore:

 1. Issue every command to the supplied stream, and none to the default stream or a stream it owns.

 2. Not rely on programmatic dependent launch to order reads of a predecessor's output, unless the kernel calls
    `cudaGridDependencySynchronize` first.

 3. Order device memory shared with another queue through an explicit prerequisite, or use a separate instance
    for each queue. This includes scratch buffers and library workspaces.

 4. Read only host state that was fixed at submission.

 5. Not synchronize the stream, device or context, retain the stream, or change device-wide state.

 6. Produce results that do not depend on timing or on other work sharing the device.

 7. Not throw across the C boundary.

 Corby cannot check these rules. A violation shows up as corrupt output under load, not as an error status.

 @param stream
 Stream to enqueue on.

 @param context
 Context passed to `cor_stream_submit`.

 @returns Launch status.
*/
typedef cor_status_t (*cor_stream_enqueue_fn)(
    cor_stream_native_t stream,
    void* context
);
#pragma endregion


#pragma region --Scheduler--
/*!
 @function cor_stream_scheduler_create

 @abstract Create a scheduler.

 @discussion Create a scheduler for a set of compute devices.
 A device belongs to at most one scheduler in a process. Returns `COR_CONFLICT` if a device is already bound.

 @param device_ids
 Distinct compute device ordinals. Can be `NULL` with a zero `device_count`, which selects every visible device.

 @param device_count
 Number of entries in `device_ids`.

 @param result
 Created scheduler. MUST NOT be `NULL`. Receives `NULL` on failure.
*/
cor_status_t cor_stream_scheduler_create(
    const int32_t* device_ids,
    uint32_t device_count,
    cor_stream_scheduler_t** result
);

/*!
 @function cor_stream_scheduler_release

 @abstract Release a scheduler.

 @discussion Release a scheduler.
 Returns `COR_BUSY` while clients or tokens exist, or while it is the default scheduler.
 Only `COR_OK` consumes the handle.

 @param scheduler
 Scheduler. Can be `NULL`, which does nothing.
*/
cor_status_t cor_stream_scheduler_release(cor_stream_scheduler_t* scheduler);

/*!
 @function cor_stream_scheduler_set_default

 @abstract Set the default scheduler.

 @discussion Make a scheduler the process's default, which is the scheduler that a `NULL` argument refers to.
 The default MUST be unset before its scheduler can be released.
 Replacing the default affects later calls only. A client stays with the scheduler that created it.

 @param scheduler
 Scheduler. Can be `NULL`, which leaves the process with no default.
*/
cor_status_t cor_stream_scheduler_set_default(cor_stream_scheduler_t* scheduler);
#pragma endregion


#pragma region --Client--
/*!
 @function cor_stream_client_create

 @abstract Create a client.

 @discussion Create a client for one loaded model.
 Returns `COR_NOT_FOUND` if `scheduler` is `NULL` and the process has no default.

 @param scheduler
 Scheduler. Can be `NULL`, which selects the default scheduler.

 @param label
 Model name for diagnostics. Can be `NULL`.

 @param result
 Created client. MUST NOT be `NULL`. Receives `NULL` on failure.
*/
cor_status_t cor_stream_client_create(
    cor_stream_scheduler_t* scheduler,
    const char* label,
    cor_stream_client_t** result
);

/*!
 @function cor_stream_client_release

 @abstract Release a client.

 @discussion Release a client.
 Returns `COR_BUSY` while it has queues. Only `COR_OK` consumes the handle.

 @param client
 Client. Can be `NULL`, which does nothing.
*/
cor_status_t cor_stream_client_release(cor_stream_client_t* client);

/*!
 @function cor_stream_client_set_objectives

 @abstract Set the client objectives.

 @discussion Replace a client's objectives. A client can hold at most one objective of each type.
 The call can be made while the client is submitting work.
 Returns `COR_INVALID_ARGUMENT` for a repeated or unknown type, or an invalid target.
 Returns `COR_UNSUPPORTED` for a type the scheduler does not support.
 On failure the client's objectives are unchanged.

 @param client
 Client.

 @param objectives
 Objectives. Can be `NULL` with a zero `objective_count`, which clears them.

 @param objective_count
 Number of entries in `objectives`.
*/
cor_status_t cor_stream_client_set_objectives(
    cor_stream_client_t* client,
    const cor_stream_objective_t* objectives,
    uint32_t objective_count
);
#pragma endregion


#pragma region --Queue--
/*!
 @function cor_stream_queue_create

 @abstract Create a queue.

 @discussion Create a queue for a client on one of its scheduler's devices.
 A client can hold any number of queues.

 @param client
 Client.

 @param device_id
 Compute device ordinal. MUST belong to the client's scheduler.

 @param type
 Stream type.

 @param flags
 Queue flags. MUST be zero.

 @param result
 Created queue. MUST NOT be `NULL`. Receives `NULL` on failure.
*/
cor_status_t cor_stream_queue_create(
    cor_stream_client_t* client,
    int32_t device_id,
    cor_stream_type_t type,
    uint32_t flags,
    cor_stream_queue_t** result
);

/*!
 @function cor_stream_queue_release

 @abstract Release a queue.

 @discussion Release a queue after waiting for its submitted work to complete on the device.
 If completion cannot be confirmed, the call fails and the handle remains valid.
 Only `COR_OK` consumes the handle. Enqueue callbacks MUST NOT release a queue.

 @param queue
 Queue. Can be `NULL`, which does nothing.
*/
cor_status_t cor_stream_queue_release(cor_stream_queue_t* queue);
#pragma endregion


#pragma region --Work--
/*!
 @function cor_stream_work_create

 @abstract Create a work descriptor.

 @discussion Create an empty work descriptor.

 @param id
 Identifier of a repeatable kind of work. Zero means unclassified work.

 @param result
 Created work descriptor. MUST NOT be `NULL`. Receives `NULL` on failure.
*/
cor_status_t cor_stream_work_create(
    uint64_t id,
    cor_stream_work_t** result
);

/*!
 @function cor_stream_work_release

 @abstract Release a work descriptor.

 @discussion Release a work descriptor.

 @param work
 Work descriptor. Can be `NULL`, which does nothing.
*/
void cor_stream_work_release(cor_stream_work_t* work);

/*!
 @function cor_stream_work_set

 @abstract Set a work metadata entry.

 @discussion Set or replace a metadata entry.
 Keys that begin with `cor.` are reserved. Returns `COR_INVALID_ARGUMENT` for a reserved key that is not defined by
 a `COR_STREAM_KEY_*` constant, or that is set with a value type other than its documented type.
 Other keys are the client's own, and describe the shape of the work.

 @param work
 Work descriptor.

 @param key
 Nonempty NUL-terminated key.

 @param value
 Entry value.
*/
cor_status_t cor_stream_work_set(
    cor_stream_work_t* work,
    const char* key,
    cor_stream_value_t value
);
#pragma endregion


#pragma region --Submission--
/*!
 @function cor_stream_submit

 @abstract Submit work to a queue.

 @discussion Submit an enqueue callback to a queue.
 The call returns once the submission is accepted, without waiting for it to run. The callback's status is
 reported through the token. Returns `COR_BUSY` if the queue is full. A rejected callback never runs.

 The submission executes on the device after its queue's earlier submissions and after each prerequisite.
 If a prerequisite fails, the callback is skipped and the failure is reported through its token.

 @param queue
 Queue.

 @param work
 Work descriptor. Can be `NULL`, which means unclassified work.
 The caller can modify or release it once the call returns.

 @param after
 Prerequisite tokens from the same scheduler. Can be `NULL` with a zero `after_count`.
 The caller can release them once the call returns.

 @param after_count
 Number of entries in `after`.

 @param enqueue
 Enqueue callback. MUST NOT be `NULL`.

 @param context
 Context passed to `enqueue`. MUST remain valid until the callback returns or is skipped.
 Memory accessed by the device MUST remain valid until the submission completes.

 @param result
 Submission token. Can be `NULL`. Receives `NULL` on failure.
*/
cor_status_t cor_stream_submit(
    cor_stream_queue_t* queue,
    const cor_stream_work_t* work,
    const cor_stream_token_t* const* after,
    uint32_t after_count,
    cor_stream_enqueue_fn enqueue,
    void* context,
    cor_stream_token_t** result
);

/*!
 @function cor_stream_token_wait

 @abstract Wait for a submission.

 @discussion Wait for a submission to complete on the device, then return its status.
 A skipped submission returns its prerequisite's error. If completion cannot be confirmed, memory accessed by the
 device MUST remain valid. Enqueue callbacks MUST NOT call this function.

 @param token
 Submission token.
*/
cor_status_t cor_stream_token_wait(const cor_stream_token_t* token);

/*!
 @function cor_stream_token_release

 @abstract Release a token.

 @discussion Release a token. This does not wait for or cancel the submission.
 Tokens can outlive their queue.

 @param token
 Submission token. Can be `NULL`, which does nothing.
*/
void cor_stream_token_release(cor_stream_token_t* token);
#pragma endregion

#ifdef __cplusplus
}
#endif
