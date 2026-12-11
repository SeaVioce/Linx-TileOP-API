// Issue #370: a static RowMajor TLOAD destination must fill its rounded
// SizeCode capacity with an integral number of physical rows.
#include <common/pto_tileop.hpp>

using namespace pto;

namespace {

template <typename T, int Rows, int Cols, int VCols = Cols,
          bool Assemble = false>
void load_row_major(T *src) {
  global_tensor<T, RowMajor<Rows, VCols>> gm(src);
  Tile<Location::Vec, T, Rows, Cols, BLayout::RowMajor, Rows, VCols,
       SLayout::NoneBox, 512, PadValue::Zero> tile;
  if constexpr (Assemble) {
    auto init = range::assemble_init_last(tile);
    TLOAD(init, gm);
  } else {
    TLOAD(tile, gm);
  }
}

}  // namespace

int main() {
  static float f32_src[256] = {};
  // Whole-row controls: 1x1 (32-bit row) and 1x32 (1024-bit row) divide their
  // 128 B capacity; 2x32 fills the 256 B capacity with whole rows.
  load_row_major<float, 1, 1>(f32_src);
  load_row_major<float, 1, 32>(f32_src);
  load_row_major<float, 2, 32>(f32_src);
#if defined(SHOULD_FAIL_370_ROWMAJOR_TAIL)
  // 33 f32 columns need 132 B per row; the rounded 256 B capacity is not an
  // integral number of rows (2048 bits % 1056 bits != 0).
  load_row_major<float, 1, 33>(f32_src);
#elif defined(SHOULD_FAIL_370_ROWMAJOR_TAIL_F16)
  static __half f16_src[256] = {};
  // 33 f16 columns need 66 B per row; 1024 bits % 528 bits != 0.
  load_row_major<__half, 1, 33>(f16_src);
#elif defined(SHOULD_FAIL_370_ROWMAJOR_TAIL_2D)
  // Two 33-column f32 rows need 264 B; the rounded 512 B capacity is not an
  // integral number of rows (4096 bits % 1056 bits != 0).
  load_row_major<float, 2, 33>(f32_src);
#elif defined(SHOULD_FAIL_370_ROWMAJOR_TAIL_EVEN)
  load_row_major<float, 1, 34>(f32_src);
#elif defined(SHOULD_FAIL_370_ROWMAJOR_TAIL_PARTIAL)
  // A legal logical width does not make the physical width legal.
  load_row_major<float, 1, 33, 32>(f32_src);
#elif defined(SHOULD_FAIL_370_ROWMAJOR_TAIL_ASSEMBLE)
  load_row_major<float, 1, 33, 33, true>(f32_src);
#elif defined(SHOULD_FAIL_370_ROWMAJOR_SOURCE_WIDTH)
  // The emitted TLOAD dtype is FP32, so a 64-column row needs 256 B
  // even though the FP16 Tile's rounded allocation is only 128 B.
  global_tensor<float, RowMajor<1, 64>> gm(f32_src);
  Tile<Location::Vec, __half, 1, 64> tile;
  TLOAD(tile, gm);
#endif
  return 0;
}
