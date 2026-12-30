// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/abi.h"
#include "kera/result.h"
#include "kera/struct_layout.h"

#include <string.h>

#include <cstddef>

#ifdef __cplusplus
namespace kera
{
    enum class EGraphicsBackend
    {
        VULKAN
    };

    enum class EShaderSourceKind
    {
        SLANG_FILE,
        SPIRV_FILE,
        SPIRV_BINARY
    };

    enum class EBufferUsageKind
    {
        VERTEX,
        INDEX,
        UNIFORM,
        STORAGE
    };

    enum class EMemoryAccess
    {
        GPU_ONLY,
        CPU_WRITE
    };

    enum class EIndexFormat
    {
        U_INT16,
        U_INT32
    };

    enum class EVertexFormat
    {
        FLOAT2,
        FLOAT3,
        FLOAT4,
        FLOAT4X4
    };

    enum class EVertexInputRate
    {
        VERTEX,
        INSTANCE
    };

    enum class EPrimitiveTopologyKind
    {
        TRIANGLE_LIST
    };

    enum class ECullModeKind
    {
        NONE,
        FRONT,
        BACK
    };

    enum class EFrontFaceKind
    {
        CLOCKWISE,
        COUNTER_CLOCKWISE
    };

    enum class EBlendModeKind
    {
        OPAQUE,
        ALPHA
    };

    enum class ETextureFormat
    {
        RGBA8,
        RGB_A8_SRGB,
        B10_G11_R11_UFLOAT,
        DEPTH32
    };

    enum class EGltfAlphaMode
    {
        ALPHA_OPAQUE,
        ALPHA_MASK,
        ALPHA_BLEND
    };

    inline constexpr KeraStringView stringView(const char* text, size_t size) noexcept
    {
        return {text, size};
    }

    inline constexpr KeraStringView stringView(const char* text) noexcept
    {
        size_t size = 0;
        if (text)
        {
            while (text[size] != '\0')
            {
                ++size;
            }
        }
        return {text, size};
    }

    using Extent2D = KeraExtent2D;
    using ClearColorValue = KeraClearColorValue;
    using RendererStats = KeraRendererStats;
    using RendererResourceStats = KeraRendererResourceStats;
    using ShaderProgramHandle = KeraShaderProgramHandle;
    using BufferHandle = KeraBufferHandle;
    using TextureHandle = KeraTextureHandle;
    using SamplerHandle = KeraSamplerHandle;
    using RenderTargetHandle = KeraRenderTargetHandle;
    using GraphicsPipelineHandle = KeraGraphicsPipelineHandle;
    using DescriptorSetHandle = KeraDescriptorSetHandle;
    using FrameHandle = KeraFrameHandle;
    using GltfLoadedModel = KeraGltfLoadedModel;
    using GltfLoadedScene = KeraGltfLoadedScene;
    using GltfVertex = KeraGltfVertex;

    using SamplerDesc = KeraSamplerDesc;
    using RenderTargetDesc = KeraRenderTargetDesc;
    using VertexInputBindingDesc = KeraVertexInputBindingDesc;
    using VertexInputFieldDesc = KeraVertexInputFieldDesc;
    using GltfLoadDesc = KeraGltfLoadDesc;
    using IblEnvironmentLoadDesc = KeraIblEnvironmentLoadDesc;
    using IblEnvironment = KeraIblEnvironment;
    using IblSphericalHarmonics = KeraIblSphericalHarmonics;

    namespace detail
    {
        template <typename T>
        inline constexpr bool kPointer = false;
        template <typename T>
        inline constexpr bool kPointer<T*> = true;

        template <typename T>
        struct IndexTraits;

        template <>
        struct IndexTraits<uint16_t>
        {
            static constexpr EIndexFormat kFormat = EIndexFormat::U_INT16;
        };

        template <>
        struct IndexTraits<uint32_t>
        {
            static constexpr EIndexFormat kFormat = EIndexFormat::U_INT32;
        };
    }

    template <typename T>
    concept BufferElement = __is_trivially_copyable(T) && __is_standard_layout(T) && !detail::kPointer<T>;

    template <typename T>
    concept IndexElement = requires { detail::IndexTraits<T>::kFormat; };

    // Like BufferHandle, typed handles are released explicitly through Renderer.
    template <BufferElement T, EBufferUsageKind Usage>
    struct TypedBuffer
    {
        BufferHandle handle{};
        uint32_t count = 0;

        constexpr bool isValid() const noexcept
        {
            return handle.isValid();
        }
    };

    template <BufferElement T>
    using VertexBuffer = TypedBuffer<T, EBufferUsageKind::VERTEX>;

    template <IndexElement T>
    using IndexBuffer = TypedBuffer<T, EBufferUsageKind::INDEX>;

    template <BufferElement T>
    using UniformBuffer = TypedBuffer<T, EBufferUsageKind::UNIFORM>;

    struct BufferDesc
    {
        size_t size = 0;
        EBufferUsageKind usage = EBufferUsageKind::VERTEX;
        EMemoryAccess memory_access = EMemoryAccess::GPU_ONLY;
        KeraStringView debug_name = {};

        KeraBufferDesc view() const noexcept
        {
            return {
                size,
                static_cast<KeraBufferUsageKind>(usage),
                static_cast<KeraMemoryAccess>(memory_access),
                debug_name,
            };
        }
    };

    struct TextureDesc
    {
        uint32_t width = 0;
        uint32_t height = 0;
        ETextureFormat format = ETextureFormat::RGBA8;
        bool generate_mipmaps = false;
        bool render_target = false;
        bool sampled = true;
        bool depth_stencil = false;
        KeraStringView debug_name = {};

        KeraTextureDesc view() const noexcept
        {
            return {
                width,
                height,
                static_cast<KeraTextureFormat>(format),
                1,
                static_cast<uint8_t>(generate_mipmaps ? 1 : 0),
                static_cast<uint8_t>(render_target ? 1 : 0),
                static_cast<uint8_t>(sampled ? 1 : 0),
                static_cast<uint8_t>(depth_stencil ? 1 : 0),
                debug_name,
            };
        }
    };

    struct GraphicsShaderProgramDesc
    {
        KeraStringView path = {};
        KeraStringView vertex_entry_point = stringView("vertexMain");
        KeraStringView fragment_entry_point = stringView("fragmentMain");
        EShaderSourceKind source = EShaderSourceKind::SLANG_FILE;
        KeraStringView debug_name = {};

        KeraGraphicsShaderProgramDesc view() const noexcept
        {
            return {
                path, vertex_entry_point, fragment_entry_point, static_cast<KeraShaderSourceKind>(source), debug_name,
            };
        }
    };

#define KERA_VERTEX_FIELD(VertexType, member, bindingIndex, vertexFormat)       \
    #member, bindingIndex, static_cast<uint32_t>(offsetof(VertexType, member)), \
        static_cast<KeraVertexFormat>(vertexFormat)

    /// @brief Describes how vertex and instance buffers supply shader inputs.
    /// Bindings describe buffer strides and input rates. Fields map shader names
    /// to byte offsets within those bindings. The layout borrows all name strings.
    struct VertexInputLayout
    {
        /// Construction errors are separate from shader reflection validation.
        enum class ELayoutError
        {
            NONE,
            BINDING_CAPACITY,  ///< The requested binding would exceed kMaxBindings.
            FIELD_CAPACITY,    ///< The requested fields would exceed kMaxFields.
            UNKNOWN_FIELD,     ///< No field has the requested name.
            DUPLICATE_FIELD,   ///< The same field was requested more than once.
            AMBIGUOUS_FIELD    ///< Multiple fields share the requested name.
        };
        using Error = ELayoutError;

        static constexpr size_t kMaxBindings = 16;
        static constexpr size_t kMaxFields = 32;
        KeraVertexInputBindingDesc bindings[kMaxBindings]{};
        size_t binding_count = 0;
        KeraVertexInputFieldDesc fields[kMaxFields]{};
        size_t field_count = 0;

        Error error = Error::NONE;

        /// @return True if construction and field selection succeeded.
        constexpr explicit operator bool() const noexcept
        {
            return layoutError() == Error::NONE;
        }

        /// @brief Select fields by their registered shader names, in the order given.
        /// @return A copy retaining all bindings, strides and original byte offsets.
        /// Names must be unique across the layout, even for qualified parameters.
        /// Check the layout before use and inspect error if selection failed.
        /// @code
        /// auto shadow = kera::vertexLayout<GltfVertex>().only("position", "uv");
        /// @endcode
        template <typename... Names>
        constexpr VertexInputLayout only(const char* first, Names... rest) const noexcept
        {
            if (!*this)
            {
                return *this;
            }

            VertexInputLayout result = *this;
            result.field_count = 0;
            bool selected[kMaxFields]{};
            const KeraStringView names[] = {stringView(first), stringView(rest)...};
            for (auto name : names)
            {
                size_t match = field_count;
                for (size_t i = 0; i < field_count; ++i)
                {
                    const auto field = fields[i].field_name;
                    if (!name.data || field.size != name.size)
                    {
                        continue;
                    }

                    size_t index = 0;
                    while (index < name.size && field.data[index] == name.data[index])
                    {
                        ++index;
                    }

                    if (index == name.size)
                    {
                        if (match != field_count)
                        {
                            return {.error = Error::AMBIGUOUS_FIELD};
                        }
                        match = i;
                    }
                }

                if (match == field_count)
                {
                    return {.error = Error::UNKNOWN_FIELD};
                }

                if (selected[match])
                {
                    return {.error = Error::DUPLICATE_FIELD};
                }

                selected[match] = true;
                result.fields[result.field_count++] = fields[match];
            }
            return result;
        }

