// A curve through points: its values, and adding, moving and removing points.
#include <curve_editor/Curve.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <random>

using namespace crv;
using Catch::Approx;

TEST_CASE ("values between the points, by shape")
{
    Curve c { { { 0.2, 0.0 }, { 0.6, 1.0 }, { 1.0, 0.5 } } };
    CHECK (c.at (0.0) == Approx (0.0));
    CHECK (c.at (0.4) == Approx (0.5));
    CHECK (c.at (0.6) == Approx (1.0));
    CHECK (c.at (0.8) == Approx (0.75));
    CHECK (c.at (2.0) == Approx (0.5));
    c.shape = Shape::exponential;
    CHECK (c.at (0.4) == Approx (0.125));
    c.shape = Shape::logarithmic;
    CHECK (c.at (0.4) == Approx (0.875));
    c.shape = Shape::sCurve;
    CHECK (c.at (0.3) == Approx (0.15625));
    CHECK (Curve { {} }.at (0.5) == Approx (0.0));
}

TEST_CASE ("put adds a point, or takes the one that is there")
{
    Curve c;
    CHECK (c.put ({ 0.5, 0.9 }) == 1);
    CHECK (c.points.size() == 3);
    CHECK (c.put ({ 0.5, 0.1 }) == 1);
    CHECK (c.points[1] == Point { 0.5, 0.1 });
    CHECK (c.put ({ 0.0, 0.3 }) == 0);
    CHECK (c.put ({ 1.0, 0.4 }) == 2);
    CHECK (c.points.size() == 3);
    CHECK (c.put ({ 7.0, 7.0 }) == 2);
    CHECK (c.points.back() == Point { 1.0, 1.0 });
}

TEST_CASE ("the ends keep their x, the others their neighbours")
{
    Curve c { { { 0, 0 }, { 0.5, 0.5 }, { 1, 1 } } };
    c.move (0, { 0.3, 0.7 });
    CHECK (c.points[0] == Point { 0, 0.7 });
    c.move (1, { 0.8, 2.0 });
    CHECK (c.points[1] == Point { 0.8, 1.0 });
    c.move (1, { 1.0, 0.2 });
    CHECK (c.points[1] == Point { 0.8, 0.2 });
    c.move (9, { 0, 0 });
    CHECK_FALSE (c.remove (0));
    CHECK_FALSE (c.remove (2));
    CHECK (c.remove (1));
    CHECK (c.points.size() == 2);
}

TEST_CASE ("whatever is done, the points stay sorted, in range and few enough")
{
    std::mt19937 random (5);
    std::uniform_real_distribution<double> any (-0.2, 1.2);
    Curve c;
    for (int i = 0; i < 20000; ++i)
    {
        const int n = (int) c.points.size();
        switch (random() % 8)
        {
            case 0: c.remove ((int) (random() % 600)); break;
            case 1: c.move ((int) (random() % (unsigned) n), { any (random), any (random) }); break;
            default: c.put ({ any (random), any (random) });
        }
        bool good = c.points.size() >= 2 && c.points.size() <= Curve::maxPoints && c.points.front().x == 0 && c.points.back().x == 1;
        for (std::size_t k = 0; k < c.points.size(); ++k) good = good && c.points[k].y >= 0 && c.points[k].y <= 1 && (k == 0 || c.points[k].x > c.points[k - 1].x);
        if (! good) { FAIL ("step " << i); }
    }
    CHECK (c.points.size() > 400);
}
