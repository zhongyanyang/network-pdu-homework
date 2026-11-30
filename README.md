# 计网作业：网络协议数据单元封装与解封装

使用 C99 实现离线的 Ethernet II、IPv4、UDP 封装与解封装，并逐字段输出解析结果及含义。

**当前状态：接口约定和主流程示例已整理，六个核心模块及公共工具尚未实现，暂时不能链接运行。**

## 从哪里开始看

1. 先读 [INTERFACES.md](INTERFACES.md)：完整分工、实现范围、参数含义、字节序、校验和与联调规则。
2. 再看 [net_pdu.h](net_pdu.h)：两人共用的函数声明、配置结构、解析结果和错误码；实现时以此为准。
3. 最后看 [demo_flow.c](demo_flow.c)：主程序调用示例，说明各层如何串接。

## 分工

为避免两个人读到“你/同学”时混淆，统一称为 A、B：

- **A：仓库发起人**，负责链路层封装、网络层解封装、运输层封装。
- **B：收到仓库链接的合作同学**，负责链路层解封装、网络层封装、运输层解封装。

| 负责人 | 新建源文件 | 要实现的函数 |
|---|---|---|
| A | `ethernet_pack.c` | `ethernet_pack()` |
| A | `ipv4_unpack.c` | `ipv4_unpack()`、`ipv4_print()` |
| A | `udp_pack.c` | `udp_pack()` |
| B | `ethernet_unpack.c` | `ethernet_unpack()`、`ethernet_print()` |
| B | `ipv4_pack.c` | `ipv4_pack()` |
| B | `udp_unpack.c` | `udp_unpack()`、`udp_print()` |
| A 先实现，B 复核 | `net_utils.c` | 头文件声明的字节序读写、Internet 校验和、CRC32、错误说明、十六进制输出函数 |

每个新建 `.c` 文件都包含 `#include "net_pdu.h"`。不要把六个实现都塞进头文件；修改公共接口前先相互沟通。

## B 同学具体需要做什么

1. 阅读接口说明和头文件，按表格新建自己的三个 `.c` 文件。
2. 完成以太网解析与 FCS 校验、IPv4 封装与首部校验和、UDP 解析与伪首部校验。
3. 在 `ethernet_print()`、`udp_print()` 中输出每个首部字段的值和含义，供运行报告使用。
4. 对照 `INTERFACES.md` 的验收清单自测，完成后交回源文件，与 A 一起接入 `demo_flow.c` 联调并整理 PDF 报告。

## 主流程

```text
应用数据 → udp_pack → ipv4_pack → ethernet_pack → 原始帧缓冲区
                                                       ↓
应用数据 ← udp_unpack ← ipv4_unpack ← ethernet_unpack ←┘
```

主程序负责层与层之间的调用，单层函数只负责本层。数据通过缓冲区和显式长度传递，也可以通过二进制文件交接，不实际发送到网络。

## 所有实现补齐后的编译方式

以下以 GCC 为例；当前接口骨架还不能完成链接：

```sh
gcc -std=c99 -Wall -Wextra -pedantic demo_flow.c ethernet_pack.c ethernet_unpack.c ipv4_pack.c ipv4_unpack.c udp_pack.c udp_unpack.c net_utils.c -o pdu_demo
```

运行时，示例中的 5 字节 `hello` 应生成 13 字节 UDP 数据报、33 字节 IP 数据报和含 FCS 的 64 字节以太网帧，并在解封装后恢复相同的应用数据。

## 实现范围

Ethernet II 带补零及 FCS；IPv4 使用固定 20 字节首部，不实现选项与分片重组；UDP 带校验和。具体约束和参考规范见 `INTERFACES.md`。最终作业还需要补齐模块源代码和 PDF 运行结果报告。
