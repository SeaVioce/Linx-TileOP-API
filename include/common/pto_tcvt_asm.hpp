#ifndef PTO_TCVT_ASM_HPP
#define PTO_TCVT_ASM_HPP

// The asm input is true only for LINX_SAT, as in scalar conversion.
// Emit one B.DATR: consecutive B.DATR instructions do not merge.
#define PTO_DATR_SAT_ASM(OPERANDS, NOSAT_SUFFIX) \
  ".if %c[Saturate]\nB.DATR " OPERANDS ", sat\n" \
  ".else\nB.DATR " OPERANDS NOSAT_SUFFIX "\n.endif\n"

#define PTO_TCVT_DATR_ASM(DST) \
  ".if %c[RMode] == 0\n" \
  PTO_DATR_SAT_ASM(DST ", RNONE", "") \
  ".elseif %c[RMode] == 1\n" \
  PTO_DATR_SAT_ASM(DST ", RNE", "") \
  ".elseif %c[RMode] == 2\n" \
  PTO_DATR_SAT_ASM(DST ", RTZ", "") \
  ".elseif %c[RMode] == 3\n" \
  PTO_DATR_SAT_ASM(DST ", RTM", "") \
  ".elseif %c[RMode] == 4\n" \
  PTO_DATR_SAT_ASM(DST ", RTP", "") \
  ".elseif %c[RMode] == 5\n" \
  PTO_DATR_SAT_ASM(DST ", RNA", "") \
  ".elseif %c[RMode] == 6\n" \
  PTO_DATR_SAT_ASM(DST ", RTO", "") \
  ".elseif %c[RMode] == 7\n" \
  PTO_DATR_SAT_ASM(DST ", RHB", "") \
  ".endif\n"

#endif
