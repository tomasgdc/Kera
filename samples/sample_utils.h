// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/api.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>

namespace kera
{
    struct InstancedVertex
    {
        glm::vec3 position;
        glm::vec3 color;
    };

    struct TriangleInstance
    {
        glm::mat4 model_matrix;
    };

    struct FullscreenTriangleVertex
    {
        glm::vec2 position;
        glm::vec2 uv;
    };

    std::string resolveShaderPath(const std::string& shader_path);
    std::string resolveSampleAssetPath(const std::string& asset_path);
    KeraStringView sampleStringView(const std::string& text);
    void sampleLog(KeraLogLevel level, const std::string& message);
    void sampleLogDebug(const std::string& message);
    void sampleLogInfo(const std::string& message);
    void sampleLogWarning(const std::string& message);
    void sampleLogError(const std::string& message);

    inline bool checkDescriptorUpdate(const DescriptorSetWriter& writer)
    {
        const auto report = writer.validationReport();
        for (size_t i = 0; i < report.issue_count; ++i)
        {
            const auto& issue = report.issues[i];
            const std::string name = issue.name.size ? std::string(issue.name.data, issue.name.size) : "<unknown>";
            sampleLogError("Descriptor '" + name + "': " + std::string(issue.message.data, issue.message.size));
        }
        return writer.ok();
    }

    template <BufferElement T>
    bool validateSampleUniform(const Renderer& renderer, ShaderProgramHandle program, const char* name)
    {
        const auto report = renderer.validateUniformLayout<T>(program, name);
        for (size_t i = 0; i < report.issue_count; ++i)
        {
            keraLog(KERA_LOG_LEVEL_ERROR, report.issues[i].message);
        }
        return report.issue_count == 0;
    }

    const std::array<FullscreenTriangleVertex, 3>& fullscreenTriangleVertices();
    const std::array<uint16_t, 3>& fullscreenTriangleIndices();

}  // namespace kera

KERA_SHADER_TYPE(glm::vec2, FLOAT32, 1, 2);
KERA_SHADER_TYPE(glm::vec4, FLOAT32, 1, 4);
KERA_SHADER_TYPE(glm::mat4, FLOAT32, 4, 4);
KERA_MATRIX_STORAGE(glm::mat4, COLUMN_MAJOR, sizeof(glm::vec4));
KERA_SHADER_TYPE(glm::vec3, FLOAT32, 1, 3);
KERA_STRUCT(kera::InstancedVertex,
    KERA_MEMBER(position),
    KERA_MEMBER(color)
);
KERA_STRUCT(kera::TriangleInstance,
    KERA_MEMBER(model_matrix)
);
KERA_STRUCT(kera::FullscreenTriangleVertex,
    KERA_MEMBER(position),
    KERA_MEMBER(uv)
);
KERA_STRUCT(kera::GltfVertex,
    KERA_VECTOR_MEMBER(position),
    KERA_VECTOR_MEMBER(normal),
    KERA_VECTOR_MEMBER(uv),
    KERA_VECTOR_MEMBER(tangent)
);
