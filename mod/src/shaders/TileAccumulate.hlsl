// Adds one tile of a high resolution screenshot to the accumulation buffer.
// The tiles overlap: each one is weighted by a Hann window that fades out
// towards the edges shared with other tiles, the resolve pass divides by the
// sum of the weights.

Texture2D<float3> tileColor : register(t0);
Texture2D<float> tileDepth : register(t1);

// Slices: 0 = R, 1 = G, 2 = B (weighted), 3 = sum of weights, 4 = depth (weighted).
// Single channel float slices: read-modify-write of R32_FLOAT UAVs works on
// every D3D11 GPU, unlike multi-channel formats.
RWTexture2DArray<float> accumulation : register(u0);

cbuffer TileParams : register(b0)
{
    int2 tileOffset;   // Position of the tile in the output image, in pixels (may be negative)
    uint2 tileSize;
    uint2 outputSize;
    float2 feather;    // Width of the fade, in pixels
    uint hasDepth;
    uint3 padding;
};


// 0 on the edge, 1 from 'feather' pixels inside
float edgeWeight(float distance, float featherWidth)
{
    const float x = saturate(distance / featherWidth);
    return 0.5f - 0.5f * cos(x * 3.14159265f);
}


[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= tileSize.x || id.y >= tileSize.y) {
        return;
    }

    const int2 dst = tileOffset + int2(id.xy);

    if (dst.x < 0 || dst.y < 0 || dst.x >= (int)outputSize.x || dst.y >= (int)outputSize.y) {
        return;
    }

    // Distance to each edge of the tile. Edges outside of the output image
    // are not shared with another tile: no fade on that side.
    const float infinity = 1e9f;
    const float left   = tileOffset.x <= 0 ? infinity : (float)id.x;
    const float top    = tileOffset.y <= 0 ? infinity : (float)id.y;
    const float right  = tileOffset.x + (int)tileSize.x >= (int)outputSize.x ? infinity : (float)(tileSize.x - 1 - id.x);
    const float bottom = tileOffset.y + (int)tileSize.y >= (int)outputSize.y ? infinity : (float)(tileSize.y - 1 - id.y);

    // Small minimum: every pixel keeps a weight, even on an edge
    const float weight = max(
        edgeWeight(min(left, right), feather.x) * edgeWeight(min(top, bottom), feather.y),
        1e-4f);

    const float3 color = tileColor[id.xy];

    accumulation[uint3(dst, 0)] += weight * color.r;
    accumulation[uint3(dst, 1)] += weight * color.g;
    accumulation[uint3(dst, 2)] += weight * color.b;
    accumulation[uint3(dst, 3)] += weight;

    if (hasDepth != 0) {
        accumulation[uint3(dst, 4)] += weight * tileDepth[id.xy];
    }
}
