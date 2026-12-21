#version 450 core

layout(location = 0) out float o_maxCoc;

#include "bindings/dof/dof_tiles.h"


// Largest CoC radius (processing resolution pixels) of each tile of
// tileSize x tileSize pixels. The gather pass dilates it to the neighboring
// tiles to know how far a sample may spread to its pixel.
void main()
{
    const int tileSize = int(_dof.params.tileSize);
    const ivec2 size = textureSize(i_image, 0);
    const ivec2 origin = ivec2(gl_FragCoord.xy) * tileSize;
    const ivec2 end = min(origin + tileSize, size);

    float maxCoc = 0.f;

    for (int y = origin.y; y < end.y; y++) {
        for (int x = origin.x; x < end.x; x++) {
            maxCoc = max(maxCoc, abs(texelFetch(i_image, ivec2(x, y), 0).a));
        }
    }

    o_maxCoc = maxCoc;
}
