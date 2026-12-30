// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

struct Uniforms
{
    float4 colors[8];
};

[[vk::binding(0, 0)]]
ConstantBuffer<Uniforms> uniforms;

[shader("vertex")]
float4 vertexMain() : SV_Position
{
    return float4(0, 0, 0, 1);
}

[shader("fragment")]
float4 fragmentMain() : SV_Target
{
    return uniforms.colors[0];
}
