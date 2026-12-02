# 2026-12-02 完整功能复核

对象：原仓库六个协议模块、公共工具和补充后的测试程序。环境：WSL Ubuntu，使用仓库 `Makefile` 的 C99、`-Wall -Wextra -Wpedantic -Werror` 配置。另在 Windows GCC 下独立编译并运行演示与测试程序，两者退出码均为 0。

| 命令 | 实测结果 |
|---|---|
| `make run` | 编译成功；`hello` 依次得到 UDP 13、IPv4 33、Ethernet 64 字节，FCS/IP/UDP 校验均显示通过，最终应用数据逐字节相同 |
| `make test` | 编译成功；`All tests passed (37413 checks).` |
| `make sanitize` | AddressSanitizer 和 UndefinedBehaviorSanitizer 下重新运行同一套测试，37,413 项检查通过，未报告检测错误 |

测试程序覆盖公共工具固定向量、独立生成的 64 字节报文样例、全部 0～1472 字节载荷长度、二进制数据和补零，以及各层截断、长度矛盾、配置错误、容量不足、校验失败、IP 选项/分片/其他协议、UDP 校验和省略等情况。本次补测非默认 TOS、DF=0、TTL=1、端口 0/65535 和 `41 00 42 ff` 的十六进制/文本展示。详细测试用例见 [`tests/test_net_pdu.c`](../tests/test_net_pdu.c)，完整演示输出见 [`demo_output.txt`](demo_output.txt)。

此次复核确认仓库约定范围内的全部代码功能可运行。最终 PDF 作业报告尚未制作，此项不属于功能测试通过的结论。
