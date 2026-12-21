#include <renderer/ToneCurve.h>

#include <algorithm>
#include <cmath>


bool ToneCurve::isValid(const std::vector<Point>& points)
{
    if (points.size() < 2 || points.size() > MaxPoints) {
        return false;
    }

    // Some tolerance: the points are moved up to the smallest distance.
    constexpr float minDistance = 0.9f * MinDistance;

    for (size_t i = 0; i < points.size(); ++i) {
        const bool inRange =
            points[i].x >= 0.0f && points[i].x <= 1.0f &&
            points[i].y >= 0.0f && points[i].y <= 1.0f;

        if (!inRange || (i > 0 && points[i].x < points[i - 1].x + minDistance)) {
            return false;
        }
    }

    return true;
}


int ToneCurve::addPoint(float x)
{
    if (_points.size() >= MaxPoints || x < 0.0f || x > 1.0f) {
        return -1;
    }

    for (const Point& point : _points) {
        if (std::abs(point.x - x) < MinDistance) {
            return -1;
        }
    }

    // On the curve, between two samples
    constexpr size_t N_SAMPLES = 1025;

    const std::vector<float> values = sample(N_SAMPLES);
    const float position = x * (float)(N_SAMPLES - 1);
    const size_t index = std::min((size_t)position, N_SAMPLES - 2);
    const float t = position - (float)index;

    const auto next = std::find_if(_points.begin(), _points.end(), [&](const Point& point) { return point.x > x; });
    const auto added = _points.insert(next, { x, values[index] + t * (values[index + 1] - values[index]) });

    return (int)(added - _points.begin());
}


void ToneCurve::removePoint(size_t index)
{
    if (_points.size() > 2) {
        _points.erase(_points.begin() + index);
    }
}


void ToneCurve::movePoint(size_t index, float x, float y)
{
    const float minX = (index > 0)                  ? _points[index - 1].x + MinDistance : 0.0f;
    const float maxX = (index + 1 < _points.size()) ? _points[index + 1].x - MinDistance : 1.0f;

    _points[index] = {
        std::max(std::min(x, maxX), minX),
        std::clamp(y, 0.0f, 1.0f)
    };
}


std::vector<float> ToneCurve::sample(size_t count) const
{
    const size_t n = _points.size();

    // Slopes at the points (Fritsch-Carlson): the harmonic mean of the slopes
    // on both sides, 0 for a local extremum, never makes the curve overshoot.
    std::vector<float> slopes(n - 1);
    std::vector<float> tangents(n);

    for (size_t i = 0; i + 1 < n; ++i) {
        slopes[i] = (_points[i + 1].y - _points[i].y) / (_points[i + 1].x - _points[i].x);
    }

    tangents.front() = slopes.front();
    tangents.back()  = slopes.back();

    for (size_t i = 1; i + 1 < n; ++i) {
        const float product = slopes[i - 1] * slopes[i];

        if (product > 0.0f) {
            const float before = _points[i].x - _points[i - 1].x;
            const float after  = _points[i + 1].x - _points[i].x;

            const float w0 = 2.0f * after + before;
            const float w1 = after + 2.0f * before;

            tangents[i] = (w0 + w1) * product / (w0 * slopes[i] + w1 * slopes[i - 1]);
        }
    }

    std::vector<float> values(count);
    size_t segment = 0;

    for (size_t i = 0; i < count; ++i) {
        const float x = (float)i / (float)(count - 1);

        if (x <= _points.front().x) {
            values[i] = _points.front().y;
            continue;
        }

        if (x >= _points.back().x) {
            values[i] = _points.back().y;
            continue;
        }

        while (x > _points[segment + 1].x) {
            ++segment;
        }

        // Cubic Hermite spline
        const Point& p0 = _points[segment];
        const Point& p1 = _points[segment + 1];

        const float h = p1.x - p0.x;
        const float t = (x - p0.x) / h;
        const float s = 1.0f - t;

        const float value =
            s * s * ((1.0f + 2.0f * t) * p0.y + t * h * tangents[segment]) +
            t * t * ((1.0f + 2.0f * s) * p1.y - s * h * tangents[segment + 1]);

        values[i] = std::clamp(value, 0.0f, 1.0f);
    }

    return values;
}
