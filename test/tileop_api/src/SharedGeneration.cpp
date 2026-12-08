#include <common/pto_tileop.hpp>

using namespace pto;
using Parent = SharedTileSlot<63, SharedMatrixLeft<float, 64, 16>>;
using Fragment = ElementTile<float, 32>;

void begin(uint64_t writers) { SA_OPEN<Parent::Slot>(writers); }

void publish(Parent &slot, const Fragment &src, uintptr_t cell) {
  TGATHER(slot, src, cell);
}

void consume(Fragment &dst, const Parent &slot, uintptr_t cell) {
  TSCATTER(dst, slot, cell);
}

void end() { SA_CLOSE<Parent::Slot>(); }
