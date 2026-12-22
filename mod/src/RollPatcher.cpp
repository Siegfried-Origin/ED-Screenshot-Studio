#include "RollPatcher.h"

#include <algorithm>
#include <cmath>


namespace
{
    // Relative tolerance on the projection scales and the unit vectors
    constexpr float SCALE_TOLERANCE = 2e-3f;

    // Cosine between a rotation's forward vector and the camera's
    constexpr float FORWARD_MATCH = 0.999f;


    // Element 'j' of vector 'k' of a 4x4 block: vectors x, y, z, w
    struct Block
    {
        float* m;
        bool columns;

        float& at(int k, int j) const { return columns ? m[4 * j + k] : m[4 * k + j]; }

        float dot(int a, int b) const
        {
            return at(a, 0) * at(b, 0) + at(a, 1) * at(b, 1) + at(a, 2) * at(b, 2);
        }
    };


    bool isClose(float value, float expected)
    {
        return std::fabs(value - expected) <= SCALE_TOLERANCE * expected;
    }


    bool isViewProj(const Block& b, float scaleX, float scaleY)
    {
        if (!isClose(std::sqrt(b.dot(3, 3)), 1.0f)) {
            return false;
        }

        const float ox = b.dot(0, 3);
        const float oy = b.dot(1, 3);
        const float sx = std::sqrt(std::max(0.0f, b.dot(0, 0) - ox * ox));
        const float sy = std::sqrt(std::max(0.0f, b.dot(1, 1) - oy * oy));

        // Right and up are orthogonal
        const float xy = b.dot(0, 1) - ox * oy;

        return isClose(sx, scaleX) && isClose(sy, scaleY) && std::fabs(xy) <= SCALE_TOLERANCE * sx * sy;
    }


    bool isInverseViewProj(const Block& b, float scaleX, float scaleY)
    {
        const float lx = std::sqrt(b.dot(0, 0));
        const float ly = std::sqrt(b.dot(1, 1));

        if (!isClose(lx, 1.0f / scaleX) || !isClose(ly, 1.0f / scaleY) ||
            std::fabs(b.dot(0, 1)) > SCALE_TOLERANCE * lx * ly) {
            return false;
        }

        // w = forward + a * right + b * up (off-center terms)
        const float a = b.dot(3, 0) / (lx * lx);
        const float c = b.dot(3, 1) / (ly * ly);
        const float forward2 = b.dot(3, 3) - a * a * lx * lx - c * c * ly * ly;

        return isClose(std::sqrt(std::max(0.0f, forward2)), 1.0f);
    }


    void rollViewProj(const Block& b, float c, float s)
    {
        const float ox = b.dot(0, 3);
        const float oy = b.dot(1, 3);
        const float sx = std::sqrt(std::max(0.0f, b.dot(0, 0) - ox * ox));
        const float sy = std::sqrt(std::max(0.0f, b.dot(1, 1) - oy * oy));

        // View space x and y of each element, rotated, projected again.
        // Element 3 holds the translation.
        for (int j = 0; j < 4; j++) {
            const float w = b.at(3, j);
            const float x = (b.at(0, j) - ox * w) / sx;
            const float y = (b.at(1, j) - oy * w) / sy;

            b.at(0, j) = sx * (c * x - s * y) + ox * w;
            b.at(1, j) = sy * (s * x + c * y) + oy * w;
        }
    }


    void rollInverseViewProj(const Block& b, float c, float s)
    {
        // x = right / scaleX, y = up / scaleY, w = forward + a * right + b * up
        const float sx = 1.0f / std::sqrt(b.dot(0, 0));
        const float sy = 1.0f / std::sqrt(b.dot(1, 1));
        const float a = b.dot(3, 0) * sx;
        const float d = b.dot(3, 1) * sy;

        for (int j = 0; j < 4; j++) {
            const float right = b.at(0, j) * sx;
            const float up = b.at(1, j) * sy;
            const float rolledRight = c * right - s * up;
            const float rolledUp = s * right + c * up;

            b.at(0, j) = rolledRight / sx;
            b.at(1, j) = rolledUp / sy;
            b.at(3, j) += a * (rolledRight - right) + d * (rolledUp - up);
        }
    }
}


std::vector<RollPatcher::Match> RollPatcher::find(const float* regs, uint32_t count, float scaleX, float scaleY)
{
    std::vector<Match> matches;

    for (uint32_t first = 0; first + 4 <= count;) {
        bool found = false;

        for (int columns = 0; columns < 2 && !found; columns++) {
            const Block block = { const_cast<float*>(regs) + 4 * first, columns != 0 };

            if (isViewProj(block, scaleX, scaleY)) {
                matches.push_back({ first, columns != 0, Kind::ViewProj });
                found = true;
            }
            else if (isInverseViewProj(block, scaleX, scaleY)) {
                matches.push_back({ first, columns != 0, Kind::InverseViewProj });
                found = true;
            }
        }

        // Blocks do not overlap
        first += found ? 4 : 1;
    }

    return matches;
}


void RollPatcher::roll(float* regs, const Match& match, float c, float s)
{
    const Block block = { regs + 4 * match.reg, match.columns };

    if (match.kind == Kind::ViewProj) {
        rollViewProj(block, c, s);
    }
    else {
        rollInverseViewProj(block, c, s);
    }
}


bool RollPatcher::rollRotation(float* m, bool columns, const float forward[3], float c, float s)
{
    const Block block = { m, columns };
    const float f = block.at(2, 0) * forward[0] + block.at(2, 1) * forward[1] + block.at(2, 2) * forward[2];

    if (f < FORWARD_MATCH) {
        return false;
    }

    for (int j = 0; j < 3; j++) {
        const float right = block.at(0, j);
        const float up = block.at(1, j);

        block.at(0, j) = c * right - s * up;
        block.at(1, j) = s * right + c * up;
    }

    return true;
}
