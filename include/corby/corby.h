/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

#pragma once

#include "corby/types.h"
#include "corby/discardable.h"
#include "corby/stream.h"
#include "corby/stream_scheduler.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma region --Definitions--
/*!
 @constant COR_ABI_VERSION

 @abstract Corby binary interface version.

 @discussion The version of the binary interface these headers describe.
 It changes when a release breaks compatibility with code built against an earlier one.
*/
#define COR_ABI_VERSION UINT32_C(2)
#pragma endregion


#pragma region --Operations--
/*!
 @function cor_abi_version

 @abstract Get the Corby binary interface version.

 @discussion Get the `COR_ABI_VERSION` that the Corby implementation in this process was built with.
 A caller built against a different version MUST NOT use the implementation.

 @returns Binary interface version, or zero if no Corby server is loaded.
*/
uint32_t cor_abi_version(void);
#pragma endregion

#ifdef __cplusplus
}
#endif
