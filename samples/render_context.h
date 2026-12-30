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

        void markFailed()
        {
            m_failed = true;
        }

        bool hasRenderedBackbuffer() const
        {
            return m_rendered_backbuffer && !m_failed;
        }

        /// Records the single backbuffer pass for this frame.
        /// The context renders the UI overlay after @p draw returns and before the pass ends.
        /// Returns false if the frame cannot record the pass.
        bool recordBackbuffer(const ClearColorValue& clear_color,
                              const std::function<void(RenderPassRecording&)>& draw);

        /// Records an offscreen pass without drawing the UI overlay.
        /// Returns false if the pass cannot be recorded or @p draw reports failure.
        bool recordTexture(RenderTargetHandle target, const ClearColorValue& clear_color,
                           const std::function<bool(RenderPassRecording&)>& draw);

    private:
        Renderer& m_renderer;
        Frame m_frame;
        bool m_failed = false;
        bool m_rendered_backbuffer = false;
    };

}  // namespace kera
