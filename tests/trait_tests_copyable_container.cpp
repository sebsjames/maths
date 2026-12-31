#include <iostream>

import sm.trait_tests;
import sm.vec;

int main()
{
    int rtn = 0;

    if constexpr (sm::is_copyable_container<sm::vec<float>>::value == true) {
        std::cout << "vec<float> is a copyable container\n";
    } else {
        std::cout << "vec<float> is NOT a copyable container\n";
        --rtn;
    }

    if constexpr (sm::is_copyable_fixedsize<sm::vec<float>>::value == true) {
        std::cout << "vec<float> is a fixed size copyable container\n";
    } else {
        std::cout << "vec<float> is NOT a fixed size copyable container\n";
        --rtn;
    }

    return rtn;
}