        /// @return A diagnostic with static lifetime, or an empty report on success.
        KeraRendererValidationReport validationReport() const noexcept
        {
            static constexpr KeraRendererValidationIssue kIssues[] = {
                {stringView("Vertex binding capacity exceeded."), {}, UINT32_MAX, UINT32_MAX},
                {stringView("Vertex field capacity exceeded."), {}, UINT32_MAX, UINT32_MAX},
                {stringView("Unknown vertex field selection."), {}, UINT32_MAX, UINT32_MAX},
                {stringView("Duplicate vertex field selection."), {}, UINT32_MAX, UINT32_MAX},
                {stringView("Ambiguous vertex field selection."), {}, UINT32_MAX, UINT32_MAX},
            };
            const auto issue = layoutError();
            if (issue == Error::NONE)
            {
                return {};
            }
            const auto index = static_cast<size_t>(issue) - 1;
            if (index >= sizeof(kIssues) / sizeof(kIssues[0]))
            {
                static constexpr KeraRendererValidationIssue kUnknown{
                    stringView("Unknown vertex layout error."), {}, UINT32_MAX, UINT32_MAX};
                return {&kUnknown, 1};
            }
            return {&kIssues[index], 1};
        }

        /// @return A C view borrowing this layout's arrays. Invalid layouts carry a zero-stride
        /// binding so direct C consumers cannot mistake an error for a valid empty layout.
        /// Keep the layout alive for as long as the view is used.
        KeraVertexInputLayout view() const noexcept
        {
            if (!*this)
            {
                static constexpr KeraVertexInputBindingDesc kInvalid{};
                return {&kInvalid, 1, nullptr, 0};
            }

            return {
                bindings,
                binding_count,
                fields,
                field_count,
            };
        }

    private:
        friend class VertexInputLayoutBuilder;

        constexpr Error layoutError() const noexcept
        {
            if (binding_count > kMaxBindings)
            {
                return Error::BINDING_CAPACITY;
            }
            if (field_count > kMaxFields)
            {
                return Error::FIELD_CAPACITY;
            }
            return error;
        }

        // Check the entire addition before writing anything. Preserve the first error.
        constexpr bool reserve(size_t binding_total, size_t field_total) noexcept
        {
            if (*this && binding_total > kMaxBindings - binding_count)
            {
                error = Error::BINDING_CAPACITY;
            }

            if (*this && field_total > kMaxFields - field_count)
            {
                error = Error::FIELD_CAPACITY;
            }
            return static_cast<bool>(*this);
        }
    };

    /// A registered stream of float2, float3, float4 or tightly packed float4x4 members.
    /// Padding between members is allowed because each field uses its actual byte offset.
    template <typename T>
    concept VertexStruct = RegisteredStruct<T> && sizeof(T) <= UINT32_MAX && StructTraits<T>::member_count > 0 &&
                           StructTraits<T>::member_count <= VertexInputLayout::kMaxFields&& []
    {
        for (const auto& member : StructTraits<T>::members)
        {
            const auto type = member.shader_type;
            if (type.scalar != EShaderScalarType::FLOAT32 || type.columns < 2 || type.columns > 4 ||
                member.size < type.columns * sizeof(float) ||
                (type.rows != 1 && (type.rows != 4 || type.columns != 4 || member.size != 16 * sizeof(float) ||
                                    (member.uniform_type.stride && member.uniform_type.stride != 4 * sizeof(float)))))
            {
                return false;
            }
        }
        return true;
    }();

    /// @brief Combine registered streams and manual field mappings in one layout.
    /// vertex() and instance() each take the lowest unused binding slot.
    /// Pass shader parameter names when two inputs expose the same field name.
    /// All supplied names must outlive the resulting layout.
    /// @code
    /// auto inputs = kera::VertexInputLayoutBuilder{}
    ///     .vertex<Vertex>("vertex")
    ///     .instance<InstanceData>("instance")
    ///     .layout();
    /// @endcode
    class VertexInputLayoutBuilder
    {
    public:
        /// Declare a binding with a byte stride. Add its fields separately with field() or fieldIn().
        constexpr VertexInputLayoutBuilder& vertexBinding(
            uint32_t binding, uint32_t stride, KeraVertexInputRate input_rate = KERA_VERTEX_INPUT_RATE_VERTEX) noexcept
        {
            if (m_layout.reserve(1, 0))
            {
                m_layout.bindings[m_layout.binding_count++] = {
                    binding,
                    stride,
                    input_rate,
                };
            }
            return *this;
        }

        /// Declare a binding with sizeof(VertexT) as its stride, without adding fields.
        template <typename VertexT>
        constexpr VertexInputLayoutBuilder& vertexBinding(
            uint32_t binding, KeraVertexInputRate input_rate = KERA_VERTEX_INPUT_RATE_VERTEX) noexcept
        {
            return vertexBinding(binding, static_cast<uint32_t>(sizeof(VertexT)), input_rate);
        }

        /// Map an unqualified shader field to a byte offset within a binding.
        constexpr VertexInputLayoutBuilder& field(const char* field_name, uint32_t binding, uint32_t offset,
                                                  KeraVertexFormat format) noexcept
        {
            return fieldIn(nullptr, field_name, binding, offset, format);
        }

        /// Map a field belonging to a specific vertex entry-point parameter.
        constexpr VertexInputLayoutBuilder& fieldIn(const char* parameter_name, const char* field_name,
                                                    uint32_t binding, uint32_t offset, KeraVertexFormat format) noexcept
        {
            if (m_layout.reserve(0, 1))
            {
                m_layout.fields[m_layout.field_count++] = {
                    stringView(parameter_name), stringView(field_name), binding, offset, format,
                };
            }
            return *this;
        }

        /// Add all registered fields of T from a buffer that advances once per vertex.
        template <VertexStruct T>
        constexpr VertexInputLayoutBuilder& vertex(const char* parameter = nullptr) noexcept
        {
            return append<T>(nextBinding(), KERA_VERTEX_INPUT_RATE_VERTEX, parameter);
        }

        /// Add all registered fields of T from a buffer that advances once per instance.
        template <VertexStruct T>
        constexpr VertexInputLayoutBuilder& instance(const char* parameter = nullptr) noexcept
        {
            return append<T>(nextBinding(), KERA_VERTEX_INPUT_RATE_INSTANCE, parameter);
        }

        /// Add a registered stream at an explicit binding and input rate.
        /// @param binding Buffer slot to use instead of choosing one automatically.
        /// @param rate Whether the buffer advances per vertex or per instance.
        /// @param parameter Optional shader entry-point parameter qualifying every field in T.
        template <VertexStruct T>
        constexpr VertexInputLayoutBuilder& append(uint32_t binding, KeraVertexInputRate rate,
                                                   const char* parameter = nullptr) noexcept
        {
            constexpr KeraVertexFormat kFormats[] = {KERA_VERTEX_FORMAT_FLOAT2, KERA_VERTEX_FORMAT_FLOAT3,
                                                     KERA_VERTEX_FORMAT_FLOAT4};
            if (m_layout.reserve(1, StructTraits<T>::member_count))
            {
                vertexBinding<T>(binding, rate);
                for (const auto& member : StructTraits<T>::members)
                {
                    // Preserve the host shape until reflection checks the number of locations.
                    const auto format = member.shader_type.rows == 4 ? KERA_VERTEX_FORMAT_FLOAT4X4
                                                                     : kFormats[member.shader_type.columns - 2];
                    fieldIn(parameter, member.name, binding, static_cast<uint32_t>(member.offset), format);
                }
            }
            return *this;
        }

        /// @return A snapshot of the layout. Check the returned layout for capacity errors.
        constexpr VertexInputLayout layout() const noexcept
        {
            return m_layout;
        }

    private:
        constexpr uint32_t nextBinding() const noexcept
        {
            // The extra slot stops the scan even when full; reserve() reports overflow.
            bool occupied[VertexInputLayout::kMaxBindings + 1]{};
            for (size_t i = 0; i < m_layout.binding_count; ++i)
            {
                const auto binding = m_layout.bindings[i].binding;
                if (binding < VertexInputLayout::kMaxBindings)
                {
                    occupied[binding] = true;
                }
            }

            uint32_t slot = 0;
            while (occupied[slot])
            {
                ++slot;
            }
            return slot;
        }

        VertexInputLayout m_layout{};
    };

    /// @brief Generate a single binding from T using sizeof(T) and its registered member offsets.
    /// Use VertexInputLayout::only() when a shader reads just a subset of the fields.
    template <VertexStruct T>
    constexpr VertexInputLayout vertexLayout(uint32_t binding = 0,
                                             KeraVertexInputRate input_rate = KERA_VERTEX_INPUT_RATE_VERTEX) noexcept
    {
        return VertexInputLayoutBuilder{}.append<T>(binding, input_rate).layout();
    }

