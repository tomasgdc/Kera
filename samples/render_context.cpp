// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "render_context.h"

#include "sample_utils.h"

namespace kera
{

    RenderContext::RenderContext(Renderer& renderer, Frame frame) : m_renderer(renderer), m_frame(frame) {}

    void RenderContext::recordBackbuffer(const ClearColorValue& clear_color,
                                         const std::function<void(RenderPassRecording&)>& draw)
    {
        if (m_rendered_backbuffer)
        {
            sampleLogWarning("RenderContext currently supports one backbuffer pass per frame.");
            return;
        }

        m_frame.renderPass({.clear_color = clear_color, .clear_depth = 1.0f},
                           [&](RenderPassRecording& pass)
                           {
                               m_rendered_backbuffer = true;
                               draw(pass);
                               if (pass)
                               {
                                   m_renderer.renderUi(m_frame);
                               }
                           });
    }

    void RenderContext::recordTexture(RenderTargetHandle target, const ClearColorValue& clear_color,
                                      const std::function<void(RenderPassRecording&)>& draw)
    {
        if (!target.isValid())
        {
            sampleLogWarning("recordTexture received an invalid render target.");
            return;
        }

        m_frame.renderPass(target, {.clear_color = clear_color, .clear_depth = 1.0f}, draw);
    }

}  // namespace kera
