/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

#pragma once

#include "corby/stream.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma region --Enumerations--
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


#pragma region --Types--
/*!
 @struct cor_stream_objective_t

 @abstract Objective.

 @discussion A service level that the clients of a label need from the scheduler.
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
#pragma endregion


#pragma region --Scheduler--
/*!
 @function cor_stream_scheduler_create

 @abstract Create a scheduler.

 @discussion Create a scheduler for a set of compute devices.
 A device belongs to at most one scheduler in a process.

 @param device_ids
 Distinct compute device ordinals. Can be `NULL` with a zero `device_count`, which selects every visible device.

 @param device_count
 Number of entries in `device_ids`.

 @param result
 Created scheduler. MUST NOT be `NULL`. Receives `NULL` on failure.

 @returns
 `COR_CONFLICT` if a device is already bound.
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
 Only `COR_OK` consumes the handle.

 @param scheduler
 Scheduler. Can be `NULL`, which does nothing.

 @returns
 `COR_BUSY` while clients or tokens exist, or while it is the default scheduler.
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

/*!
 @function cor_stream_scheduler_set_objectives

 @abstract Set the objectives for a label.

 @discussion Replace the objectives of every client with a label, at most one of each type.
 Objectives belong to the label rather than to a client: they apply to clients that already exist and to any that
 are created later, so the host can set them before the model loads. Clients that share a label, such as replicas
 of one model, share its objectives. Unlabeled clients never receive objectives.
 The call can be made while clients are submitting work.
 On failure the label's objectives are unchanged.

 @param scheduler
 Scheduler. Can be `NULL`, which selects the default scheduler.

 @param label
 Nonempty NUL-terminated label.

 @param objectives
 Objectives. Can be `NULL` with a zero `objective_count`, which clears them.

 @param objective_count
 Number of entries in `objectives`.

 @returns
 `COR_INVALID_ARGUMENT` for an empty label, a repeated or unknown type, or an invalid target.
 `COR_UNSUPPORTED` for a type the scheduler does not support.
 `COR_NOT_FOUND` if `scheduler` is `NULL` and the process has no default.
*/
cor_status_t cor_stream_scheduler_set_objectives(
    cor_stream_scheduler_t* scheduler,
    const char* label,
    const cor_stream_objective_t* objectives,
    uint32_t objective_count
);

/*!
 @function cor_stream_scheduler_generation

 @abstract Get the scheduler generation.

 @discussion Get a counter that changes whenever a client is created 
 or released, or starts or stops using a device. A host that polls 
 can skip listing clients when the generation has not changed.

 @param scheduler
 Scheduler. Can be `NULL`, which selects the default scheduler.

 @param result
 Generation. MUST NOT be `NULL`.

 @returns
 `COR_NOT_FOUND` if `scheduler` is `NULL` and the process has no default.
*/
cor_status_t cor_stream_scheduler_generation(
    cor_stream_scheduler_t* scheduler,
    uint64_t* result
);

/*!
 @function cor_stream_scheduler_clients

 @abstract Get the scheduler clients.

 @discussion Get handles to a scheduler's clients, in the order they were created.
 Each handle observes its client: it can be read with the `cor_stream_client_*` getters and MUST be released with
 `cor_stream_client_release`, which never affects the client itself. It cannot create queues.
 A handle stays valid after its client is released, and then reports no devices.
 Clients can be created or released between calls, so pass a capacity above the last count to read every client in
 one call.

 @param scheduler
 Scheduler. Can be `NULL`, which selects the default scheduler.

 @param clients
 Receives up to `*count` owned client handles. Can be `NULL`, which only reads the number of clients.

 @param count
 On input, the number of entries in `clients`, which is ignored if `clients` is `NULL`.
 On output, the number of clients the scheduler has, which can exceed the input. MUST NOT be `NULL`.

 @returns
 `COR_NOT_FOUND` if `scheduler` is `NULL` and the process has no default.
*/
cor_status_t cor_stream_scheduler_clients(
    cor_stream_scheduler_t* scheduler,
    cor_stream_client_t** clients,
    uint32_t* count
);
#pragma endregion


#pragma region --Client Inspection--
/*!
 @function cor_stream_client_id

 @abstract Get the client identifier.

 @discussion Get a client's identifier, which is unique within its scheduler and never reused.
 Handles to the same client share its identifier.

 @param client
 Client.

 @param result
 Client identifier. MUST NOT be `NULL`.
*/
cor_status_t cor_stream_client_id(
    const cor_stream_client_t* client,
    uint64_t* result
);

/*!
 @function cor_stream_client_label

 @abstract Get the client label.

 @discussion Get the label a client was created with.

 @param client
 Client.

 @param result
 NUL-terminated label, or `NULL` for an unlabeled client. MUST NOT be `NULL`. Valid until the handle is released.
*/
cor_status_t cor_stream_client_label(
    const cor_stream_client_t* client,
    const char** result
);

/*!
 @function cor_stream_client_devices

 @abstract Get the devices a client uses.

 @discussion Get the compute devices on which a client has at least one queue, in ascending order.

 @param client
 Client.

 @param device_ids
 Receives up to `*count` device ordinals. Can be `NULL`, which only reads the number of devices.

 @param count
 On input, the number of entries in `device_ids`, which is ignored if `device_ids` is `NULL`.
 On output, the number of devices the client uses, which can exceed the input. MUST NOT be `NULL`.
*/
cor_status_t cor_stream_client_devices(
    const cor_stream_client_t* client,
    int32_t* device_ids,
    uint32_t* count
);

/*!
 @function cor_stream_client_objective

 @abstract Get a client objective.

 @discussion Get the target a client is held to, which comes from its label.

 @param client
 Client.

 @param type
 Objective type.

 @param result
 Objective target. MUST NOT be `NULL`.

 @returns
 `COR_INVALID_ARGUMENT` if `type` is unknown.
 `COR_NOT_FOUND` if the client has no objective of that type.
*/
cor_status_t cor_stream_client_objective(
    const cor_stream_client_t* client,
    cor_stream_objective_type_t type,
    cor_stream_value_t* result
);
#pragma endregion

#ifdef __cplusplus
}
#endif
