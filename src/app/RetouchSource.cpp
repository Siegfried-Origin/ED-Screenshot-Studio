#include <app/RetouchSource.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>


namespace {

constexpr float Pi = 3.14159265358979f;

// Points compared along a stroke: their spacing relative to its radius, and
// their largest number.
constexpr float PointSpacing = 0.75f;
constexpr size_t MaxPoints = 32;

// Directions and distances tried around the stroke, relative to its radius.
constexpr int DirectionCount = 24;
constexpr float Distances[] = { 2.2f, 2.7f, 3.4f, 4.4f, 6.0f, 8.5f, 12.0f };

// Pixels compared around each point: on a circle around it, and on a grid
// inside. The grid holds every pixel of the small spots, whose sources must
// not have a single star.
constexpr int RingSampleCount = 24;
constexpr int GridSize = 24;
constexpr int GridSizeLongStroke = 8;

// Weight of the color differences when they will be matched.
constexpr float HealColorWeight = 0.25f;

// Weight of the pixel which stands out the most in the source.
constexpr float LargestWeight = 0.1f;

// Weight of the details of the source: a smooth one is less visible than one
// with a texture which does not belong there.
constexpr float DetailWeight = 0.5f;

// Prefers the closest of two similar sources.
constexpr float DistanceWeight = 1e-3f;


float squaredLength(const glm::vec3& v) { return glm::dot(v, v); }


glm::vec3 average(const std::vector<glm::vec3>& colors)
{
    glm::vec3 sum(0.0f);

    for (const glm::vec3& color : colors) {
        sum += color;
    }

    return sum / (float)std::max(colors.size(), (size_t)1);
}


// Squared differences between colors and their average.
struct Deviation
{
    float variance = 0.0f;
    float largest = 0.0f;
};


Deviation deviationFrom(const glm::vec3& average, const std::vector<glm::vec3>& colors)
{
    Deviation result;

    for (const glm::vec3& color : colors) {
        const float deviation = squaredLength(color - average);

        result.variance += deviation / (float)colors.size();
        result.largest = std::max(result.largest, deviation);
    }

    return result;
}


bool isInside(const glm::ivec2& pixel, const glm::ivec2& size)
{
    return pixel.x >= 0 && pixel.y >= 0 && pixel.x < size.x && pixel.y < size.y;
}


float distanceToStroke(const glm::vec2& position, const std::vector<glm::vec2>& points)
{
    float distance = FLT_MAX;

    for (size_t i = 0; i < points.size(); ++i) {
        const glm::vec2 from = points[(i > 0) ? i - 1 : 0];
        const glm::vec2 line = points[i] - from;
        const float t = std::clamp(glm::dot(position - from, line) / std::max(glm::dot(line, line), 1e-6f), 0.0f, 1.0f);

        distance = std::min(distance, glm::distance(position, from + t * line));
    }

    return distance;
}


// Points in pixels, at the same distance from each other along the stroke. Its
// own ones are far from each other where the mouse was fast.
std::vector<glm::vec2> resampledPoints(const BrushStroke& stroke, const glm::vec2& imageSize, float radius)
{
    float length = 0.0f;

    for (size_t i = 1; i < stroke.points.size(); ++i) {
        length += glm::distance(stroke.points[i - 1] * imageSize, stroke.points[i] * imageSize);
    }

    const float spacing = std::max(PointSpacing * radius, length / (float)(MaxPoints - 1));

    std::vector<glm::vec2> points = { stroke.points[0] * imageSize };
    float next = spacing;

    for (size_t i = 1; i < stroke.points.size(); ++i) {
        const glm::vec2 from = stroke.points[i - 1] * imageSize;
        const glm::vec2 to = stroke.points[i] * imageSize;
        const float lineLength = glm::distance(from, to);

        for (; next <= lineLength; next += spacing) {
            points.push_back(glm::mix(from, to, next / lineLength));
        }

        next -= lineLength;
    }

    return points;
}

} // namespace


