#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

/** Only the standard library in this file. */
namespace crv
{

struct Point
{
    double x = 0, y = 0;                                // both 0..1
    bool operator== (const Point&) const = default;
};

enum class Shape { linear, exponential, logarithmic, sCurve };

/** A line through points, for automation, shapers and the like. The points are sorted, and no two have the same x. */
struct Curve
{
    std::vector<Point> points { { 0, 0 }, { 1, 1 } };
    Shape shape = Shape::linear;                        // between every two points

    static constexpr std::size_t maxPoints = 512;
    bool operator== (const Curve&) const = default;

    /** Before the first point and after the last: their values. */
    double at (double x) const
    {
        if (points.empty()) return 0;
        if (x <= points.front().x) return points.front().y;
        if (x >= points.back().x) return points.back().y;
        const auto right = std::lower_bound (points.begin() + 1, points.end(), x, [] (Point p, double v) { return p.x < v; });
        const auto left = right - 1;
        double u = (x - left->x) / (right->x - left->x);
        switch (shape)
        {
            case Shape::linear: break;
            case Shape::exponential: u = u * u * u; break;
            case Shape::logarithmic: u = 1 - (1 - u) * (1 - u) * (1 - u); break;
            case Shape::sCurve: u = u * u * (3 - 2 * u); break;
        }
        return left->y + (right->y - left->y) * u;
    }

    /** A new point, or the one that is there already (also the last one, beyond it), now with this y. Returns its number, or -1
        if there are too many. */
    int put (Point p)
    {
        p = { std::clamp (p.x, 0.0, 1.0), std::clamp (p.y, 0.0, 1.0) };
        auto it = std::lower_bound (points.begin(), points.end(), p.x, [] (Point a, double v) { return a.x < v; });
        const bool ends = ! points.empty() && (it == points.begin() || it == points.end());
        if (it == points.end() && ends) --it;
        if (! ends && (it == points.end() || it->x > p.x))
        {
            if (points.size() >= maxPoints) return -1;
            it = points.insert (it, p);
        }
        it->y = p.y;
        return (int) (it - points.begin());
    }

    /** The first and the last stay at their x, and the others between their neighbours. */
    void move (int index, Point p)
    {
        if (! has (index)) return;
        const auto i = (std::size_t) index;
        points[i].y = std::clamp (p.y, 0.0, 1.0);
        if (i > 0 && i + 1 < points.size() && p.x > points[i - 1].x && p.x < points[i + 1].x) points[i].x = p.x;
    }

    /** Not the first or the last. */
    bool remove (int index)
    {
        if (index <= 0 || index + 1 >= (int) points.size()) return false;
        points.erase (points.begin() + index);
        return true;
    }

private:
    bool has (int i) const { return i >= 0 && i < (int) points.size(); }
};

} // namespace crv
