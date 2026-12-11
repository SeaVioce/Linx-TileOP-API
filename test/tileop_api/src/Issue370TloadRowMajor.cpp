// Issue #370: static RowMajor TLOAD destinations whose rounded SizeCode
// capacity holds whole physical rows stay admissible.
#include <common/pto_tileop.hpp>

using namespace pto;

namespace {

template <int Rows, int Cols>
void load_row_major(float *dst, float *src) {
  using gm_shape = GlobalTensor<float, Shape<1, 1, 1, Rows, Cols>,
                                Stride<1, 1, Rows * Cols, Cols, 1>,
                                Layout::ND>;
  using tile_shape = Tile<Location::Vec, float, Rows, Cols, BLayout::RowMajor>;
  gm_shape s0(src);
  gm_shape res(dst);
  tile_shape d0;
  TLOAD(d0, s0);
  TSTORE(res, d0);
}

// The same logical 33 values from the issue fit in a padded 64-column row.
void load_padded(float *src) {
  global_tensor<float, RowMajor<1, 33>> gm(src);
  Tile<Location::Vec, float, 1, 64, BLayout::RowMajor, 1, 33> tile;
  TLOAD(tile, gm);
}

template <int ValidRow, int ValidCol>
void load_dynamic(float *src, int rows, int cols) {
  global_tensor<float, RowMajor<1, 33>> gm(src);
  Tile<Location::Vec, float, 1, 33, BLayout::RowMajor, ValidRow, ValidCol> tile;
  tile.SetValidShape(rows, cols);
  TLOAD(tile, gm);
}

void load_init(float *src) {
  global_tensor<float, RowMajor<1, 32>> gm(src);
  Tile<Location::Vec, float, 1, 32> tile;
  auto init = range::assemble_init_last(tile);
  TLOAD(init, gm);
}

}  // namespace

int main() {
  float src[64] = {};
  float dst[64] = {};
  // 1x1 (32-bit row) and 1x32 (1024-bit row) divide their 128 B capacity,
  // and 4x8 fills the 128 B capacity with whole 256-bit rows.
  load_row_major<1, 1>(dst, src);
  load_row_major<1, 32>(dst, src);
  load_row_major<4, 8>(dst, src);
  load_padded(src);
  load_dynamic<DYNAMIC, 33>(src, 1, 33);
  load_dynamic<1, DYNAMIC>(src, 1, 33);
  load_dynamic<DYNAMIC, DYNAMIC>(src, 1, 33);
  load_init(src);
  return 0;
}
