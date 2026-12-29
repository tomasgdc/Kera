// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/api.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace kera::helmet
{
    inline constexpr const char* kMaterialSampler = "materialSampler";

    inline void bindMaterialTextures(DescriptorSetWriter& writer, const GltfLoadedModel& model)
    {
        const auto& textures = model.material_textures;
        writer.sampledImage("baseColorTexture", textures.base_color);
        writer.sampledImage("metalRoughnessTexture", textures.metal_roughness);
        writer.sampledImage("emissiveTexture", textures.emissive);
        writer.sampledImage("occlusionTexture", textures.occlusion);
        writer.sampledImage("normalTexture", textures.normal);
        writer.sampler(kMaterialSampler, model.material_sampler);
    }

    // Both shaders use the same camera and material fields, but the IBL shader has a larger uniform layout.
    inline void setTransforms(auto& uniforms, const GltfLoadedModel& model, Extent2D extent, float yaw)
    {
        const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
        const glm::vec3 eye(0.36f, 0.08f, -3.0f);
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        uniforms.model = glm::rotate(glm::mat4(1.0f), yaw, up) * glm::make_mat4(model.transform);
        uniforms.view = glm::lookAt(eye, glm::vec3(0.0f, -0.05f, 0.0f), up);
        uniforms.projection = glm::perspective(glm::radians(42.0f), aspect, 0.1f, 100.0f);
        uniforms.camera_position = glm::vec4(eye, 1.0f);
    }

    inline float shaderAlphaMode(KeraGltfAlphaMode mode)
    {
        switch (mode)
        {
            case KERA_GLTF_ALPHA_MASK:
                return 1.0f;
            case KERA_GLTF_ALPHA_BLEND:
                return 2.0f;
            default:
                return 0.0f;
        }
    }

    inline void setMaterial(auto& uniforms, const KeraGltfMaterialFactors& material)
    {
        uniforms.base_color_factor = glm::make_vec4(material.base_color);
        uniforms.emissive_factor_normal_scale = glm::vec4(glm::make_vec3(material.emissive), material.normal_scale);
        uniforms.metallic_roughness_occlusion =
            glm::vec4(material.metallic, material.roughness, material.occlusion_strength, 0.0f);
        uniforms.alpha_mode_cutoff_reflection_exposure.x = shaderAlphaMode(material.alpha_mode);
        uniforms.alpha_mode_cutoff_reflection_exposure.y = material.alpha_cutoff;
        // Despite its shader name, padding2.x controls normal flipping on back faces.
        uniforms.padding2 = glm::vec4(material.double_sided ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
    }

    inline void setLighting(auto& uniforms, uint32_t debug_view)
    {
        constexpr float kGamma = 2.2f;
        uniforms.light_direction_ambient = glm::vec4(glm::normalize(glm::vec3(-0.42f, -0.72f, -0.48f)), 0.08f);
        uniforms.alpha_mode_cutoff_reflection_exposure.z = 1.22f;  // Reflection strength
        uniforms.alpha_mode_cutoff_reflection_exposure.w = 0.86f;  // Exposure
        uniforms.debug_view_gamma = glm::vec4(static_cast<float>(debug_view), kGamma, 1.0f / kGamma, 0.0f);
    }
}  // namespace kera::helmet
