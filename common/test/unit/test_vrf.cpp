#include <cmath>
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include "vrf.hpp"

namespace
{
    // the view range rule as specified, written case by case with floating point
    bool specInView(int x1, int y1, int x2, int y2, int r)
    {
        const int dx = std::abs(x1 - x2);
        const int dy = std::abs(y1 - y2);

        if(r < 0){
            return false;
        }
        else if(r == 0){
            return dx == 0 && dy == 0;
        }
        else if(r == 1){
            return std::max<int>(dx, dy) <= 1;
        }
        else{
            return 1.0 * dx * dx + 1.0 * dy * dy <= (r + 0.5) * (r + 0.5);
        }
    }

    int countInView(int r)
    {
        int count = 0;
        for(int x = -r - 2; x <= r + 2; ++x){
            for(int y = -r - 2; y <= r + 2; ++y){
                count += vrf::inView(0, 0, x, y, r) ? 1 : 0;
            }
        }
        return count;
    }
}

TEST_CASE("inView matches the case by case rule", "[vrf]")
{
    for(int r = -2; r <= 45; ++r){
        for(int dx = -50; dx <= 50; ++dx){
            for(int dy = -50; dy <= 50; ++dy){
                REQUIRE(vrf::inView(7, -3, 7 + dx, -3 + dy, r) == specInView(7, -3, 7 + dx, -3 + dy, r));
            }
        }
    }
}

TEST_CASE("inView shapes of small ranges", "[vrf]")
{
    CHECK(countInView(-1) == 0);
    CHECK(countInView( 0) == 1);
    CHECK(countInView( 1) == 9);  // 3x3, includes diagonal neighbors
    CHECK(countInView( 2) == 21); // 5x5 without 4 corners
}

TEST_CASE("inView range r covers range r - 1", "[vrf]")
{
    for(int r = 0; r <= 45; ++r){
        for(int dx = -50; dx <= 50; ++dx){
            for(int dy = -50; dy <= 50; ++dy){
                if(vrf::inView(0, 0, dx, dy, r - 1)){
                    REQUIRE(vrf::inView(0, 0, dx, dy, r));
                }
            }
        }
    }
}
