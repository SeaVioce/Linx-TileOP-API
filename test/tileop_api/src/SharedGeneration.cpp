#include <common/pto_tileop.hpp>

using namespace pto;
using Parent = SharedTileSlot<63, SharedMatrixLeft<float, 64, 16>>;
using Fragment = ElementTile<float, 32>;

void publish(Parent &slot, const Fragment &src, uintptr_t cell) {
  TGATHER(slot, src, cell);
}

void consume(Fragment &dst, const Parent &slot, uintptr_t cell) {
  TSCATTER(dst, slot, cell);
}

void singleton(Fragment &dst, const Fragment &fragment) {
  SharedTile<Fragment> slot;
  TMOV_L2S_PUBLISH(slot, fragment);
  TMOV_S2L_BROADCAST(dst, slot);
}