    struct GraphicsPipelineCreateDesc
    {
        KeraShaderProgramHandle shader_program{};
        VertexInputLayout vertex_input{};
        KeraRenderTargetHandle render_target{};
        EPrimitiveTopologyKind topology = EPrimitiveTopologyKind::TRIANGLE_LIST;
        ECullModeKind cull_mode = ECullModeKind::BACK;
        EFrontFaceKind front_face = EFrontFaceKind::CLOCKWISE;
        EBlendModeKind blend_mode = EBlendModeKind::OPAQUE;
        bool depth_test = false;
        bool depth_write = false;
        KeraStringView debug_name{};
    };

    /// Owns color formats in pass attachment order. An empty list is valid for a depth-only pass.
    class AttachmentColorFormats
    {
    public:
        /// Creates an empty list.
        constexpr AttachmentColorFormats() noexcept = default;

        /// Stores the ordered formats. Checked pipeline creation rejects lists over the attachment limit.
        template <typename... Formats>
        constexpr AttachmentColorFormats(ETextureFormat first, Formats... rest) noexcept : m_count(1 + sizeof...(rest))
        {
            const ETextureFormat formats[]{first, rest...};
            // Keep an oversized count for checked creation; never submit a truncated signature.
            if (m_count <= KERA_RENDERER_ATTACHMENTS_MAX_COLOR_ATTACHMENTS)
            {
                size_t index = 0;
                for (auto format : formats)
                {
                    m_formats[index++] = static_cast<KeraTextureFormat>(format);
                }
            }
        }

    private:
        friend class Renderer;
        KeraTextureFormat m_formats[KERA_RENDERER_ATTACHMENTS_MAX_COLOR_ATTACHMENTS]{};
        size_t m_count{};
    };

    /// Specifies a depth attachment when present. The default means no depth attachment.
    class AttachmentDepthFormat
    {
    public:
        /// Specifies no depth attachment.
        constexpr AttachmentDepthFormat() noexcept = default;
        /// Specifies a depth attachment with the given format.
        constexpr AttachmentDepthFormat(ETextureFormat format) noexcept : m_format(format), m_present(true) {}

    private:
        friend class Renderer;
        ETextureFormat m_format = ETextureFormat::DEPTH32;
        bool m_present = false;
    };

    /// Describes a graphics pipeline for explicit attachments, without a render target handle.
    struct AttachmentPipelineCreateDesc
    {
        KeraShaderProgramHandle shader_program{};
        VertexInputLayout vertex_input{};        ///< Any referenced field names must outlive the creation call.
        AttachmentColorFormats color_formats{};  ///< Must match the pass's color formats in order.
        AttachmentDepthFormat depth_format{};
        KeraAttachmentSampleCount sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_1;  ///< Must match the pass.
        EPrimitiveTopologyKind topology = EPrimitiveTopologyKind::TRIANGLE_LIST;
        ECullModeKind cull_mode = ECullModeKind::BACK;
        EFrontFaceKind front_face = EFrontFaceKind::CLOCKWISE;
        EBlendModeKind blend_mode = EBlendModeKind::OPAQUE;
        bool depth_test = false;
        bool depth_write = false;
        KeraStringView debug_name{};  ///< Optional borrowed name; keep its storage valid until creation returns.
    };

    class Frame;
    class RenderPassRecording;
    class DescriptorSetWriter;

    class Renderer
    {
    public:
        Renderer() noexcept = default;

        /// Takes ownership only with a compatible table. The table must remain immutable and outlive this renderer.
        Renderer(KeraRenderer* renderer, const KeraRendererApiV1* api) noexcept
        {
            if (compatible(api))
            {
                m_renderer = renderer;
                m_api = api;
            }
        }

        static Renderer create(const KeraRendererCreateDesc& desc) noexcept
        {
            const KeraRendererApiV1* api = keraGetRendererApiV1();
            if (!compatible(api))
            {
                return {};
            }

            if (!api->create_renderer)
            {
                return {};
            }
            return Renderer(api->create_renderer(&desc), api);
        }

        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;
        Renderer(Renderer&& other) noexcept : m_renderer(other.m_renderer), m_api(other.m_api)
        {
            m_recording = other.m_recording;
            m_in_pass = other.m_in_pass;
            m_in_attachments = other.m_in_attachments;
            other.resetRecording();
            other.m_renderer = nullptr;
            other.m_api = nullptr;
        }

        Renderer& operator=(Renderer&& other) noexcept
        {
            if (this != &other)
            {
                destroy();
                m_renderer = other.m_renderer;
                m_api = other.m_api;
                m_recording = other.m_recording;
                m_in_pass = other.m_in_pass;
                m_in_attachments = other.m_in_attachments;
                other.resetRecording();
                other.m_renderer = nullptr;
                other.m_api = nullptr;
            }
            return *this;
        }

        ~Renderer()
        {
            destroy();
        }

        bool isValid() const noexcept
        {
            return m_renderer && compatible(m_api);
        }

        KeraRenderer* native() const noexcept
        {
            return m_renderer;
        }

        const KeraRendererApiV1* api() const noexcept
        {
            return m_api;
        }

        void destroy() noexcept
        {
            if (isValid())
            {
                m_api->destroy(m_renderer);
            }
            resetRecording();
            m_renderer = nullptr;
            clearLayoutCache();
        }

        void shutdown() noexcept
        {
            resetRecording();
            clearLayoutCache();
            if (isValid())
            {
                m_api->shutdown(m_renderer);
            }
        }

        KeraExtent2D getDrawableExtent() const noexcept
        {
            return isValid() ? m_api->get_drawable_extent(m_renderer) : KeraExtent2D{};
        }

        KeraRendererStats getStats() const noexcept
        {
            return isValid() ? m_api->get_stats(m_renderer) : KeraRendererStats{};
        }

        bool resize(KeraExtent2D extent) noexcept
        {
            return isValid() && m_api->resize(m_renderer, extent) != 0;
        }

        bool initializeUi() noexcept
        {
            return isValid() && m_api->initialize_ui(m_renderer) != 0;
        }

        void shutdownUi() noexcept
        {
            if (isValid())
            {
                m_api->shutdown_ui(m_renderer);
            }
        }

        void handleUiEvent(const void* event) noexcept
        {
            if (isValid())
            {
                m_api->handle_ui_event(m_renderer, event);
            }
        }

        void beginUi() noexcept
        {
            if (isValid())
            {
                m_api->begin_ui(m_renderer);
            }
        }

        void endUi() noexcept
        {
            if (isValid())
            {
                m_api->end_ui(m_renderer);
            }
        }

        void renderUi(KeraFrameHandle frame) noexcept
        {
            if (isValid())
            {
                m_api->render_ui(m_renderer, frame);
            }
        }

        bool isUiAvailable() const noexcept
        {
            return isValid() && m_api->is_ui_available(m_renderer) != 0;
        }

        // Borrows the renderer and path; both must outlive the helper. Each pass creates a separate program.
        class ShaderFile
        {
        public:
            KeraShaderProgramHandle graphics(const char* vertex = nullptr, const char* fragment = nullptr,
                                             const char* debug_name = nullptr) const noexcept
            {
                GraphicsShaderProgramDesc desc{};
                desc.path = m_path;
                if (vertex)
                {
                    desc.vertex_entry_point = stringView(vertex);
                }

                if (fragment)
                {
                    desc.fragment_entry_point = stringView(fragment);
                }
                desc.debug_name = stringView(debug_name);
                return m_renderer.createGraphicsShaderProgram(desc);
            }

        private:
            friend class Renderer;
            ShaderFile(Renderer& renderer, KeraStringView path) : m_renderer(renderer), m_path(path) {}

            Renderer& m_renderer;
            KeraStringView m_path;
        };

        bool addShaderSearchDirectory(const char* directory) noexcept
        {
            return isValid() && KERA_RENDERER_API_HAS_MEMBER(m_api, add_shader_search_directory) &&
                   m_api->add_shader_search_directory(m_renderer, stringView(directory)) != 0;
        }

        ShaderFile shaderFile(const char* path) noexcept
        {
            return {*this, stringView(path)};
        }

        Result<KeraShaderProgramHandle> loadShader(const char* path, const char* vertex = nullptr,
                                                   const char* fragment = nullptr, const char* debug_name = nullptr)
        {
            using Output = Result<KeraShaderProgramHandle>;
            if (!isValid())
            {
                return Output::failure(ErrorCode::INVALID_STATE, "Renderer is not initialized.");
            }

            if (!path || !*path)
            {
                return Output::failure(ErrorCode::INVALID_ARGUMENT, "Shader path is empty.");
            }

            if (KERA_RENDERER_API_HAS_MEMBER(m_api, create_graphics_shader_program_checked))
            {
                GraphicsShaderProgramDesc desc{};
                desc.path = stringView(path);
                if (vertex)
                {
                    desc.vertex_entry_point = stringView(vertex);
                }

                if (fragment)
                {
                    desc.fragment_entry_point = stringView(fragment);
                }

                desc.debug_name = stringView(debug_name);
                const auto abi_desc = desc.view();
                KeraError error{};
                auto program = m_api->create_graphics_shader_program_checked(m_renderer, &abi_desc, &error);

                if (!program.isValid())
                {
                    return Output::failure(fromAbiError(error));
                }
                return Output::success(program);
            }
            auto program = shaderFile(path).graphics(vertex, fragment, debug_name);
            if (!program.isValid())
            {
                char message[512] = "Failed to load or compile shader: ";
                const size_t offset = strlen(message);
                const size_t available = sizeof(message) - offset - 1;
                const size_t length = strlen(path);
                memcpy(message + offset, path, length < available ? length : available);
                return Output::failure(ErrorCode::BACKEND_FAILURE, message);
            }
            return Output::success(program);
        }

