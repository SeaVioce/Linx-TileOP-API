#include <common/pto_tileop.hpp>

using namespace pto;

namespace {
alignas(64) int32_t values[4][256] = {
    {1, 100}, {2, 100}, {3, 100}, {4, 100}};
alignas(64) int32_t indices[256] = {0, 16};
}

extern "C" {
alignas(64) int32_t observed[2][256] = {};
}

extern "C" int main() {
  using V = VecTileM32<int32_t, 32, 8>;
  using G = global_tensor<int32_t, RowMajor<32, 8>>;
  G source(values[get_thread_idx()]), index_gm(indices);
  G destination(observed[0]), inverted(observed[1]);
  V value, index;
  TLOAD_CUBE(value, source);
  TLOAD_CUBE(index, index_gm);
  auto active = predicate::compare_scalar<CmpMode::LT>(index, 16);
  TSTORE_ATOMIC_ADD<15, false>(destination, value, active);
  TSTORE_ATOMIC_ADD<15, true>(inverted, value, active);
  return 0;
}
