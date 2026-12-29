// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/result.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kera
{
    enum class ERendererValidationCategory : uint32_t
    {
        GENERAL = 0,
        DESCRIPTOR,
    };

    inline const char* rendererValidationCategoryName(ERendererValidationCategory category) noexcept
    {
        switch (category)
        {
            case ERendererValidationCategory::DESCRIPTOR:
                return "Descriptor";
            case ERendererValidationCategory::GENERAL:
            default:
                return "General";
        }
    }

    struct RendererValidationIssue
    {
        ErrorCode code = ErrorCode::VALIDATION_FAILED;
        ERendererValidationCategory category = ERendererValidationCategory::GENERAL;
        std::string message;
        std::string name;
        uint32_t set = 0;
        uint32_t binding = 0;
    };

    struct RendererValidationReport
    {
        std::vector<RendererValidationIssue> issues;

        explicit operator bool() const noexcept
        {
            return issues.empty();
        }

        const std::string& errorMessage() const noexcept
        {
            static const std::string empty_message;
            return issues.empty() ? empty_message : issues.front().message;
        }

        void addIssue(std::string message, uint32_t set = 0, uint32_t binding = 0, std::string name = {})
        {
            addIssue(ErrorCode::VALIDATION_FAILED, ERendererValidationCategory::GENERAL, std::move(message), set,
                     binding, std::move(name));
        }

        void addIssue(ErrorCode code, std::string message, uint32_t set = 0, uint32_t binding = 0,
                      std::string name = {})
        {
            addIssue(code, ERendererValidationCategory::GENERAL, std::move(message), set, binding, std::move(name));
        }

        void addIssue(ERendererValidationCategory category, std::string message, uint32_t set = 0, uint32_t binding = 0,
                      std::string name = {})
        {
            addIssue(ErrorCode::VALIDATION_FAILED, category, std::move(message), set, binding, std::move(name));
        }

        void addIssue(ErrorCode code, ERendererValidationCategory category, std::string message, uint32_t set = 0,
                      uint32_t binding = 0, std::string name = {})
        {
            issues.push_back({
                .code = code,
                .category = category,
                .message = std::move(message),
                .name = std::move(name),
                .set = set,
                .binding = binding,
            });
        }
    };

    // Adapt dynamically composed backend diagnostics to the public owned error.
    template <typename T>
    Result<T> rendererFailure(ErrorCode code, std::string_view message)
    {
        return Result<T>::failure(Error(code, message.data(), message.size()));
    }

    template <typename T>
    Result<T> rendererFailure(std::string_view message)
    {
        return rendererFailure<T>(ErrorCode::BACKEND_FAILURE, message);
    }
}  // namespace kera
