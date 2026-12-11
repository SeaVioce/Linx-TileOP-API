// Compile both B.DATR saturation settings on the TEPL and CUBE paths.
#include <common/pto_tileop.hpp>

using namespace pto;

using VecF32 = Tile<Location::Vec, float, 8, 16, BLayout::RowMajor>;
using VecF16 = Tile<Location::Vec, __half, 8, 16, BLayout::RowMajor>;
using CubeF32 = CubeTileM32<float, 32, 5, 32, 5>;
using CubeF16 = CubeTileM32<__half, 32, 6, 32, 5>;

extern "C" void tcvt_sat(VecF16 &dst, VecF32 &src) {
  TCVT<LINX_RNE, LINX_SAT>(dst, src);
}

extern "C" void tcvt_nosat(VecF16 &dst, VecF32 &src) {
  TCVT<LINX_RNE, LINX_NOSAT>(dst, src);
}

extern "C" void tcvt_cube_sat(CubeF16 &dst, CubeF32 &src) {
  TCVT_T<LINX_RNE, LINX_SAT>(dst, src);
}

extern "C" void tcvt_cube_nosat(CubeF16 &dst, CubeF32 &src) {
  TCVT_T<LINX_RNE, LINX_NOSAT>(dst, src);
}

using D = CubeAccumulatorM32<__half, 32, 32>;
using A = CubeTileM32<float, 32, 64>;
using B = CubeTileN8<float, 64, 32>;

static_assert(FixpAttr{}.Sat == LINX_NOSAT);
static_assert(decltype(fixp::f16().with_sat<LINX_SAT>())::Attr.Sat == LINX_SAT);

extern "C" void matmul_sat(D &dst, A &a, B &b) {
  TMATMUL<FixpAttr::f16().with_sat(LINX_SAT)>(dst, a, b);
}

extern "C" void matmul_nosat(D &dst, A &a, B &b) {
  TMATMUL(dst, a, b, fixp::f16().with_sat<LINX_NOSAT>());
}

using Fragment = CubeTileM32<float, 32, 16>;
using Parent = CubeTileM32<float, 32, 64>;
using FragmentDst = CubeTileM32<__bf16, 32, 16>;
using Reduction = VecTileM32<float, 32, 128, 32, 1>;
using Prefix = VecTileM32<float, 32, 1, 32, 1>;
using PrefixDst = VecTileM32<__half, 32, 1, 32, 1>;

#define PTO_CVT_PAIR(NAME, Dst, Src, VIEW)                                     \
  extern "C" void NAME##_sat(Dst &dst, Src &src) {                             \
    auto view = VIEW;                                                         \
    TCVT<LINX_RNE, LINX_SAT>(dst, view);                                       \
  }                                                                           \
  extern "C" void NAME##_default(Dst &dst, Src &src) {                         \
    auto view = VIEW;                                                         \
    TCVT(dst, view);                                                          \
  }

PTO_CVT_PAIR(tcvt_subview, FragmentDst, Parent,
             (TPARTVIEW<Fragment, 1, 4>(src)[0][0]))
PTO_CVT_PAIR(tcvt_prefix, PrefixDst, Reduction, TREDUCEPREFIXVIEW<Prefix>(src))
#undef PTO_CVT_PAIR

using Acc = CubeAccumulatorM32<float, 32, 32>;
using Bias = CubeBias<float, 32>;
using GD = CubeAccumulatorM16<__half, 1, 16>;
using GA = CubeTileM16<float, 1, 32>;
using GB = CubeTileN8<float, 32, 16>;
using MXD = CubeAccumulatorM16<__half, 16, 16>;
using MXA = CubeTileM16<__fp8_e4m3, 16, 32>;
using MXB = CubeTileN8<__fp8_e5m2, 32, 16>;
using Scale = Tile<Location::Scaling, __fp8_e8m0, 32, 4,
                   BLayout::CubeM32, 16, 1>;

#define PTO_MATRIX_PAIR(NAME, OP, PARAMS, ...)                                 \
  extern "C" void NAME##_sat PARAMS {                                         \
    OP(__VA_ARGS__, fixp::f16().with_sat<LINX_SAT>());                         \
  }                                                                           \
  extern "C" void NAME##_default PARAMS {                                     \
    OP(__VA_ARGS__, fixp::f16());                                              \
  }

PTO_MATRIX_PAIR(gemv, TGEMV, (GD &d, GB &b, GA &a), d, b, a)
PTO_MATRIX_PAIR(matmul_acc, TMATMUL_ACC, (D &d, Acc &c, A &a, B &b), d, c, a, b)
PTO_MATRIX_PAIR(matmul_bias, TMATMUL_BIAS, (D &d, A &a, B &b, Bias &bias),
                d, a, b, bias)
PTO_MATRIX_PAIR(matmul_mx, TMATMUL_MX,
                (MXD &d, MXA &a, Scale &sa, MXB &b, Scale &sb),
                d, a, sa, b, sb)
#undef PTO_MATRIX_PAIR

#if defined(PTO_RUNTIME_TCVT)
// One full RowMajor tile, including positive/negative overflow and controls.
alignas(32) static float input[8][16] = {{70000.0f, -70000.0f, 1.5f, -2.0f}};
extern "C" {
alignas(32) __half saturation_result[2][8][16] = {};
}

template <int Sat>
static void store_conversion(__half *output) {
  global_tensor<float, RowMajor<8, 16>> in(&input[0][0]);
  global_tensor<__half, RowMajor<8, 16>> out(output);
  VecF32 src;
  VecF16 dst;
  TLOAD(src, in);
  TCVT<LINX_RNE, Sat>(dst, src);
  TSTORE(out, dst);
}

static void run() {
  store_conversion<LINX_SAT>(&saturation_result[0][0][0]);
  store_conversion<LINX_NOSAT>(&saturation_result[1][0][0]);
}
#elif defined(PTO_RUNTIME_MATMUL)
alignas(32) static float matrix_a[32][64] = {{1.0f}};
alignas(32) static float matrix_b[64][32] = {{70000.0f, -70000.0f, 42.0f, -2.0f}};
extern "C" {
alignas(32) __half saturation_result[2][32][32] = {};
}

template <LinxSat Sat>
static void store_matrix(__half *output) {
  global_tensor<float, RowMajor<32, 64>> ga(&matrix_a[0][0]);
  global_tensor<float, RowMajor<64, 32>> gb(&matrix_b[0][0]);
  global_tensor<__half, RowMajor<32, 32>> out(output);
  A a;
  B b;
  D dst;
  TLOAD(a, ga);
  TLOAD(b, gb);
  TMATMUL(dst, a, b, fixp::f16().with_sat<Sat>());
  TSTORE(out, dst);
}

static void run() {
  store_matrix<LINX_SAT>(&saturation_result[0][0][0]);
  store_matrix<LINX_NOSAT>(&saturation_result[1][0][0]);
}
#endif

#ifdef PTO_SATURATION_RUNTIME
extern "C" [[noreturn]] void _start() {
  run();
  *reinterpret_cast<volatile uint32_t *>(0x10009000) = 0x5555;
  __builtin_unreachable();
}
#endif
