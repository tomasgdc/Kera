// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

// Stable numeric values shared by the C ABI and C++ result type.
// NOLINTNEXTLINE(cppcoreguidelines-use-enum-class) -- C callers need unscoped constants.
typedef enum EKeraErrorCode
{
    KERA_ERROR_NONE = 0,
    KERA_ERROR_INVALID_STATE = 1,
    KERA_ERROR_INVALID_ARGUMENT = 2,
    KERA_ERROR_INVALID_HANDLE = 3,
    KERA_ERROR_SHADER_COMPILATION_FAILED = 4,
    KERA_ERROR_VERTEX_LAYOUT_MISMATCH = 5,
    KERA_ERROR_BACKEND_FAILURE = 6,
    KERA_ERROR_UNSUPPORTED = 7,
    KERA_ERROR_OUT_OF_MEMORY = 8,
    KERA_ERROR_DEVICE_LOST = 9,
    KERA_ERROR_SWAPCHAIN_OUT_OF_DATE = 10,
    KERA_ERROR_REFLECTION_MISSING = 11,
    KERA_ERROR_VALIDATION_FAILED = 12,
    KERA_ERROR_RESOURCE_IN_USE = 13,
} KeraErrorCode;
