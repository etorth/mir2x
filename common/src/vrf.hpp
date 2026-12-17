#pragma once
#include <cstdint>

namespace vrf
{
    // check if grid (x1, y1) and (x2, y2) are in view range r
    //
    //     r <  0: always false
    //     r == 0: only when two grids overlap
    //     r == 1: max(|dx|, |dy|) <= 1
    //     r >= 2: dx^2 + dy^2 <= (r + 0.5)^2
    //
    // dx^2 + dy^2 is an integer, so (r + 0.5)^2 = r^2 + r + 0.25 is same as r * (r + 1)
    // the same integer check also gives exactly the r == 0 and r == 1 cases
    //
    constexpr bool inView(int x1, int y1, int x2, int y2, int r)
    {
        if(r < 0){
            return false;
        }

        const int64_t dx = static_cast<int64_t>(x1) - x2;
        const int64_t dy = static_cast<int64_t>(y1) - y2;

        return dx * dx + dy * dy <= static_cast<int64_t>(r) * (static_cast<int64_t>(r) + 1);
    }
}
