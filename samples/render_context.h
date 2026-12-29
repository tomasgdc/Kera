// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/api.h"

#include <functional>

namespace kera
{

    class RenderContext
    {
    public:
        RenderContext(Renderer& renderer, Frame frame);

        Renderer& renderer() const
        {
            return m_renderer;
        }
        FrameHandle frame() const
        {
            return m_frame;
        }
        bool hasRenderedBackbuffer() const
        {
            return m_rendered_backbuffer;
        }

        /// Records the single backbuffer pass for this frame.
        /// If @p draw leaves the pass open, the context renders the UI overlay before ending the pass.
        void recordBackbuffer(const ClearColorValue& clear_color,
                              const std::function<void(RenderPassRecording&)>& draw);
        void renderToBackbuffer(const ClearColorValue& clear_color, const std::function<void(FrameHandle)>& draw);
        void renderToTexture(RenderTargetHandle target, const ClearColorValue& clear_color,
                             const std::function<void(FrameHandle)>& draw);

    private:
        Renderer& m_renderer;
        Frame m_frame;
        bool m_rendered_backbuffer = false;
    };

}  // namespace kera
