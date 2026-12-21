#pragma once

#include <cstddef>
#include <vector>


// Tone curve of an image, from [0, 1] to [0, 1]: monotone cubic interpolation
// between control points, flat before the first one and after the last one.
class ToneCurve
{
public:
    struct Point
    {
        float x = 0.0f;
        float y = 0.0f;

        bool operator==(const Point& other) const { return x == other.x && y == other.y; }
    };

    // Identity
    ToneCurve() = default;

    // The points must be valid, see isValid().
    explicit ToneCurve(const std::vector<Point>& points) : _points(points) {}

    // True for 2 to MaxPoints points in [0, 1], in increasing order of x and
    // at least MinDistance apart.
    static bool isValid(const std::vector<Point>& points);

    const std::vector<Point>& points() const { return _points; }

    // Adds a point on the curve. Returns its index, or -1 when it is too close
    // to another point, or when there are too many of them.
    int addPoint(float x);

    // Removes a point, unless it is one of the last two.
    void removePoint(size_t index);

    // Moves a point, without going past its neighbors.
    void movePoint(size_t index, float x, float y);

    // Values of the curve at count positions uniformly spread over [0, 1].
    std::vector<float> sample(size_t count) const;

    bool isIdentity() const { return *this == ToneCurve(); }

    bool operator==(const ToneCurve& other) const { return _points == other._points; }
    bool operator!=(const ToneCurve& other) const { return !(*this == other); }

    static constexpr size_t MaxPoints = 16;
    static constexpr float MinDistance = 0.01f;

private:
    std::vector<Point> _points = { { 0.0f, 0.0f }, { 1.0f, 1.0f } };
};
