#pragma once
#include <cstddef>
#include <vector>

namespace skellpreset::dsp {
// Call exclusively during non-realtime prepare. On downshifts, destroy the
// old larger backing store before reserving new geometry. Same-geometry
// prepare reuses capacity; every readable sample is zeroed as before.
template<class T>
inline void prepareZeroed(std::vector<T>& storage,std::size_t count) {
    if(storage.capacity()>count)std::vector<T>().swap(storage);
    storage.assign(count,T{});
}
}
