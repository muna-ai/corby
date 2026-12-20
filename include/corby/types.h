/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

#pragma once

#include <stdint.h>

#pragma region --Enumerations--
/*!
 @enum cor_status_t

 @abstract Corby status codes.

 @discussion Every Corby call that can fail returns one of these codes.
 A call that fails leaves its handles valid unless it says otherwise.

 @constant COR_OK
 Successful operation.

 @constant COR_INVALID_ARGUMENT
 An argument is `NULL` where it MUST NOT be, out of range, or of the wrong kind for the call.

 @constant COR_UNSUPPORTED
 The request is valid, but this build or device cannot carry it out.

 @constant COR_BUSY
 The call cannot proceed yet, because the object is still in use or the queue is full.
 The handle stays valid, and the call can be retried.

 @constant COR_CONFLICT
 The request clashes with something that already exists, such as a device that another scheduler has bound.

 @constant COR_INTERNAL
 Corby or the device failed while carrying out the request.
 An enqueue callback returns this when a launch fails.

 @constant COR_NOT_FOUND
 The requested object does not exist, such as discardable memory that has been reclaimed, or a default that has not been set.

 @constant COR_LIMIT_EXCEEDED
 The request can never fit within the configured memory limit.

 @constant COR_OUT_OF_MEMORY
 The system could not supply the memory needed for the request.
*/
typedef enum cor_status : int32_t {
    COR_OK                  = 0,
    COR_INVALID_ARGUMENT    = 1,
    COR_UNSUPPORTED         = 2,
    COR_BUSY                = 3,
    COR_CONFLICT            = 4,
    COR_INTERNAL            = 5,
    COR_NOT_FOUND           = 6,
    COR_LIMIT_EXCEEDED      = 7,
    COR_OUT_OF_MEMORY       = 8,
} cor_status_t;
#pragma endregion
