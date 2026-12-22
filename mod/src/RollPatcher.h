#pragma once

#include <cstdint>
#include <vector>


// Rolls the main camera's matrices around its forward axis, in whatever
// constant buffer and frame (game world, sky, lighting...) they are stored.
//
// The matrices are recognized by the projection scales of the main camera:
// a view-projection has x and y vectors of lengths scaleX and scaleY (once
// the off-center terms are removed) and a unit w vector (camera forward);
// an inverse view-projection has x and y vectors of lengths 1 / scaleX and
// 1 / scaleY. The vectors are the columns (row-vector convention) or the rows
// (column-vector convention) of a 4x4 block.
struct RollPatcher
{
    enum class Kind
    {
        ViewProj,
        InverseViewProj
    };

    struct Match
    {
        uint32_t reg = 0;      // First of the 4 float4 registers
        bool columns = false;  // Vectors in the columns
        Kind kind = Kind::ViewProj;
    };

    // Matrices of a camera with these projection scales in 'count' float4 registers
    static std::vector<Match> find(const float* regs, uint32_t count, float scaleX, float scaleY);

    // Rolls the camera by 'angle' (cosine 'c', sine 's'): the right vector becomes
    // c * right - s * up, the up vector s * right + c * up
    static void roll(float* regs, const Match& match, float c, float s);

    // Rotation (3x3 in xyz) with the camera right, up and forward vectors in
    // its columns or rows. Returns false when the forward vector differs.
    static bool rollRotation(float* m, bool columns, const float forward[3], float c, float s);
};