        Result<KeraGraphicsPipelineHandle> createPipeline(const GraphicsPipelineCreateDesc& desc)
        {
            using Output = Result<KeraGraphicsPipelineHandle>;
            if (!isValid())
            {
                return Output::failure(ErrorCode::INVALID_STATE, "Renderer is not initialized.");
            }

            if (!desc.shader_program.isValid())
            {
                return Output::failure(ErrorCode::INVALID_HANDLE, "Pipeline requires a valid shader program.");
            }

            if (!desc.vertex_input)
            {
                const auto message = desc.vertex_input.validationReport().issues[0].message;
                return Output::failure(Error(ErrorCode::VERTEX_LAYOUT_MISMATCH, message.data, message.size));
            }
            if (KERA_RENDERER_API_HAS_MEMBER(m_api, create_graphics_pipeline_checked))
            {
                const auto abi_desc = pipelineView(desc);
                KeraError error{};
                auto pipeline = m_api->create_graphics_pipeline_checked(m_renderer, &abi_desc, &error);
                if (!pipeline.isValid())
                {
                    return Output::failure(fromAbiError(error));
                }
                return Output::success(pipeline);
            }

            auto pipeline = createGraphicsPipeline(desc);
            if (!pipeline.isValid())
            {
                return Output::failure(ErrorCode::BACKEND_FAILURE, "Failed to create graphics pipeline.");
            }
            return Output::success(pipeline);
        }

        KeraShaderProgramHandle createGraphicsShaderProgram(const GraphicsShaderProgramDesc& desc) noexcept
        {
            if (!isValid())
            {
                return {};
            }
            const auto abi_desc = desc.view();
            return m_api->create_graphics_shader_program(m_renderer, &abi_desc);
        }

        bool destroyShaderProgram(KeraShaderProgramHandle program) noexcept
        {
            return isValid() && m_api->destroy_shader_program(m_renderer, program) != 0;
        }

        KeraBufferHandle createBuffer(const BufferDesc& desc) noexcept
        {
            if (!isValid())
            {
                return {};
            }
            const auto abi_desc = desc.view();
            return m_api->create_buffer(m_renderer, &abi_desc);
        }

        KeraBufferHandle createUniformRingBuffer(size_t element_size, uint32_t slot_count) noexcept
        {
            return isValid() ? m_api->create_uniform_ring_buffer(m_renderer, element_size, slot_count)
                             : KeraBufferHandle{};
        }

        template <BufferElement T>
        VertexBuffer<T> createVertexBuffer(const T* data, size_t count, KeraStringView debug_name = {}) noexcept
        {
            return createUploadedBuffer<EBufferUsageKind::VERTEX>(data, count, debug_name);
        }

        template <BufferElement T, size_t N>
        VertexBuffer<T> createVertexBuffer(const T (&data)[N], KeraStringView debug_name = {}) noexcept
        {
            return createVertexBuffer(data, N, debug_name);
        }

        template <typename Range>
        auto createVertexBuffer(const Range& data, KeraStringView debug_name = {}) noexcept
            -> decltype(createVertexBuffer(data.data(), data.size()))
        {
            return createVertexBuffer(data.data(), data.size(), debug_name);
        }

        template <IndexElement T>
        IndexBuffer<T> createIndexBuffer(const T* data, size_t count, KeraStringView debug_name = {}) noexcept
        {
            return createUploadedBuffer<EBufferUsageKind::INDEX>(data, count, debug_name);
        }

        template <IndexElement T, size_t N>
        IndexBuffer<T> createIndexBuffer(const T (&data)[N], KeraStringView debug_name = {}) noexcept
        {
            return createIndexBuffer(data, N, debug_name);
        }

        template <typename Range>
        auto createIndexBuffer(const Range& data, KeraStringView debug_name = {}) noexcept
            -> decltype(createIndexBuffer(data.data(), data.size()))
        {
            return createIndexBuffer(data.data(), data.size(), debug_name);
        }

        template <BufferElement T>
        UniformBuffer<T> createUniformBuffer(uint32_t slot_count = 3) noexcept
        {
            if (!slot_count)
            {
                return {};
            }
            const auto handle = createUniformRingBuffer(sizeof(T), slot_count);
            return {handle, handle.isValid() ? slot_count : 0u};
        }

        template <BufferElement T>
        bool uploadUniformBuffer(UniformBuffer<T> buffer, KeraFrameHandle frame, const T& data) noexcept
        {
            return buffer.isValid() && uploadUniformRingBuffer(buffer.handle, frame, &data, sizeof(T));
        }

        template <BufferElement T, EBufferUsageKind Usage>
        bool destroyBuffer(TypedBuffer<T, Usage> buffer) noexcept
        {
            return destroyBuffer(buffer.handle);
        }

        bool destroyBuffer(KeraBufferHandle buffer) noexcept
        {
            return isValid() && m_api->destroy_buffer(m_renderer, buffer) != 0;
        }

        bool mapBuffer(KeraBufferHandle buffer, void** data) noexcept
        {
            return isValid() && m_api->map_buffer(m_renderer, buffer, data) != 0;
        }

        void unmapBuffer(KeraBufferHandle buffer) noexcept
        {
            if (isValid())
            {
                m_api->unmap_buffer(m_renderer, buffer);
            }
        }

        bool uploadBuffer(KeraBufferHandle buffer, const void* data, size_t size, size_t offset = 0) noexcept
        {
            return isValid() && m_api->upload_buffer(m_renderer, buffer, data, size, offset) != 0;
        }

        bool uploadUniformRingBuffer(KeraBufferHandle buffer, KeraFrameHandle frame, const void* data,
                                     size_t size) noexcept
        {
            return isValid() && m_api->upload_uniform_ring_buffer(m_renderer, buffer, frame, data, size) != 0;
        }

        KeraUniformRingBufferInfo getUniformRingBufferInfo(KeraBufferHandle buffer) const noexcept
        {
            return isValid() ? m_api->get_uniform_ring_buffer_info(m_renderer, buffer) : KeraUniformRingBufferInfo{};
        }

        uint32_t getUniformRingBufferSlot(KeraBufferHandle buffer, KeraFrameHandle frame) const noexcept
        {
            return isValid() ? m_api->get_uniform_ring_buffer_slot(m_renderer, buffer, frame) : 0;
        }

        size_t getUniformRingBufferSlotOffset(KeraBufferHandle buffer, uint32_t slot) const noexcept
        {
            return isValid() ? m_api->get_uniform_ring_buffer_slot_offset(m_renderer, buffer, slot) : 0;
        }

        KeraTextureHandle createTexture(const TextureDesc& desc) noexcept
        {
            if (!isValid())
            {
                return {};
            }
            const auto abi_desc = desc.view();
            return m_api->create_texture(m_renderer, &abi_desc);
        }

        bool uploadTexture(KeraTextureHandle texture, const void* data, size_t size) noexcept
        {
            return isValid() && m_api->upload_texture(m_renderer, texture, data, size) != 0;
        }

        bool destroyTexture(KeraTextureHandle texture) noexcept
        {
            return isValid() && m_api->destroy_texture(m_renderer, texture) != 0;
        }

        KeraSamplerHandle createSampler(const KeraSamplerDesc& desc = {}) noexcept
        {
            return isValid() ? m_api->create_sampler(m_renderer, &desc) : KeraSamplerHandle{};
        }

        bool destroySampler(KeraSamplerHandle sampler) noexcept
        {
            return isValid() && m_api->destroy_sampler(m_renderer, sampler) != 0;
        }

        KeraRenderTargetHandle createRenderTarget(const KeraRenderTargetDesc& desc) noexcept
        {
            return isValid() ? m_api->create_render_target(m_renderer, &desc) : KeraRenderTargetHandle{};
        }

        bool destroyRenderTarget(KeraRenderTargetHandle target) noexcept
        {
            return isValid() && m_api->destroy_render_target(m_renderer, target) != 0;
        }

        KeraGraphicsPipelineHandle createGraphicsPipeline(const GraphicsPipelineCreateDesc& desc) noexcept
        {
            if (!isValid())
            {
                return {};
            }
            if (!desc.vertex_input)
            {
                keraLog(KERA_LOG_LEVEL_ERROR, desc.vertex_input.validationReport().issues[0].message);
                return {};
            }
            const auto abi_desc = pipelineView(desc);
            return m_api->create_graphics_pipeline(m_renderer, &abi_desc);
        }

