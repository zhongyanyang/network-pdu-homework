# 计网作业：网络协议数据单元封装与解封装

使用 C99 实现离线的 Ethernet II、IPv4、UDP 封装与解封装，并逐字段输出解析结果及含义。

**当前状态：作业约定的代码功能和运行结果报告均已完成。** 六个核心封装/解封装模块、公共工具和离线演示程序联调通过；测试覆盖所有 0～1472 字节载荷、非默认字段及异常输入，共 37,413 项检查。

## 从哪里开始看

1. 先读 [INTERFACES.md](INTERFACES.md)：完整分工、实现范围、参数含义、字节序、校验和与联调规则。
2. 再看 [net_pdu.h](net_pdu.h)：两人共用的函数声明、配置结构、解析结果和错误码；实现时以此为准。
3. 最后看 [demo_flow.c](demo_flow.c)：可运行的主程序，说明各层如何串接。
4. A、B 部分的代码说明分别见 [A_IMPLEMENTATION.md](A_IMPLEMENTATION.md)、[B_IMPLEMENTATION.md](B_IMPLEMENTATION.md)；真实运行输出见 [reports/demo_output.txt](reports/demo_output.txt)。

## 分工

为避免两个人读到“你/同学”时混淆，统一称为 A、B：

- **A：仓库发起人**，负责链路层封装、网络层解封装、运输层封装。
- **B：收到仓库链接的合作同学**，负责链路层解封装、网络层封装、运输层解封装。

| 负责人 | 已完成源文件 | 实现的函数 |
|---|---|---|
| A | `ethernet_pack.c` | `ethernet_pack()` |
| A | `ipv4_unpack.c` | `ipv4_unpack()`、`ipv4_print()` |
| A | `udp_pack.c` | `udp_pack()` |
| B | `ethernet_unpack.c` | `ethernet_unpack()`、`ethernet_print()` |
| B | `ipv4_pack.c` | `ipv4_pack()` |
| B | `udp_unpack.c` | `udp_unpack()`、`udp_print()` |
| A 先实现，B 复核 | `net_utils.c` | 头文件声明的字节序读写、Internet 校验和、CRC32、错误说明、十六进制输出函数 |

每个模块都包含 `#include "net_pdu.h"`，公共接口保持不变。修改公共接口前先相互沟通。

## 当前协作进度

1. B 的 `ethernet_unpack.c`、`ipv4_pack.c`、`udp_unpack.c` 已合并到 main。
2. A 已完成 `ethernet_pack.c`、`ipv4_unpack.c`、`udp_pack.c` 和 `net_utils.c`，直接对接 B 的原实现。
3. 双方模块通过独立报文字节样例、全长度往返、非默认字段和异常场景测试；六个协议模块无须修改。
4. B 已补充设计说明并复核公共工具；完整功能测试与检测器复测结果分别保存在 [测试输出](reports/test_output.txt)和[检测器输出](reports/sanitizer_output.txt)。代码部分已验收，运行结果已整理为 [PDF 报告](reports/runtime_results.pdf)。

## 主流程

```text
应用数据 → udp_pack → ipv4_pack → ethernet_pack → 原始帧缓冲区
                                                       ↓
应用数据 ← udp_unpack ← ipv4_unpack ← ethernet_unpack ←┘
```

主程序负责层与层之间的调用，单层函数只负责本层。数据通过缓冲区和显式长度传递，也可以通过二进制文件交接，不实际发送到网络。

## 代码验收范围

| 作业要求 | 已实现内容 | 验证方式 |
|---|---|---|
| 数据链路层 | Ethernet II 封装、补零、FCS 生成与验证；逐字段解释 MAC、类型、长度和 FCS | 独立 64 字节样例、最大帧、类型/长度/FCS 错误测试 |
| 网络层 | 固定 20 字节 IPv4 首部封装与解析；大端字段、标志、协议、校验和、总长及补零边界 | 首部字段断言、非默认 TOS/DF/TTL、选项/分片/校验和错误测试 |
| 运输层 | UDP 封装与解析；伪首部校验和、零校验和省略、二进制载荷输出 | 端口边界、奇偶/全长度载荷、伪首部错误及文本输出测试 |
| 离线组合 | UDP → IPv4 → Ethernet II → 反向解封装，以内存缓冲区交接，不在网络上传输 | 演示程序及全部 0～1472 字节应用载荷往返测试 |

题目允许以中间文件**或**直接把封装输出交给解封装模块；本项目采用后者。固定首部、仅 IPv4/UDP、不处理分片重组等限制见 [INTERFACES.md](INTERFACES.md)，属于本项目约定范围。

## 编译与运行

有 GCC 的环境可直接编译（Windows GCC 可将输出名改成 `pdu_demo.exe`）：

```sh
gcc -std=c99 -Wall -Wextra -pedantic demo_flow.c ethernet_pack.c ethernet_unpack.c ipv4_pack.c ipv4_unpack.c udp_pack.c udp_unpack.c net_utils.c -o pdu_demo
./pdu_demo
```

Linux / WSL 安装 GCC 和 Make 后，在仓库目录执行：

```sh
make run        # 编译并运行演示
make test       # 功能、边界和错误处理测试
make sanitize   # GCC AddressSanitizer + UndefinedBehaviorSanitizer 检查
```

当前 Windows 电脑已通过 WSL Ubuntu 验证，可在仓库目录的 PowerShell 中执行：

```powershell
wsl -d Ubuntu -- make run
wsl -d Ubuntu -- make test
wsl -d Ubuntu -- make sanitize
```

运行时，示例中的 5 字节 `hello` 应生成 13 字节 UDP 数据报、33 字节 IP 数据报和含 FCS 的 64 字节以太网帧，并在解封装后恢复相同的应用数据。

程序最后输出 `PASS: application payload round-trip matches exactly.` 表示应用数据逐字节一致。字段说明采用英文；中文设计说明见接口文档及 A、B 部分实现说明。

## 测试与运行记录

- [reports/runtime_results.pdf](reports/runtime_results.pdf)：运行结果报告，包含要求核对、运行命令、完整封装/解封装输出和测试输出。

- [tests/test_net_pdu.c](tests/test_net_pdu.c)：可重复执行的 C 测试程序。
- [reports/demo_output.txt](reports/demo_output.txt)：完整封装字节和各层解封装字段输出。
- [reports/test_output.txt](reports/test_output.txt)：功能测试结果。
- [reports/sanitizer_output.txt](reports/sanitizer_output.txt)：内存与未定义行为检测结果。

测试除往返比较外，还将完整帧与独立 Python `struct`/校验和实现及 `zlib.crc32` 生成的固定字节样例比较，避免双方模块出现相同错误却恰好相互兼容。另检查非默认 IPv4 字段、端口边界和二进制安全的逐字段输出。构建产物保存在被 Git 忽略的 `build/` 目录。

## 实现范围

Ethernet II 带补零及 FCS；IPv4 使用固定 20 字节首部，不实现选项与分片重组；UDP 带校验和。具体约束和参考规范见 `INTERFACES.md`。本项目不实际收发网络数据，使用内存缓冲区连接封装与解封装。代码及运行结果报告已完成，原始输出与 PDF 均保存在 `reports/`。
