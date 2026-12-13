#include <metal_stdlib>
using namespace metal;

struct InputVertex {
    float2 position;
    float2 uv;
    float4 color;
};

struct Fragment {
    float4 position [[position]];
    float2 uv;
    float4 color;
};

vertex Fragment material_vertex(uint i [[vertex_id]], constant InputVertex *v [[buffer(0)]])
{
    return {float4(v[i].position, 0, 1), v[i].uv, v[i].color};
}

fragment float4 material_fragment(Fragment in [[stage_in]], texture2d<float> page [[texture(0)]],
                                  constant uint &mode [[buffer(0)]])
{
    constexpr sampler filter(coord::normalized, address::repeat, filter::linear);
    float4 texel = page.sample(filter, in.uv);
    if (mode != 0 && round(texel.a * 255.0f) != 0.0f) {
        discard_fragment();
    }
    return mode == 7 ? float4(in.color.rgb, 1) : float4(texel.rgb, 1);
}

fragment float4 material_flat_fragment(Fragment in [[stage_in]])
{
    return float4(in.color.rgb * in.color.a, in.color.a);
}

vertex float4 composite_vertex(uint i [[vertex_id]])
{
    const float2 positions[] = {{-1, -1}, {3, -1}, {-1, 3}};
    return float4(positions[i], 0, 1);
}

fragment float4 composite_fragment(float4 position [[position]], texture2d<float> resolved [[texture(0)]])
{
    return resolved.read(uint2(position.xy));
}
