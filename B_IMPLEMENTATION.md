# B 部分实现与联调说明

## 1. 分工和接口

| 源文件 | 入口 | B 负责的工作 |
|---|---|---|
| `ethernet_unpack.c` | `ethernet_unpack()`、`ethernet_print()` | 解析 Ethernet II 帧，验证 FCS，解释链路层字段 |
| `ipv4_pack.c` | `ipv4_pack()` | 构造固定 20 字节 IPv4 首部并计算首部校验和 |
| `udp_unpack.c` | `udp_unpack()`、`udp_print()` | 解析 UDP 数据报，验证伪首部校验和，解释运输层字段 |

三个模块沿用 `net_pdu.h` 的原有接口，不分配内存，也不调用其他层的封装或解封装函数。主程序负责按 Ethernet → IPv4 → UDP 的顺序传递缓冲区、长度和 IP 地址。返回的载荷指针借用输入缓冲区；调用者必须在输入仍有效时使用它。

## 2. 链路层解封装

`ethernet_unpack()` 先清零调用者的 `view`，检查必需指针及 64～1518 字节的帧长，再计算数据字段长度。数据字段可能含以太网补零，因此此处保留完整的 46～1500 字节，不猜测真正的 IPv4 长度。

EtherType 从第 12～13 字节按大端读取；本项目只接收 `0x0800`（IPv4）。FCS 位于帧末 4 字节，按低字节在前读出。程序对从目的 MAC 到数据字段末尾的所有字节计算反射 CRC-32，和 FCS 比较；不把 FCS 自身纳入计算。所有检查通过后才交付 MAC、类型、数据字段、FCS 和帧长。`ethernet_print()` 输出每个字段的数值、用途和 FCS 验证结果。

## 3. 网络层封装

`ipv4_pack()` 要求 UDP 输入长度为 8～1480 字节、TTL 非零、`dont_fragment` 为 0 或 1，并在写入前检查输出容量。它生成 20 字节无选项首部：Version=4、IHL=5、Protocol=17、Total Length=20+UDP 长度。TOS、Identification、TTL 和源/目的 IP 来自配置；标志字段仅按配置设置 DF，保留位、MF 和片偏移均为零。

多字节字段按大端写入。先把首部校验和字段置零，对 20 字节首部计算 Internet 校验和并写回，再复制 UDP 数据报。校验和不覆盖 UDP 载荷。调用者须保证 UDP 封装时使用的伪首部源/目的 IP 与 IPv4 配置一致；单层封装函数不再次解析 UDP。

## 4. 运输层解封装

`udp_unpack()` 先清零 `view`，检查输入和源/目的 IP 指针，要求输入长度为 8～1480 字节，并严格要求 UDP Length 字段等于传入长度。源/目的端口按大端解析，允许 0～65535 的原始数值。

若校验和字段非零，程序临时拼接 12 字节 IPv4 伪首部与整个 UDP 数据报，计算 Internet 校验和；结果为零才标记为 `NET_CHECK_VALID`。伪首部仅参与验证，不属于最终报文。校验和字段为零时，按 IPv4 UDP 的规则标记为 `NET_CHECK_OMITTED`，输出“未启用、未验证”，不声称验证通过。奇数长度数据所需的虚拟补零由公共校验和函数处理，不改变 UDP Length。

`udp_print()` 解释端口、长度和校验状态，再按精确的 `payload_len` 输出十六进制字节及可打印文本；不可打印字节显示为 `.`，不会把二进制载荷当成以零结尾的字符串。

## 5. 错误处理与公共工具复核

解析失败时，两个解封装函数返回错误码，并让调用者的 `view` 保持全零；封装失败时，若 `out_len` 非空则置零。按约定分别处理参数、容量、长度、协议不支持和校验错误。B 对 `net_utils.c` 的字节序函数、Internet 校验和及 CRC-32 使用固定向量和完整报文进行了复核，结果见 [测试输出](reports/test_output.txt)。

## 6. 与 A 部分联调结果

主程序依次调用 `udp_pack → ipv4_pack → ethernet_pack`，再反向调用三个解封装函数。5 字节 `hello` 得到 13 字节 UDP 数据报、33 字节 IPv4 数据报和 64 字节以太网帧；IPv4 解析后去除 13 字节以太网补零，最终应用数据逐字节一致。测试还覆盖 0～1472 字节的全部应用载荷长度、二进制数据、最大帧及错误输入。运行结果见[演示输出](reports/demo_output.txt)、[测试输出](reports/test_output.txt)和[检测器输出](reports/sanitizer_output.txt)。

本说明记录 B 负责模块的设计；实际封装、解封装与测试输出已整理为 [运行结果报告](reports/runtime_results.pdf)。
