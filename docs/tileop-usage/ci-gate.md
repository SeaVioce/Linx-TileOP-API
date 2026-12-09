# 0.59 门禁与工具链缓存

`Linx TileOP required gate` 的 required check 名称仍为
`Validate jcore/template_asm.hpp`。该汇总 job 只有在 `Compile TileOP contracts`
成功时才成功；编译 job 失败、取消或跳过均不会放行。门禁保留目标代码编译、
接口合同、同步协议及 runtime adapter 检查，不要求模型运行通过。

## 配套依赖

`.github/workflows/pr-gate.yml` 的 `LLVM_PIN`、`MUSL_PIN`、`LINUX_PIN` 和
`JEMALLOC_PIN` 是门禁实际使用的依赖版本，具体 SHA 以候选工作流及其构建日志为准。
更新版本时应一起核对编译参数、runtime ABI 和测试结果，不应将旧 LLVM 与持续更新的
musl 分支头混用。

[LLVM PR #191](https://github.com/LinxISA/llvm-project/pull/191) 将普通 Scalar
访存改为默认 Private，停止根据指针逃逸、全局变量或调用自动推导 IntraCore。
未标注的外部函数、间接调用和 runtime helper 使用普通 Private ABI。
`-mlinx-runtime-intra-abi` 和整函数 `linx_scalar_shareability` 属性已删除；
升级时必须从 `LINX_TEST_CXXFLAGS` 及其他构建参数中移除旧选项，Driver/cc1 均会拒绝它。
本组 PR 的编译门禁使用 LLVM #210 的精确提交和 `-mlinx-single-layer`。
日志中的 LLVM SHA 与工作流的 `LLVM_PIN` 对应。独立的 SIMT 能力测试保留其配套的编译器和 ABI。

`test/test_scalar_shareability.py` 用显式 IntraCore 写初始化 Tile 输入，用显式
IntraCore 读检查 Tile 输出。InterCore 往返也在每次访问时选择共享域。
其他共享数据的访问约定见 [Scalar GM shareability](scalar-shareability.md)。

当前 fixture 不验收 C++ exception runtime，因此使用 `-fno-exceptions`；断言保持开启。
`-fno-builtin` 控制 libc builtin 优化，并不选择共享域。
新工具链默认 Private 函数的普通外部/间接调用不再因缺少共享合同而被拒绝；
函数调用不会传递共享域；共享访问由被调用实现通过 scoped 接口逐次指定。

## 缓存

v3 表示仓库自定义的缓存方案版本。完整 SDK 缓存键包括宿主 OS/CPU/libxml2、
LLVM/musl/Linux/jemalloc 的完整 SHA、toolchain-build SHA、构建 profile、
完整 SDK 的基础 TileOP SHA、构建脚本和 composite action 内容摘要。只恢复完全相同的 SDK，不跨依赖版本
恢复已安装 libc 或构建 stamp。

安装后的 SDK 单独缓存，不包含整个源码、LLVM build tree 或候选 TileOP overlay。
另有受宿主环境隔离的 ccache；其内部内容校验允许新版本复用未变化的编译对象。
源码和构建目录不缓存，避免旧 stamp 或绝对路径导致误用。
候选 TileOP 头文件在保存通用 SDK **之后**安装，并校验 revision 与关键文件。

冷构建只生成门禁使用的编译器工具、musl 静态库/CRT、compiler-rt builtins 和
libc++ 目标头文件。门禁现有 C++ 编译检查不需要链接 libc++；完整 C++ runtime、
pthread、完整 musl 四 PE 服务都不因此获得验收。
`macro-coverage.yml` 使用独立的 `full` profile 和原配套 LLVM/musl pin，仍保留
完整 SDK 构建，避免把仅供编译检查的 SDK 用于 benchmark 链接。

工具链构建出错立即保留首个错误，不再自动删除并重建同一组不兼容源码。
首次生成新 SDK 仍需编译 LLVM，命中缓存后直接核对 revision 和编译参数。

## 四 PE 模型运行独立验证

required gate 不下载、构建或运行 `SuperScalarModel`，也不检查模型仓访问权限，
因此不需要 `SSM_READ_TOKEN`。门禁仅运行检查，不自动合入 PR，也不再使用
`AUTOMERGE_TOKEN`。检查通过后仍需人工审核、手动合入。

四 PE ELF 运行工具仍保留在 `test/multi_pe/`，需要时按
[测试说明](../../test/multi_pe/README.md) 独立运行。它覆盖 `leader-first`、
`workers-first`、`missing` 和 `fault-relaunch` 场景，结果不影响 required gate。
门禁通过表示编译及合同检查成功；模型运行、Linux 设备 backend、完整 musl 四 PE
和硬件验收仍分别记录结果。

## 编译器与寄存器载体

采用 PR #191 后，普通 Scalar 访存默认为 Private，保留普通 LLVM
内存语义，可进行常量传播、store-to-load forwarding 和 DSE。共享域由每次访问的
显式 builtin 或 scoped 库接口选择，同一函数可混合 Private/IntraCore/InterCore。
旧自动共享流水线的 InlineAsmConstantPrepare、TileHelperPrepare、CarrierPrepare
和 PrivateObjectPromotion 已移除，不能继续依赖它们恢复或推导共享访问。

Shared handle、Subview/Assemble 引用和 Local M32 拼装载体仍须满足 Tile transport、
OPEN Tile 与 Shared identity 约束，不能因 Scalar 默认 Private 就通过普通对象存储或
函数 ABI 任意传递。通用内联/SROA、Tile carrier transport、PE domain 和 element
流水线继续生效；Scalar spill/reload 为 Private，Tile transport/spill/reload 保留
Tile 请求域。Tile 与 IndexedGenerated 请求固定为 IntraCore。

升级后的回归应同时检查普通访存可正常优化、显式共享请求保留 scope，以及载体满足
原有合法性要求。旧自动共享模式下“两次普通外部 GM 写入均保留 scope”等预期需要
改用显式共享访问建立，编译及对象检查通过后还需独立重跑四 PE 模型验证。

目标回归拆成 16 个独立 suite（包括 TCVT producer-to-conversion 回归），最多并行 2 个；每个 suite 限时 900 秒，
超时终止整个进程组并使门禁失败。每项日志和退出码保存于 `tileop-compile-evidence`。
