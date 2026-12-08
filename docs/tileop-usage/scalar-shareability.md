# Scalar GM shareability

PTO-ISA issue #416 adds explicit Scalar `.private`, `.intra`, and `.inter`
forms. Use a compiler implementing these forms and the `__builtin_linx_scalar_*`
builtins. Unsupported target compilers report an error when this API is used.

The default-Private contract below applies to the `0.59` compiler change in
[LLVM PR #191](https://github.com/LinxISA/llvm-project/pull/191). Older toolchains
may still infer IntraCore for ordinary accesses. Check the compiler revision
when migrating; this documentation does not update the CI toolchain pins.

```cpp
#include "common/pto_memory.hpp"
using pto::MemoryScope;
auto counts = pto::scalar_view<MemoryScope::IntraCore>(scratch.num);
counts.store(0, 0);
// Issue Tile/IndexedGenerated work and perform the required completion/sync.
auto n = counts.load(0);
pto::scoped_memset<MemoryScope::IntraCore>(output, 0xff, output_bytes);
```

`GlobalTensor::scalar_access<Scope>()` and `global_tensor::scalar_access<Scope>()` provides the same view. Scalar accesses
that interact with Tile/IndexedGenerated requests must select IntraCore and
execute in the same Core. InterCore is for matching Scalar communication across
Cores of one PTO device; it cannot replace IntraCore for Tile communication.
Tile and IndexedGenerated requests have fixed IntraCore scope. Scalar
initialization and reads of their GM data must explicitly select IntraCore even
when the same PE issues both the Scalar and Tile requests.

These interfaces explicitly select scope for initialization, reads after Tile
writes, and scalar atomics, including stack scratch exposed to Tile operations. `GlobalTensor::data()` and `ScalarMemoryView::raw_data()`
return ordinary pointers for existing Tile binders; direct scalar dereferences
of them do not inherit the view's scope. In an unmarked function, ordinary
dereferences use Private. Pointer arithmetic and parameter passing do not carry
scope; retain the view or use an explicit scoped interface at each access.
There is no persistent scope switch on an address or allocation.

`scoped_memcpy<DestinationScope, SourceScope>` keeps its two scopes separate.
The byte-wise helpers accept unaligned buffers and do not fall back to ordinary
libc memory functions. `scalar_load/store` require natural alignment for their
access width. The scope APIs do not add synchronization or change atomic order.

`scalar_atomic<Scope, AtomicOperation, MemoryOrder>` returns the previous value
for RMW/CAS, the loaded value for LR, or the architectural SC status (zero on
success). CAS arguments are expected value followed by desired value. LR/SC
must use matching scope and satisfy the existing reservation rules. Atomic ADD
and logical/min/max operations require 32/64-bit integers; exchange/CAS/LR/SC
also support 8/16-bit integers. Signed min/max interpret the memory width as a
signed integer; unsigned min/max use unsigned interpretation.

Host simulation supports ordinary load/store and byte helpers as ordinary CPU
accesses. It does not validate PTO domains or emulate reservation monitors.
End-to-end model tests must additionally inspect request scope and results.

Unmarked functions use Private for ordinary Scalar loads, stores,
memset/memcpy/memmove and atomics. Parameters (including `restrict/noalias`),
globals, integer addresses, pointer escape and function calls do not implicitly
select IntraCore. Ordinary memory operations retain C/C++ optimization rules,
including dead-store elimination and forwarding a stored value to a later load.
Volatile accesses and atomics retain their respective semantics and memory
orders; neither implicitly selects a shared scope. Scalar stack spills and
reloads remain Private. Tile carriers and marked element loops retain their
fixed-IntraCore Tile/IndexedGenerated lowering.

LLVM PR #191 removes the whole-function `linx_scalar_shareability` attribute,
its feature macro and automatic lowering pass. `PTO_SCALAR_SHAREABILITY` cannot
be used with that compiler. Select IntraCore or InterCore separately at every
shared access through scoped builtins or the library wrappers above; ordinary
accesses in the same function remain Private. Helpers using scoped interfaces
can inline normally.

External functions, indirect calls and runtime helpers use the ordinary Private
ABI and do not require a sharing annotation merely to be called. Shared copies
and initialization across library boundaries require explicit scoped accesses
in the implementation. The legacy `-mlinx-runtime-intra-abi` option is removed;
both the driver and cc1 reject it. Remove it when upgrading build scripts and
rebuild libraries whose shared accesses relied on the previous policy.

When migrating code that relied on automatic sharing:

- Replace ordinary Scalar initialization and reads of Tile GM data with
  `scalar_view<MemoryScope::IntraCore>`, `scalar_load/store`, or
  `scalar_access<MemoryScope::IntraCore>()`. This includes stack scratch exposed
  to Tile and accesses through pointers returned by `data()` or `raw_data()`.
- Replace shared memset/copies with `scoped_memset` and
  `scoped_memcpy<DestinationScope, SourceScope>`. Select each side independently;
  a private source copied into Tile input needs Private reads and IntraCore writes.
- Use explicit scoped atomics for shared state and migrate shared operations in
  musl, launchers and runtime adapters. Rebuild affected libraries and callers;
  remove the old flag and migrate the accesses in each implementation.

For example, copying a private per-PE buffer into GM input consumed by Tile uses:

```cpp
#include "common/pto_memory.hpp"

void prepare_tile_input(float* input, const float* private_source, size_t count) {
  pto::scoped_memcpy<pto::MemoryScope::IntraCore, pto::MemoryScope::Private>(
      input, private_source, count * sizeof(float));
}
```

The buffers must be nonoverlapping and large enough for the copy. Scope
selection supplies neither atomicity, completion nor synchronization. Use the
required atomic order, fences, barriers and Tile completion waits separately.
Tile intrinsics and inline assembly must accurately describe their memory
effects, including an asm memory clobber where required, so ordinary optimization
preserves dependencies. A barrier or `volatile` does not turn a Private request
into a shared request.

To run the target compile and object checks against a rebuilt compiler:

```sh
LINX_CLANG=/path/to/build/bin/clang++ LINX_SYSROOT=/path/to/sysroot \
  python3 test/test_scalar_shareability.py
```

The checks exercise explicit scope APIs at O0/O2/O3. When adopting PR #191,
the mixed Scalar/TLOAD/TSTORE fixture must also migrate its ordinary input
initialization and output read to explicit IntraCore accesses before its shared
encoding expectations apply to the new compiler. These compile and object checks
do not execute a PTO model or establish runtime synchronization correctness.