glm::vec2 findRetouchSource(const Document& document, const BrushStroke& stroke, bool heal)
{
    const glm::ivec2 size((int)document.width(), (int)document.height());
    const glm::vec2 imageSize(size);

    if (stroke.points.empty()) {
        return glm::vec2(0.0f);
    }

    const float radius = std::max(stroke.radius * imageSize.y, 1.0f);
    const std::vector<glm::vec2> points = resampledPoints(stroke, imageSize, radius);

    // Pixels around the stroke, with their color, and inside of it.
    std::vector<glm::ivec2> ring;
    std::vector<glm::vec3> ringColors;
    std::vector<glm::ivec2> inside;

    const int gridSize = (points.size() == 1) ? GridSize : GridSizeLongStroke;
    const float gridStep = std::max(2.0f * radius / (float)gridSize, 1.0f);

    for (const glm::vec2& point : points) {
        for (int i = 0; i < RingSampleCount; ++i) {
            const float angle = 2.0f * Pi * (float)i / (float)RingSampleCount;
            const glm::vec2 position = point + (1.1f * radius + 1.5f) * glm::vec2(std::cos(angle), std::sin(angle));
            const glm::ivec2 pixel(glm::floor(position));

            if (isInside(pixel, size) && distanceToStroke(position, points) > radius) {
                ring.push_back(pixel);
                ringColors.push_back(document.encodedColorAt(pixel.x, pixel.y));
            }
        }

        for (float y = -radius; y <= radius; y += gridStep) {
            for (float x = -radius; x <= radius; x += gridStep) {
                const glm::ivec2 pixel(glm::floor(point + glm::vec2(x, y)));

                if (x * x + y * y <= radius * radius && isInside(pixel, size)) {
                    inside.push_back(pixel);
                }
            }
        }
    }

    const glm::vec3 ringAverage = average(ringColors);
    const Deviation ringDeviation = deviationFrom(ringAverage, ringColors);

    // Toward the center of the image when nothing fits.
    const glm::vec2 fallback((points[0].x < 0.5f * imageSize.x) ? Distances[0] * radius : -Distances[0] * radius, 0.0f);

    glm::ivec2 bestOffset(glm::round(fallback));
    float bestCost = FLT_MAX;

    std::vector<glm::vec3> copiedRing;
    std::vector<glm::vec3> copiedInside;

    auto tryOffset = [&](const glm::ivec2& offset, float distance) {
        // The copy must not show the stroke.
        for (const glm::vec2& point : points) {
            if (distanceToStroke(point + glm::vec2(offset), points) < 2.0f * radius) {
                return;
            }
        }

        copiedRing.clear();
        copiedInside.clear();

        for (const glm::ivec2& pixel : ring) {
            const glm::ivec2 copied = pixel + offset;

            if (!isInside(copied, size)) {
                return;
            }

            copiedRing.push_back(document.encodedColorAt(copied.x, copied.y));
        }

        for (const glm::ivec2& pixel : inside) {
            const glm::ivec2 copied = pixel + offset;

            if (!isInside(copied, size)) {
                return;
            }

            copiedInside.push_back(document.encodedColorAt(copied.x, copied.y));
        }

        const glm::vec3 copiedAverage = average(copiedRing);
        const glm::vec3 difference = ringAverage - copiedAverage;

        // The same variations around the copy as around the stroke
        float cost = (heal ? HealColorWeight : 1.0f) * squaredLength(difference) + DistanceWeight * distance;

        for (size_t i = 0; i < copiedRing.size(); ++i) {
            cost += squaredLength(ringColors[i] - copiedRing[i] - difference) / (float)copiedRing.size();
        }

        // Nothing inside which stands out more than what is around the stroke
        const Deviation insideDeviation = deviationFrom(copiedAverage, copiedInside);

        cost += DetailWeight * insideDeviation.variance;
        cost += std::max(insideDeviation.variance - ringDeviation.variance, 0.0f);
        cost += LargestWeight * std::max(insideDeviation.largest - ringDeviation.largest, 0.0f);

        if (cost < bestCost) {
            bestCost = cost;
            bestOffset = offset;
        }
    };

    for (const float distance : Distances) {
        for (int i = 0; i < DirectionCount; ++i) {
            const float angle = 2.0f * Pi * (float)i / (float)DirectionCount;

            tryOffset(glm::ivec2(glm::round(distance * radius * glm::vec2(std::cos(angle), std::sin(angle)))), distance);
        }
    }

    return glm::vec2(bestOffset) / imageSize;
}
