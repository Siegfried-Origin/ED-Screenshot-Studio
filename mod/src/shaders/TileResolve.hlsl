// Normalizes a band of rows of the accumulation buffer (see TileAccumulate.hlsl)
// into an RGB + depth image, read back by the CPU band by band.

Texture2DArray<float> accumulation : register(t0);

RWTexture2D<float4> band : register(u0); // RGB, depth in alpha

cbuffer ResolveParams : register(b0)
{
    uint2 outputSize;
    uint bandStart;  // First row of the band in the output image
    uint bandHeight;
};


[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    const uint y = bandStart + id.y;

    if (id.x >= outputSize.x || id.y >= bandHeight || y >= outputSize.y) {
        return;
    }

    const float weight = accumulation[uint3(id.x, y, 3)];
    const float scale = weight > 0.0f ? 1.0f / weight : 0.0f;

    band[id.xy] = scale * float4(
        accumulation[uint3(id.x, y, 0)],
        accumulation[uint3(id.x, y, 1)],
        accumulation[uint3(id.x, y, 2)],
        accumulation[uint3(id.x, y, 4)]);
}
