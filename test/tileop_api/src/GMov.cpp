#include <common/pto_tileop.hpp>

using namespace pto;

template <typename T>
using GMovTile = Tile<Location::Vec, T, 8, 16, BLayout::RowMajor>;

template <typename T>
__attribute__((noinline)) void gmov_type(uint64_t peer_tid) {
  GMovTile<T> dst;
  GMovTile<T> src;
  GMOV(dst, peer_tid, src);
}

int main() {
  gmov_type<float>(0);
  gmov_type<__bf16>(0);
  gmov_type<int32_t>(0);
  gmov_type<uint8_t>(0);
  gmov_type<__fp4_e2m1x2>(0);
  gmov_type<__uint4x2>(0);
  return 0;
}