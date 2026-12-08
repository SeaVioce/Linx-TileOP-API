#include <common/pto_tileop.hpp>

using namespace pto;

using Leaf = ElementTile<uint32_t, 32>;
using Parent = ElementTile<uint32_t, 128>;

__attribute__((always_inline)) void
load_part(Leaf &dst, const global_tensor<uint32_t, RowMajor<32, 4>> &src) {
  asm volatile(
      "BSTART.TLSU TLOAD, U32\n"
      "B.DATR ND2M32.normal, Zero\n"
      "B.DIM zero, 1, ->lb0\n"
      "B.DIM zero, 32, ->lb1\n"
      "B.IOT last, ->%[Dst]<%Z[Size]>\n"
      "B.IOR [%[Base],%[Stride]], []\n"
      : [Dst] "=Tr"(dst.data())
      : [Base] "r"(src.data()), [Stride] "r"(src.GetStrideBytes(3)),
        [Size] "i"(Leaf::TilesizeCode)
      : "memory");
}

__attribute__((always_inline)) void store_parent(uint32_t *output,
                                                const Parent &src) {
  asm volatile(
      "BSTART.TLSU TSTORE, U32\n"
      "B.DATR M322ND.normal, Null\n"
      "B.DIM zero, 4, ->lb0\n"
      "B.DIM zero, 32, ->lb1\n"
      "B.IOT %[Src].reuse, last\n"
      "B.IOR [%[Base],%[Stride]], []\n"
      :
      : [Src] "Tr"(src.data()), [Base] "r"(output), [Stride] "r"(16ul)
      : "memory");
}

__attribute__((always_inline)) Parent assemble_parts(const uint32_t *input,
                                                    uint32_t *output) {
  TileArray<Leaf, 1, 4> leaves;
  for (unsigned part = 0; part < 4; ++part) {
    Leaf leaf;
    global_tensor<uint32_t, RowMajor<32, 4>> source(input + part);
    load_part(leaf, source);
    TMOV(leaves[0][part], leaf);
  }
  Parent assembled = TASSEMBLY<Parent>(std::move(leaves));
  store_parent(output, assembled);
  return assembled;
}

extern "C" void assemble_pe0(const uint32_t *input, uint32_t *output) {
  if (get_thread_idx() == 0) assemble_parts(input, output);
}

extern "C" void assemble_default(const uint32_t *input, uint32_t *output) {
  Parent assembled = assemble_parts(input, output);
#ifndef PTO_TEST_MASK_TRANSPORT_ONLY
  auto parts = TPARTVIEW<32>(assembled, 128);
  Leaf selected;
  auto first = parts.part(0);
  TMOV(selected, first);
  TXORS(selected, selected, uint32_t{1});
  global_tensor<uint32_t, RowMajor<32, 1>> selected_output(output + 128);
  TSTORE(selected_output, selected);
#endif
}