        bool supportsAttachmentRendering() const noexcept
        {
            return isValid() && KERA_RENDERER_API_HAS_MEMBER(m_api, get_attachment_capabilities) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, validate_attachment_texture_desc) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, validate_attachment_rendering_desc) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, validate_attachment_graphics_pipeline_desc) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, create_attachment_texture) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, create_attachment_graphics_pipeline) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, begin_attachment_rendering) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, end_attachment_rendering);
        }

        bool supportsAttachmentResolve() const noexcept
        {
            return isValid() && KERA_RENDERER_API_HAS_MEMBER(m_api, resolve_attachment_texture);
        }

        KeraAttachmentCapabilities getAttachmentCapabilities() const noexcept
        {
            return isValid() && KERA_RENDERER_API_HAS_MEMBER(m_api, get_attachment_capabilities)
                       ? m_api->get_attachment_capabilities(m_renderer)
                       : KeraAttachmentCapabilities{};
        }

        bool validateAttachmentTextureDesc(const KeraAttachmentTextureDesc& desc,
                                           KeraAttachmentError* error = nullptr) const noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, validate_attachment_texture_desc))
            {
                setAttachmentUnavailableError(error);
                return false;
            }
            return m_api->validate_attachment_texture_desc(&desc, error) != 0;
        }

        bool validateAttachmentRenderingDesc(const KeraAttachmentRenderingDesc& desc,
                                             KeraAttachmentError* error = nullptr) const noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, validate_attachment_rendering_desc))
            {
                setAttachmentUnavailableError(error);
                return false;
            }
            return m_api->validate_attachment_rendering_desc(&desc, error) != 0;
        }

        bool validateAttachmentGraphicsPipelineDesc(const KeraAttachmentGraphicsPipelineDesc& desc,
                                                    KeraAttachmentError* error = nullptr) const noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, validate_attachment_graphics_pipeline_desc))
            {
                setAttachmentUnavailableError(error);
                return false;
            }
            return m_api->validate_attachment_graphics_pipeline_desc(&desc, error) != 0;
        }

        KeraTextureHandle createAttachmentTexture(const KeraAttachmentTextureDesc& desc,
                                                  KeraAttachmentError* error = nullptr) noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, create_attachment_texture))
            {
                setAttachmentUnavailableError(error);
                return {};
            }
            return m_api->create_attachment_texture(m_renderer, &desc, error);
        }

        /// Creates a graphics pipeline for passes that match the descriptor's formats and sample count.
        /// @param desc Requires at least one attachment. Depth testing or writing requires a depth format.
        /// @return A handle to destroy through this renderer before destroying its shader program,
        /// or an error. Incompatible ABI versions and missing creation callbacks report UNSUPPORTED.
        Result<KeraGraphicsPipelineHandle> createAttachmentPipeline(const AttachmentPipelineCreateDesc& desc)
        {
            using Output = Result<KeraGraphicsPipelineHandle>;
            if (!isValid())
            {
                return Output::failure(ErrorCode::INVALID_STATE, "Renderer is not initialized.");
            }

            if (m_api->abi_version != KERA_RENDERER_ABI_VERSION)
            {
                return Output::failure(ErrorCode::UNSUPPORTED, "Unsupported renderer ABI version.");
            }

            if (!desc.shader_program.isValid())
            {
                return Output::failure(ErrorCode::INVALID_HANDLE, "Pipeline requires a valid shader program.");
            }

            if (!desc.vertex_input)
            {
                const auto message = desc.vertex_input.validationReport().issues[0].message;
                return Output::failure(Error(ErrorCode::VERTEX_LAYOUT_MISMATCH, message.data, message.size));
            }

            const auto& colors = desc.color_formats;
            if (colors.m_count > KERA_RENDERER_ATTACHMENTS_MAX_COLOR_ATTACHMENTS)
            {
                return Output::failure(ErrorCode::VALIDATION_FAILED, "Too many pipeline color attachments.");
            }

            if (!desc.depth_format.m_present && (desc.depth_test || desc.depth_write))
            {
                return Output::failure(ErrorCode::VALIDATION_FAILED,
                                       "Depth testing or writing requires a depth format.");
            }

            const KeraAttachmentGraphicsPipelineDesc abi_desc{
                .struct_size = sizeof(KeraAttachmentGraphicsPipelineDesc),
                .shader_program = desc.shader_program,
                .vertex_input = desc.vertex_input.view(),
                .color_formats = colors.m_count ? colors.m_formats : nullptr,
                .color_format_count = static_cast<uint32_t>(colors.m_count),
                .depth_format = static_cast<KeraTextureFormat>(desc.depth_format.m_format),
                .has_depth_attachment = static_cast<uint8_t>(desc.depth_format.m_present),
                .sample_count = desc.sample_count,
                .topology = static_cast<KeraPrimitiveTopologyKind>(desc.topology),
                .cull_mode = static_cast<KeraCullModeKind>(desc.cull_mode),
                .front_face = static_cast<KeraFrontFaceKind>(desc.front_face),
                .blend_mode = static_cast<KeraBlendModeKind>(desc.blend_mode),
                .depth_test = static_cast<uint8_t>(desc.depth_test),
                .depth_write = static_cast<uint8_t>(desc.depth_write),
                .debug_name = desc.debug_name,
            };

            KeraAttachmentError error{};
            auto pipeline = createAttachmentGraphicsPipeline(abi_desc, &error);
            if (pipeline.isValid())
            {
                return Output::success(pipeline);
            }

            const auto code = attachmentErrorCode(error.code);
            if (!error.message.data || !error.message.size)
            {
                return Output::failure(code, "Attachment pipeline creation failed.");
            }
            return Output::failure(Error(code, error.message.data, error.message.size));
        }

        KeraGraphicsPipelineHandle createAttachmentGraphicsPipeline(const KeraAttachmentGraphicsPipelineDesc& desc,
                                                                    KeraAttachmentError* error = nullptr) noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, create_attachment_graphics_pipeline))
            {
                setAttachmentUnavailableError(error);
                return {};
            }
            return m_api->create_attachment_graphics_pipeline(m_renderer, &desc, error);
        }

        bool beginAttachmentRendering(KeraFrameHandle frame, const KeraAttachmentRenderingDesc& desc,
                                      KeraAttachmentError* error = nullptr) noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, begin_attachment_rendering))
            {
                setAttachmentUnavailableError(error);
                return false;
            }
            if (m_in_pass || m_in_attachments || !m_api->begin_attachment_rendering(m_renderer, frame, &desc, error))
            {
                return false;
            }
            m_in_attachments = frame.isValid() && frame == m_recording;
            return true;
        }

        bool endAttachmentRendering(KeraFrameHandle frame, KeraAttachmentError* error = nullptr) noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, end_attachment_rendering))
            {
                setAttachmentUnavailableError(error);
                return false;
            }
            if (m_in_pass || !m_api->end_attachment_rendering(m_renderer, frame, error))
            {
                return false;
            }
            if (frame == m_recording)
            {
                m_in_attachments = false;
            }
            return true;
        }

        bool resolveAttachmentTexture(KeraFrameHandle frame, KeraTextureHandle source, KeraTextureHandle destination,
                                      KeraAttachmentError* error = nullptr) noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, resolve_attachment_texture))
            {
                setAttachmentUnavailableError(error);
                return false;
            }
            return m_api->resolve_attachment_texture(m_renderer, frame, source, destination, error) != 0;
        }
        KeraRendererValidationReport validateVertexInputLayout(KeraShaderProgramHandle shader_program,
                                                               const VertexInputLayout& vertex_input) const noexcept
        {
            if (!vertex_input)
            {
                return vertex_input.validationReport();
            }
            if (!isValid() || !m_api->validate_vertex_input_layout)
            {
                static constexpr KeraRendererValidationIssue kUnavailable{
                    stringView("Vertex input validation is unavailable."), {}, 0, 0};
                return {&kUnavailable, 1};
            }
            return m_api->validate_vertex_input_layout(m_renderer, shader_program, vertex_input.view());
        }

        /// Checks T against the named uniform in the shader program.
        template <BufferElement T>
        KeraRendererValidationReport validateUniformLayout(KeraShaderProgramHandle program,
                                                           const char* name) const noexcept
        {
            if (!isValid() || !KERA_RENDERER_API_HAS_MEMBER(m_api, validate_uniform_layout))
            {
                static constexpr KeraRendererValidationIssue kUnavailable{
                    stringView("Uniform layout validation is unavailable."), {}, 0, 0};
                return {&kUnavailable, 1};
            }
            return m_api->validate_uniform_layout(m_renderer, program, stringView(name), detail::uniformLayout<T>());
        }

        bool destroyGraphicsPipeline(KeraGraphicsPipelineHandle pipeline) noexcept
        {
            return isValid() && m_api->destroy_graphics_pipeline(m_renderer, pipeline) != 0;
        }

        KeraDescriptorSetHandle createDescriptorSet(KeraGraphicsPipelineHandle pipeline, uint32_t set = 0) noexcept
        {
            return isValid() ? m_api->create_descriptor_set(m_renderer, pipeline, set) : KeraDescriptorSetHandle{};
        }

        bool destroyDescriptorSet(KeraDescriptorSetHandle set) noexcept
        {
            if (!isValid() || !m_api->destroy_descriptor_set(m_renderer, set))
            {
                return false;
            }

            for (auto& entry : m_layouts)
            {
                if (entry.set == set)
                {
                    entry.type = nullptr;
                }
            }
            return true;
        }

        /// Starts a descriptor update with uniform byte offsets defaulting to zero.
        DescriptorSetWriter updateDescriptors(KeraDescriptorSetHandle set) noexcept;

        /// Starts an update that selects the current ring slot for typed uniform buffers.
        DescriptorSetWriter updateDescriptors(KeraDescriptorSetHandle set, KeraFrameHandle frame) noexcept;
        /// Acquires a frame for recording. Submit it explicitly with Frame::submit().
        /// @return An invalid frame if acquisition fails or another frame is still active.
        [[nodiscard]] Frame beginFrame() noexcept;

        void beginRenderPass(KeraFrameHandle frame, const KeraRenderPassDesc& desc) noexcept
        {
            if (isValid() && frame.isValid() && frame == m_recording && !m_in_attachments && !m_in_pass)
            {
                startPass();
                m_api->begin_render_pass(m_renderer, frame, &desc);
            }
        }

        void beginRenderPass(KeraFrameHandle frame, KeraRenderTargetHandle target,
                             const KeraRenderPassDesc& desc) noexcept
        {
            if (isValid() && frame.isValid() && frame == m_recording && !m_in_attachments && !m_in_pass &&
                target.isValid())
            {
                startPass();
                m_api->begin_render_pass_target(m_renderer, frame, target, &desc);
            }
        }

        void endRenderPass(KeraFrameHandle frame) noexcept
        {
            if (isValid() && frame == m_recording && m_in_pass)
            {
                m_in_pass = false;
                m_api->end_render_pass(m_renderer, frame);
            }
        }

        void bindPipeline(KeraFrameHandle frame, KeraGraphicsPipelineHandle pipeline) noexcept
        {
            if (isValid())
            {
                if (m_in_pass && frame == m_recording)
                {
                    m_pipeline = pipeline;
                }
                m_api->bind_pipeline(m_renderer, frame, pipeline);
            }
        }

        template <BufferElement T>
        void bindVertexBuffer(KeraFrameHandle frame, uint32_t slot, VertexBuffer<T> buffer, size_t offset = 0) noexcept
        {
            bindVertexBuffer(frame, slot, buffer.handle, offset);
        }

        template <IndexElement T>
        void bindIndexBuffer(KeraFrameHandle frame, IndexBuffer<T> buffer, size_t offset = 0) noexcept
        {
            bindIndexBuffer(frame, buffer.handle, detail::IndexTraits<T>::kFormat, offset);
        }

        void bindVertexBuffer(KeraFrameHandle frame, uint32_t slot, KeraBufferHandle buffer, size_t offset = 0) noexcept
        {
            if (isValid())
            {
                m_api->bind_vertex_buffer(m_renderer, frame, slot, buffer, offset);
            }
        }

        void bindIndexBuffer(KeraFrameHandle frame, KeraBufferHandle buffer, EIndexFormat format,
                             size_t offset = 0) noexcept
        {
            if (isValid())
            {
                if (m_in_pass && frame == m_recording)
                {
                    m_has_indices = buffer.isValid();
                }
                m_api->bind_index_buffer(m_renderer, frame, buffer, static_cast<KeraIndexFormat>(format), offset);
            }
        }

        void bindDescriptorSet(KeraFrameHandle frame, KeraGraphicsPipelineHandle pipeline,
                               KeraDescriptorSetHandle set) noexcept
        {
            if (isValid())
            {
                m_api->bind_descriptor_set(m_renderer, frame, pipeline, 0, set);
            }
        }

        void drawIndexed(KeraFrameHandle frame, uint32_t index_count, uint32_t instance_count = 1) noexcept
        {
            if (isValid())
            {
                m_api->draw_indexed(m_renderer, frame, index_count, instance_count);
            }
        }

        bool endFrame(KeraFrameHandle frame) noexcept
        {
            if (!isValid() || m_in_pass || m_in_attachments || !frame.isValid() || frame != m_recording)
            {
                return false;
            }
            resetRecording();
            return m_api->end_frame(m_renderer, frame) != 0;
        }

        bool loadGltfModel(const KeraGltfLoadDesc& desc, KeraGltfLoadedModel& out_model) noexcept
        {
            return isValid() && m_api->load_gltf_model(m_renderer, &desc, &out_model) != 0;
        }

        void destroyGltfModel(KeraGltfLoadedModel& model) noexcept
        {
            if (isValid())
            {
                m_api->destroy_gltf_model(m_renderer, &model);
            }
        }

        bool supportsGltfSceneLoading() const noexcept
        {
            return isValid() && KERA_RENDERER_API_HAS_MEMBER(m_api, load_gltf_scene) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, destroy_gltf_scene);
        }

        bool loadGltfScene(const KeraGltfLoadDesc& desc, KeraGltfLoadedScene& out_scene) noexcept
        {
            return supportsGltfSceneLoading() && m_api->load_gltf_scene(m_renderer, &desc, &out_scene) != 0;
        }

        void destroyGltfScene(KeraGltfLoadedScene& scene) noexcept
        {
            if (supportsGltfSceneLoading())
            {
                m_api->destroy_gltf_scene(m_renderer, &scene);
            }
        }

        bool loadIblEnvironment(const IblEnvironmentLoadDesc& desc, KeraIblEnvironment& out_environment) noexcept
        {
            return isValid() && m_api->load_ibl_environment(m_renderer, &desc, &out_environment) != 0;
        }

        void destroyIblEnvironment(KeraIblEnvironment& env) noexcept
        {
            if (isValid())
            {
                m_api->destroy_ibl_environment(m_renderer, &env);
            }
        }

        bool supportsGpuTiming() const noexcept
        {
            return isValid() && KERA_RENDERER_API_HAS_MEMBER(m_api, supports_gpu_timing) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, begin_gpu_timing_scope) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, end_gpu_timing_scope) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, take_completed_gpu_timings) &&
                   KERA_RENDERER_API_HAS_MEMBER(m_api, destroy_gpu_timings) &&
                   m_api->supports_gpu_timing(m_renderer) != 0;
        }

        bool beginGpuTimingScope(KeraFrameHandle frame, uint32_t scope_id) noexcept
        {
            return supportsGpuTiming() && m_api->begin_gpu_timing_scope(m_renderer, frame, scope_id) != 0;
        }

        bool endGpuTimingScope(KeraFrameHandle frame, uint32_t scope_id) noexcept
        {
            return supportsGpuTiming() && m_api->end_gpu_timing_scope(m_renderer, frame, scope_id) != 0;
        }

        bool takeCompletedGpuTimings(KeraGpuTimingFrameList& out_timings) noexcept
        {
            out_timings = {};
            return supportsGpuTiming() && m_api->take_completed_gpu_timings(m_renderer, &out_timings) != 0;
        }

        void destroyGpuTimings(KeraGpuTimingFrameList& timings) noexcept
        {
            if (isValid() && KERA_RENDERER_API_HAS_MEMBER(m_api, destroy_gpu_timings))
            {
                m_api->destroy_gpu_timings(m_renderer, &timings);
            }
            else
            {
                timings = {};
            }
        }

    private:
        template <EBufferUsageKind Usage, BufferElement T>
        TypedBuffer<T, Usage> createUploadedBuffer(const T* data, size_t count, KeraStringView debug_name = {}) noexcept
        {
            if (!data || !count || count > UINT32_MAX || count > SIZE_MAX / sizeof(T))
            {
                return {};
            }

            const size_t bytes = count * sizeof(T);
            const auto handle = createBuffer(
                {.size = bytes, .usage = Usage, .memory_access = EMemoryAccess::CPU_WRITE, .debug_name = debug_name});

            if (!handle.isValid())
            {
                return {};
            }

            if (!uploadBuffer(handle, data, bytes))
            {
                destroyBuffer(handle);
                return {};
            }
            return {handle, static_cast<uint32_t>(count)};
        }

        static Error fromAbiError(const KeraError& error) noexcept
        {
            if (error.code == KERA_ERROR_NONE) return {ErrorCode::BACKEND_FAILURE, "Renderer operation failed."};
            return {static_cast<ErrorCode>(error.code), error.message};
        }

        static KeraGraphicsPipelineCreateDesc pipelineView(const GraphicsPipelineCreateDesc& desc) noexcept
        {
            return {
                desc.shader_program,
                desc.vertex_input.view(),
                desc.render_target,
                static_cast<KeraPrimitiveTopologyKind>(desc.topology),
                static_cast<KeraCullModeKind>(desc.cull_mode),
                static_cast<KeraFrontFaceKind>(desc.front_face),
                static_cast<KeraBlendModeKind>(desc.blend_mode),
                static_cast<uint8_t>(desc.depth_test ? 1 : 0),
                static_cast<uint8_t>(desc.depth_write ? 1 : 0),
                desc.debug_name,
            };
        }

        static ErrorCode attachmentErrorCode(KeraAttachmentErrorCode code) noexcept
        {
            switch (code)
            {
                case KERA_ATTACHMENT_ERROR_INVALID_HANDLE:
                    return ErrorCode::INVALID_HANDLE;
                case KERA_ATTACHMENT_ERROR_INVALID_STATE:
                    return ErrorCode::INVALID_STATE;
                case KERA_ATTACHMENT_ERROR_UNSUPPORTED:
                    return ErrorCode::UNSUPPORTED;
                case KERA_ATTACHMENT_ERROR_OUT_OF_MEMORY:
                    return ErrorCode::OUT_OF_MEMORY;
                case KERA_ATTACHMENT_ERROR_VALIDATION_FAILED:
                    return ErrorCode::VALIDATION_FAILED;
                case KERA_ATTACHMENT_ERROR_RESOURCE_IN_USE:
                    return ErrorCode::RESOURCE_IN_USE;
                case KERA_ATTACHMENT_ERROR_NONE:
                case KERA_ATTACHMENT_ERROR_BACKEND_FAILURE:
                default:
                    return ErrorCode::BACKEND_FAILURE;
            }
        }

        static void setAttachmentUnavailableError(KeraAttachmentError* error) noexcept
        {
            if (error)
            {
                error->code = KERA_ATTACHMENT_ERROR_UNSUPPORTED;
                error->message = stringView("Core attachment rendering is unavailable.");
            }
        }

        friend class Frame;
        friend class RenderPassRecording;
        FrameHandle m_recording{};
        uint64_t m_frame_serial = 0;
        uint64_t m_pass_serial = 0;
        GraphicsPipelineHandle m_pipeline{};
        bool m_has_indices = false;
        bool m_in_pass = false;
        bool m_in_attachments = false;

        void startPass() noexcept
        {
            ++m_pass_serial;
            m_in_pass = true;
            m_pipeline = {};
            m_has_indices = false;
        }

        void resetRecording() noexcept
        {
            ++m_frame_serial;
            m_recording = {};
            m_in_attachments = false;
            m_in_pass = false;
        }

        friend class DescriptorSetWriter;

        // Bounded, allocation-free cache. Set generations distinguish recycled handles.
        struct LayoutEntry
        {
            KeraDescriptorSetHandle set{};
            const void* type = nullptr;
            char name[64]{};
        };
        LayoutEntry m_layouts[8]{};
        size_t m_next_layout = 0;

        void clearLayoutCache() noexcept
        {
            for (auto& entry : m_layouts)
            {
                entry.type = nullptr;
            }
        }

        /// Reuses successful layout checks for the same descriptor set, binding name and type.
        template <typename T>
        KeraRendererValidationReport checkLayout(KeraDescriptorSetHandle set, KeraStringView name) noexcept
        {
            // Each T has its own address. Match it with the set and binding name.
            static const char type_id = 0;
            for (const auto& entry : m_layouts)
            {
                if (entry.type == &type_id && entry.set == set && strcmp(entry.name, name.data) == 0)
                {
                    return {};
                }
            }

            auto report = m_api->validate_descriptor_uniform_layout(m_renderer, set, name, detail::uniformLayout<T>());
            // Cache only successful checks whose names fit without truncation.
            if (!report.issue_count && name.size < sizeof(LayoutEntry::name))
            {
                auto& entry = m_layouts[m_next_layout];
                m_next_layout = (m_next_layout + 1) % 8;

                entry.set = set;
                entry.type = &type_id;
                memcpy(entry.name, name.data, name.size + 1);
            }
            return report;
        }

        static bool compatible(const KeraRendererApiV1* api) noexcept
        {
            if (!api || api->abi_version != KERA_RENDERER_ABI_VERSION)
            {
                return false;
            }
            return api->struct_size >= KERA_RENDERER_API_V1_SIZE_THROUGH(destroy_ibl_environment) && api->destroy;
        }

        KeraRenderer* m_renderer = nullptr;
        const KeraRendererApiV1* m_api = nullptr;
    };

    /// A non-owning view of an acquired frame. All copies refer to the same frame.
    /// @note Do not move or destroy the renderer while using the frame or any of its passes.
    class Frame
    {
    public:
        /// Returns whether this frame is still active.
        bool isValid() const noexcept
        {
            return m_renderer.isValid() && m_serial == m_renderer.m_frame_serial && m_handle.isValid();
        }

        explicit operator bool() const noexcept
        {
            return isValid();
        }

        /// Returns the underlying handle for uploads and other handle-based commands.
        operator FrameHandle() const noexcept
        {
            return isValid() ? m_handle : FrameHandle{};
        }

        /// Submits the frame to the backend.
        /// @return @c false if the frame is invalid, a pass is open, or the backend rejects the submission.
        /// @note If a pass is open, end it and retry. Once submission reaches the backend, all frame copies
        /// become invalid, even if submission fails.
        bool submit() const noexcept
        {
            return isValid() && m_renderer.endFrame(m_handle);
        }

        /// Records a backbuffer pass with default clear values.
        /// @return @c true if the callback was invoked. The pass ends automatically when @p draw returns.
        template <typename Draw>
        bool renderPass(Draw&& draw) const
        {
            return renderPass(KeraRenderPassDesc{{}, 1.0f}, static_cast<Draw&&>(draw));
        }

        /// Records an offscreen pass with default clear values.
        /// @return @c true if the callback was invoked. The pass ends automatically when @p draw returns.
        template <typename Draw>
        bool renderPass(RenderTargetHandle target, Draw&& draw) const
        {
            return renderPass(target, KeraRenderPassDesc{{}, 1.0f}, static_cast<Draw&&>(draw));
        }

        /// Records a backbuffer pass with the supplied clear values.
        /// @return @c true if the callback was invoked. The pass ends automatically when @p draw returns.
        template <typename Draw>
        bool renderPass(const KeraRenderPassDesc& desc, Draw&& draw) const;

        /// Records an offscreen pass with the supplied clear values.
        /// @return @c true if the callback was invoked. The pass ends automatically when @p draw returns.
        template <typename Draw>
        bool renderPass(RenderTargetHandle target, const KeraRenderPassDesc& desc, Draw&& draw) const;

    private:
        friend class Renderer;
        friend class RenderPassRecording;
        Frame(Renderer& renderer, FrameHandle handle) noexcept
            : m_renderer(renderer), m_handle(handle), m_serial(renderer.m_frame_serial)
        {
        }

        Renderer& m_renderer;
        FrameHandle m_handle;
        uint64_t m_serial;
    };

    /// Non-owning pair of typed buffers for RenderPassRecording::draw().
    template <BufferElement V, IndexElement I>
    struct IndexedMesh
    {
        VertexBuffer<V> vertices;
        IndexBuffer<I> indices;
    };

    /// Records commands during a Frame::renderPass() callback. Do not retain the pass after the callback returns.
    /// @note A command returns @c true if it was forwarded to the backend. This does not indicate GPU completion.
    class RenderPassRecording
    {
    public:
        RenderPassRecording(const RenderPassRecording&) = delete;
        RenderPassRecording& operator=(const RenderPassRecording&) = delete;
        /// Returns whether this pass is still active and accepts commands.
        explicit operator bool() const noexcept
        {
            return m_frame.isValid() && m_frame.m_renderer.m_in_pass && m_serial == m_frame.m_renderer.m_pass_serial;
        }

        /// Selects the graphics pipeline for subsequent descriptor bindings and draws.
        bool bindPipeline(GraphicsPipelineHandle pipeline) noexcept
        {
            if (!*this || !pipeline.isValid())
            {
                return false;
            }

            m_frame.m_renderer.bindPipeline(m_frame, pipeline);
            return true;
        }

        /// Binds @p set at index 0 using the current graphics pipeline.
        /// @pre Bind a graphics pipeline in this pass before binding a descriptor set.
        bool bindDescriptorSet(DescriptorSetHandle set) noexcept
        {
            if (!*this || !m_frame.m_renderer.m_pipeline.isValid() || !set.isValid())
            {
                return false;
            }

            m_frame.m_renderer.bindDescriptorSet(m_frame, m_frame.m_renderer.m_pipeline, set);
            return true;
        }

        /// Binds a typed vertex stream to @p slot, starting at byte offset @p offset.
        template <BufferElement T>
        bool bindVertexBuffer(VertexBuffer<T> buffer, uint32_t slot = 0, size_t offset = 0) noexcept
        {
            return bindVertexBuffer(buffer.handle, slot, offset);
        }

        /// Binds a raw vertex buffer. The offset is measured in bytes.
        bool bindVertexBuffer(BufferHandle buffer, uint32_t slot = 0, size_t offset = 0) noexcept
        {
            if (!*this || !buffer.isValid())
            {
                return false;
            }

            m_frame.m_renderer.bindVertexBuffer(m_frame, slot, buffer, offset);
            return true;
        }

        /// Infers the index format from the element type. The offset is measured in bytes.
        template <IndexElement T>
        bool bindIndexBuffer(IndexBuffer<T> buffer, size_t offset = 0) noexcept
        {
            return bindIndexBuffer(buffer.handle, detail::IndexTraits<T>::kFormat, offset);
        }

        /// Binds a raw index buffer with an explicit format and byte offset.
        bool bindIndexBuffer(BufferHandle buffer, EIndexFormat format, size_t offset = 0) noexcept
        {
            if (!*this || !buffer.isValid())
            {
                return false;
            }

            m_frame.m_renderer.bindIndexBuffer(m_frame, buffer, format, offset);
            return true;
        }

        /// Draws @p count indices per instance using the current bindings.
        /// @pre Bind a pipeline and an index buffer in this pass. Both @p count and @p instances must be nonzero.
        bool drawIndexed(uint32_t count, uint32_t instances = 1) noexcept
        {
            if (!*this || !m_frame.m_renderer.m_pipeline.isValid() || !m_frame.m_renderer.m_has_indices || !count ||
                !instances)
            {
                return false;
            }

            m_frame.m_renderer.drawIndexed(m_frame, count, instances);
            return true;
        }

        /// Binds the vertex buffer at slot 0 and draws all indices in @p mesh.
        /// @pre Bind a compatible graphics pipeline first.
        template <BufferElement V, IndexElement I>
        bool draw(const IndexedMesh<V, I>& mesh, uint32_t instances = 1) noexcept
        {
            if (!*this || !m_frame.m_renderer.m_pipeline.isValid() || !mesh.indices.isValid() || !mesh.indices.count ||
                !instances)
            {
                return false;
            }

            if (!bindVertexBuffer(mesh.vertices))
            {
                return false;
            }

            if (!bindIndexBuffer(mesh.indices))
            {
                return false;
            }
            return drawIndexed(mesh.indices.count, instances);
        }

    private:
        friend class Frame;
        explicit RenderPassRecording(Frame frame) noexcept : m_frame(frame), m_serial(frame.m_renderer.m_pass_serial) {}
        ~RenderPassRecording()
        {
            if (*this)
            {
                m_frame.m_renderer.endRenderPass(m_frame);
            }
        }

        Frame m_frame;
        uint64_t m_serial;
    };

    inline Frame Renderer::beginFrame() noexcept
    {
        if (!isValid() || m_recording.isValid())
        {
            return Frame(*this, {});
        }

        m_recording = m_api->begin_frame(m_renderer);
        return Frame(*this, m_recording);
    }

    template <typename Draw>
    bool Frame::renderPass(const KeraRenderPassDesc& desc, Draw&& draw) const
    {
        if (!isValid() || m_renderer.m_in_attachments || m_renderer.m_in_pass)
        {
            return false;
        }

        m_renderer.beginRenderPass(m_handle, desc);
        RenderPassRecording pass(*this);
        static_cast<Draw&&>(draw)(pass);
        return true;
    }

    template <typename Draw>
    bool Frame::renderPass(RenderTargetHandle target, const KeraRenderPassDesc& desc, Draw&& draw) const
    {
        if (!isValid() || m_renderer.m_in_attachments || m_renderer.m_in_pass || !target.isValid())
        {
            return false;
        }

        m_renderer.beginRenderPass(m_handle, target, desc);
        RenderPassRecording pass(*this);
        static_cast<Draw&&>(draw)(pass);
        return true;
    }

    /// Writes descriptors immediately. The first failure stops the chain without undoing earlier writes.
    class DescriptorSetWriter
    {
    public:
        DescriptorSetWriter(Renderer& renderer, KeraDescriptorSetHandle set) noexcept
            : m_renderer(&renderer), m_set(set)
        {
        }

        DescriptorSetWriter(Renderer& renderer, KeraDescriptorSetHandle set, KeraFrameHandle frame) noexcept
            : m_renderer(&renderer), m_set(set), m_frame(frame), m_use_frame(true)
        {
        }

        /// Binds a raw buffer using a byte offset and range, regardless of the frame.
        DescriptorSetWriter& uniform(const char* name, KeraBufferHandle buffer, size_t offset = 0,
                                     size_t range = 0) noexcept
        {
            return write(name, &KeraRendererApiV1::update_descriptor_buffer,
                         "Uniform write failed: check binding name, buffer usage, offset and range.", buffer, offset,
                         range);
        }

        /// Binds the slot used by the frame upload, or offset zero if no frame was supplied.
        template <BufferElement T>
        DescriptorSetWriter& uniform(const char* name, UniformBuffer<T> buffer) noexcept
        {
            if (!m_use_frame)
            {
                return uniform<T>(name, buffer.handle, 0);
            }

            if (!ready(name))
            {
                return *this;
            }

            const auto* api = m_renderer->api();
            if (!m_frame.isValid() || !buffer.isValid() || !api->get_uniform_ring_buffer_slot)
            {
                return fail(name, "Frame binding requires a valid frame, uniform ring buffer and ring API.");
            }
            // Bind the same slot used by this frame's upload.
            return uniformSlot(name, buffer, m_renderer->getUniformRingBufferSlot(buffer.handle, m_frame));
        }

        /// Binds a specific ring slot when preparing descriptor sets before rendering.
        template <BufferElement T>
        DescriptorSetWriter& uniformSlot(const char* name, UniformBuffer<T> buffer, uint32_t slot) noexcept
        {
            return uniformSlot<T>(name, buffer.handle, slot);
        }

        /// Binds a raw ring buffer at the requested slot using T as the uniform layout.
        template <BufferElement T>
        DescriptorSetWriter& uniformSlot(const char* name, KeraBufferHandle buffer, uint32_t slot) noexcept
        {
            if (!ready(name))
            {
                return *this;
            }

            const auto* api = m_renderer->api();
            if (!buffer.isValid() || !api->get_uniform_ring_buffer_info || !api->get_uniform_ring_buffer_slot_offset)
            {
                return fail(name, "Slot binding requires a valid uniform ring buffer and ring API.");
            }

            const auto info = m_renderer->getUniformRingBufferInfo(buffer);
            if (slot >= info.slot_count || info.element_size != sizeof(T) || info.slot_stride < sizeof(T))
            {
                return fail(name, "Invalid uniform ring slot or element size; check the frame and buffer type.");
            }

            // The stride includes alignment padding; the binding covers only sizeof(T).
            const auto offset = m_renderer->getUniformRingBufferSlotOffset(buffer, slot);
            if (slot > SIZE_MAX / info.slot_stride || offset != slot * info.slot_stride)
            {
                return fail(name, "Uniform ring offset does not match the slot stride.");
            }
            return uniform<T>(name, buffer, offset);
        }

        /// Binds a typed buffer at an explicit byte offset, overriding frame selection.
        template <BufferElement T>
        DescriptorSetWriter& uniform(const char* name, UniformBuffer<T> buffer, size_t offset) noexcept
        {
            return uniform<T>(name, buffer.handle, offset);
        }

        /// Binds sizeof(UniformT) bytes and checks the layout when validation is available.
        template <typename UniformT>
        DescriptorSetWriter& uniform(const char* name, KeraBufferHandle buffer, size_t offset = 0) noexcept
        {
            if (!ready(name))
            {
                return *this;
            }

            const auto* api = m_renderer->api();
            if (KERA_RENDERER_API_HAS_MEMBER(api, validate_descriptor_uniform_layout))
            {
                m_report = m_renderer->checkLayout<UniformT>(m_set, stringView(name));
                if (!*this)
                {
                    return *this;
                }
            }
            return uniform(name, buffer, offset, sizeof(UniformT));
        }

        /// Binds a texture by its reflected shader name.
        DescriptorSetWriter& sampledImage(const char* name, KeraTextureHandle texture) noexcept
        {
            return write(name, &KeraRendererApiV1::update_descriptor_texture,
                         "Sampled image write failed: check binding name, descriptor type and texture usage.", texture);
        }

        /// Binds a sampler by its reflected shader name.
        DescriptorSetWriter& sampler(const char* name, KeraSamplerHandle sampler) noexcept
        {
            return write(name, &KeraRendererApiV1::update_descriptor_sampler,
                         "Sampler write failed: check binding name, descriptor type and sampler handle.", sampler);
        }

        /// Returns a borrowed report. Keep the writer and binding names alive and read it before the next validation.
        KeraRendererValidationReport validationReport() const noexcept
        {
            return m_issue.message.data ? KeraRendererValidationReport{&m_issue, 1} : m_report;
        }

        /// Returns true if no write or layout check has failed.
        explicit operator bool() const noexcept
        {
            return !m_issue.message.data && !m_report.issue_count;
        }

    private:
        DescriptorSetWriter& fail(const char* name, const char* message) noexcept
        {
            m_issue = {stringView(message), stringView(name), UINT32_MAX, UINT32_MAX};
            return *this;
        }

        // Skip later writes so the first failure stays visible.
        bool ready(const char* name) noexcept
        {
            if (!*this)
            {
                return false;
            }

            if (!m_renderer->isValid())
            {
                fail(name, "Descriptor update requires a valid renderer.");
            }
            else if (!name || !*name)
            {
                fail(name, "Provide a non-empty reflected descriptor name.");
            }
            return static_cast<bool>(*this);
        }

        template <typename Fn, typename... Args>
        DescriptorSetWriter& write(const char* name, Fn KeraRendererApiV1::* member, const char* message,
                                   Args... args) noexcept
        {
            if (!ready(name))
            {
                return *this;
            }

            auto fn = m_renderer->api()->*member;
            if (!fn)
            {
                return fail(name, "Descriptor update function unavailable in this renderer.");
            }

            if (!fn(m_renderer->native(), m_set, stringView(name), args...))
            {
                return fail(name, message);
            }
            return *this;
        }

        Renderer* m_renderer;
        KeraDescriptorSetHandle m_set;
        KeraFrameHandle m_frame{};
        bool m_use_frame = false;
        KeraRendererValidationIssue m_issue{};
        KeraRendererValidationReport m_report{};
    };

    inline DescriptorSetWriter Renderer::updateDescriptors(KeraDescriptorSetHandle set, KeraFrameHandle frame) noexcept
    {
        return DescriptorSetWriter(*this, set, frame);
    }

    inline DescriptorSetWriter Renderer::updateDescriptors(KeraDescriptorSetHandle set) noexcept
    {
        return DescriptorSetWriter(*this, set);
    }
}  // namespace kera
#endif
