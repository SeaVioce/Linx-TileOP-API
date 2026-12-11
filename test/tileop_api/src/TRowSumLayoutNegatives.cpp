#include <common/pto_tileop.hpp>

using namespace pto;

using Cube = Tile<Location::Vec, float, 32, 1, BLayout::CubeM32, 32, 1,
                  SLayout::NoneBox, 512, PadValue::Zero>;
using Row = Tile<Location::Vec, float, 32, 1, BLayout::RowMajor, 32, 1,
                 SLayout::NoneBox, 512, PadValue::Zero>;
using Parent = CubeTileM32<float, 32, 8>;

void reduce(Cube &cube, Row &row) {
#if defined(SHOULD_FAIL_TROWSUM_CUBE_TO_ROWMAJOR)
  TROWSUM(row, cube);
#elif defined(SHOULD_FAIL_TROWSUM_ROWMAJOR_TO_CUBE)
  TROWSUM(cube, row);
#else
  Cube cube_dst;
  Row row_dst;
  TROWSUM(cube_dst, cube);
  TROWSUM(row_dst, row);
#endif
}

void reduce_subview(Parent &parent) {
  SubTileView<Parent, Cube> src(parent, 0, 0, 1);
#if defined(SHOULD_FAIL_TROWSUM_SUBVIEW_LAYOUT)
  Row dst;
#else
  Cube dst;
#endif
  TROWSUM(dst, src);
}
