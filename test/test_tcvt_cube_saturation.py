"""Check object encoding and optionally run the TCVT overflow case on gfrun."""

import os
from pathlib import Path
import re
import struct
import subprocess
import unittest

import test_llvm138_narrow_tcmp as native
from test_tcolsum_runtime import read_symbols


SOURCE = native.SOURCES / 'TCvtCubeSaturation.cpp'
TOOL_DIR = Path(native.CXX).parent
PROFILES = {
    'tcvt_sat': True,
    'tcvt_nosat': False,
    'tcvt_cube_sat': True,
    'tcvt_cube_nosat': False,
    'matmul_sat': True,
    'matmul_nosat': False,
    **{f'{path}_{mode}': mode == 'sat'
       for path in ('tcvt_subview', 'tcvt_prefix', 'gemv', 'matmul_acc',
                    'matmul_bias', 'matmul_mx')
       for mode in ('sat', 'default')},
}


class TileSaturation(unittest.TestCase):
    setUpClass = classmethod(native.LLVM138NarrowTCMPTest.setUpClass.__func__)
    compile = native.LLVM138NarrowTCMPTest.compile

    def test_object_preserves_sat_selection(self):
        obj = self.output / 'saturation.o'
        build = self.compile('-c', str(SOURCE), '-o', str(obj))
        self.assertEqual(build.returncode, 0, build.stdout)
        asm = subprocess.check_output([
            str(TOOL_DIR / 'llvm-objdump'), '-d', '--no-show-raw-insn',
            '--disassembler-options=no-tile-macros', str(obj),
        ], text=True)
        parts = re.split(r"(?m)^[0-9a-f]+ <([^>]+)>:[ \t]*$", asm)
        funcs = dict(zip(parts[1::2], parts[2::2]))
        for name, sat in PROFILES.items():
            with self.subTest(function=name):
                self.assertIn(name, funcs, asm)
                opcode = (r'TEPL\s+TCVT' if name.startswith('tcvt') else
                          r'(?:CUBE\s+)?TGEMV' if name.startswith('gemv') else
                          r'(?:CUBE\s+)?TMATMUL')
                blocks = re.split(r'(?im)\bBSTART\.', funcs[name])
                ops = [b for b in blocks if re.match(
                    rf'{opcode}(?=[.,_\s]|MX)', b, re.I)]
                self.assertEqual(len(ops), 1, funcs[name])
                if name.startswith(('tcvt_subview', 'tcvt_prefix')):
                    self.assertRegex(ops[0], r'(?i)\bB\.SUBVIEW\b')
                datr = re.findall(r'(?im)\bB\.DATR\s+([^\n]+)', ops[0])
                self.assertEqual(len(datr), 1, ops[0])
                fields = [field.strip().lower() for field in datr[0].split(',')]
                self.assertEqual('sat' in fields, sat, datr[0])
                if not name.startswith('tcvt'):
                    self.assertEqual('nosat' in fields, not sat, datr[0])

    @unittest.skipUnless(os.environ.get('LINX_GFRUN'), 'LINX_GFRUN is required')
    def test_tcvt_overflow_results(self):
        self.check_overflow('tcvt', 128, (0x3e00, 0xc000))

    @unittest.skipUnless(os.environ.get('LINX_GFRUN'), 'LINX_GFRUN is required')
    def test_matmul_overflow_results(self):
        self.check_overflow('matmul', 1024, (0x5140, 0xc000))

    def check_overflow(self, operation, elements, controls):
        obj, elf, layout, dump = (
            self.output / name for name in ('runtime.o', 'runtime.elf',
                                             'runtime.ld', 'runtime.bin'))
        build = self.compile(
            '-DPTO_SATURATION_RUNTIME',
            f'-DPTO_RUNTIME_{operation.upper()}', '-ffreestanding', '-fno-builtin',
            '-fno-exceptions', '-mlinx-runtime-intra-abi', '-ffunction-sections',
            '-c', str(SOURCE), '-o', str(obj))
        self.assertEqual(build.returncode, 0, build.stdout)
        layout.write_text("""PHDRS { text PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }
SECTIONS {
  . = 0x10000;
  .text : { *(.text*) } :text
  .rodata : { *(.rodata*) } :text
  . = ALIGN(0x1000);
  .data : { *(.data*) *(.sdata*) } :data
  .bss : { *(.bss*) *(.sbss*) } :data
  /DISCARD/ : { *(.init_array*) }
}
""")
        subprocess.run([
            str(TOOL_DIR / 'ld.lld'), '-m', 'elf64llinxv5', '-e', '_start',
            '-T', str(layout), '--gc-sections', '-o', str(elf), str(obj),
        ], check=True)
        address, size = read_symbols(TOOL_DIR / 'llvm-objdump', elf)['saturation_result']
        result = subprocess.run([
            os.environ['LINX_GFRUN'], '-f', str(elf), '--test-finisher', 'true',
            '--dump-memory', f'{address:#x}:{size}:{dump}',
        ], cwd=self.output, capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('experimental_test_finisher_stop', result.stdout)
        expected = ((0x7bff, 0xfbff, *controls),
                    (0x7c00, 0xfc00, *controls))
        values = struct.unpack(f'<{2 * elements}H', dump.read_bytes())
        for mode, offset, first in zip(('SAT', 'NOSAT'), (0, elements), expected):
            actual = values[offset:offset + elements]
            self.assertEqual(actual[:4], first, (operation, mode))
            self.assertEqual(actual[4:], (0,) * (elements - 4), (operation, mode))
            print(f'{operation} {mode}: FP16 bits ' +
                  ' '.join(f'{value:04x}' for value in actual[:4]), flush=True)


if __name__ == '__main__':
    unittest.main()
