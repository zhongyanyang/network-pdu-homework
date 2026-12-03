# 计网作业：两人协作接口约定 v1.0

公共头文件为 `net_pdu.h`。本文记录两人共同遵守的实现接口、范围和验收规则。
当前六个模块和公共工具均已完成，`demo_flow.c` 可编译运行；构建方式和测试结果见 README.md。

## 1. 实现范围

- 使用标准 C99；不依赖 socket、libpcap、操作系统网络结构体。
- 离线流程：应用数据 → UDP → IPv4 → Ethernet II → 内存/文件 → 逐层解析。
- Ethernet II：只处理 IPv4，EtherType 固定为 `0x0800`，支持补零和 FCS。
- IPv4：固定 20 字节首部，IHL=5，Protocol=17；不生成选项，不实现分片重组。
- UDP：8 字节首部，封装时总是生成校验和。
- 仅支持一个普通以太网帧承载一个完整 IPv4/UDP 报文；不处理 VLAN、巨帧。
- 帧文件包含目的 MAC 开始到 FCS 结束的字节，不包含前导码、SFD 或帧间隙。

这是为本次作业选定的范围，不代表完整协议只能支持这些功能。

## 2. 分工与文件

A 指仓库发起人（链路层封装、网络层解封装、运输层封装）；B 指合作同学（各层另一半）。两人阅读时统一按 A/B 对照，避免“你/同学”产生歧义。

| 功能 | A：仓库发起人 | B：合作同学 | 建议源文件 |
|---|---|---|---|
| Ethernet | `ethernet_pack` | `ethernet_unpack`、`ethernet_print` | `ethernet_pack.c`、`ethernet_unpack.c` |
| IPv4 | `ipv4_unpack`、`ipv4_print` | `ipv4_pack` | `ipv4_unpack.c`、`ipv4_pack.c` |
| UDP | `udp_pack` | `udp_unpack`、`udp_print` | `udp_pack.c`、`udp_unpack.c` |
| 公共工具 | 先负责 `net_utils.c` | 对照测试结果复核 | `net_utils.c` |
| 主流程与报告 | 两人联调、各写自己模块的设计说明 | 两人联调 | `demo_flow.c`、最终报告 |

文件按封装/解封装拆开，是为了避免两人同时编辑同一个文件。公共头文件只保留一份。

## 3. 六个核心接口

```c
net_status_t ethernet_pack(const ethernet_config_t *cfg,
    const uint8_t *ipv4_packet, size_t ipv4_packet_len,
    uint8_t *out, size_t capacity, size_t *out_len);
net_status_t ethernet_unpack(const uint8_t *frame, size_t frame_len,
    ethernet_view_t *view);

net_status_t ipv4_pack(const ipv4_config_t *cfg,
    const uint8_t *udp_packet, size_t udp_packet_len,
    uint8_t *out, size_t capacity, size_t *out_len);
net_status_t ipv4_unpack(const uint8_t *packet, size_t available_len,
    ipv4_view_t *view);

net_status_t udp_pack(const udp_config_t *cfg,
    const uint8_t *payload, size_t payload_len,
    uint8_t *out, size_t capacity, size_t *out_len);
net_status_t udp_unpack(const uint8_t *packet, size_t packet_len,
    const uint8_t src_ip[4], const uint8_t dst_ip[4],
    udp_view_t *view);
```

三类参数分别负责：`cfg` 是调用者指定的字段；`out/capacity/out_len` 是输出缓冲区、容量、实际长度；`view` 是解析得到的字段与借用的载荷。
每层只做本层工作，不在模块里自动调用其他层。主程序负责调用顺序。

## 4. 两人必须统一的约定

### 4.1 字节序和结构体

- API 中的端口、长度、ID、校验和值等整数都使用主机数值；例如端口直接传 `8080`，不要提前调用 `htons`。
- MAC/IP 使用字节数组：`{192,168,1,10}`、`{0x02,0,0,0,0,1}`；不传字符串或打包的 32 位 IP 整数。
- 报文中的 IPv4/UDP 多字节字段，以及 EtherType，显式以大端读写。
- Ethernet FCS 使用本文指定的反射 CRC-32 数值，按低字节在前存放。它不能沿用普通首部字段的大端写法。
- 不把 C 结构体强制转换成报文字节，也不使用 C 位域表示线上首部；结构体只是函数参数和解析结果。

### 4.2 缓冲区和返回值

- 主程序申请缓冲区，函数不 `malloc`、不 `free`、不返回静态共享缓冲区。
- 封装时输入、输出内存不能重叠；先构造 UDP，再复制进 IP，最后复制进 Ethernet。
- 数据是二进制，长度必须显式传递；不能对载荷调用 `strlen` 或用 `%s` 无界打印。
- 仅 `udp_pack` 的应用载荷允许长度为 0，此时载荷指针可以为 NULL。其他必需指针不能为空。
- 封装失败时 `*out_len=0`（若 out_len 非 NULL），输出字节不保证有效；不要继续使用。
- 解封装成功前不交付部分结果：使用本地临时 view，全部检查通过才赋给调用者；失败时调用者 view 全零。
- view 的载荷指针指向输入缓冲区内部；输入仍然存活且未被修改时才有效，不能单独释放。
- `NET_OK=0`，其余见头文件；用 `status != NET_OK` 判断失败，不能把返回值当报文长度。
- 若输入同时有多个错误，只需稳定返回其中一个适用错误；验收每次只破坏一个目标条件。

### 4.3 长度、填充和 FCS

| 对象 | 长度口径 | 本工程范围 |
|---|---|---|
| 应用数据 | 不包括任何首部 | 0～1472 字节 |
| UDP 数据报 | 8 字节首部 + 应用数据 | 8～1480 字节 |
| IPv4 数据报 | 20 字节首部 + UDP 数据报 | 集成流程中为 28～1500 字节 |
| Ethernet 数据字段 | IP 数据报 + 必需补零 | 46～1500 字节 |
| Ethernet 帧 | 14 字节首部 + 数据字段 + 4 字节 FCS | 64～1518 字节 |

`ethernet_pack` 的长度输入范围为 20～1500，它只承诺承载 IPv4 字节；在本工程调用链中，由上层保证实际 IP 长度至少为 28。它不需要再次解析内层 IP。`ipv4_pack` 同理不再解析 UDP 内容。

特别注意：以太网填充不属于 IP 数据报，也不属于 UDP 数据报。
`ethernet_unpack` 无法单靠以太网首部获知真实 IP 长度，因此返回的 `data_len` 包含补零。
`ipv4_unpack` 使用 IP Total Length 去掉补零，返回精确的 UDP 长度，并通过 `trailing_len` 记录剩余字节数。该字段只是尾随长度，不要求尾随字节必须为零。

例如应用数据为 5 字节时：UDP=13，IP=33，以太网补零=13，最终帧=64 字节。

FCS 始终存在：
1. 对目的 MAC 起到填充末尾止的所有字节计算 CRC，不包含 FCS 本身。
2. CRC 使用初始值 `0xffffffff`、反射多项式 `0xedb88320`、最终异或 `0xffffffff`。
3. 将返回数值低字节在前写入 4 字节 FCS。接收方用同一约定读出并与重新计算值比较。
4. 公共工具自测：ASCII `123456789` 的 CRC 应为 `0xcbf43926`，序列化结果为 `26 39 f4 cb`。

### 4.4 IPv4 规则

- 自动填写 Version=4、IHL=5、Protocol=17、Total Length、首部校验和；不让调用者重复填写这些字段。
- 调用者填写源/目的 IP、Identification、TTL、TOS 字节、DF（0 或 1）。TTL 封装时须为 1～255。
- 封装时 reserved=0、MF=0、片偏移=0；DF 由 `dont_fragment` 决定。
- 解封装前先检查可用长度，再读取字段；要求 IHL>=5、Total Length>=首部长度且 <=available_len，且 Total Length<=1500。
- IPv4 版本不为 4、IHL>5 的选项、Protocol!=17、MF=1 或片偏移非零返回 `NET_ERR_UNSUPPORTED`；不把分片误当完整 UDP。
- IHL<5、reserved=1 等非法结构返回 `NET_ERR_FORMAT`；长度不足或矛盾返回 `NET_ERR_LENGTH`。
- 校验和仅覆盖 IPv4 首部。将校验和字段清零后生成；含原校验和的完整首部再计算应得 0。
- 解析时不递减 TTL；TTL 为 0 可以展示并说明“生存时间为零”，本程序不做路由转发。
- `payload_len=total_length-header_len`，而不是 `available_len-header_len`。

### 4.5 UDP 规则

- 封装时 Length=8+应用数据长度，校验和字段由程序生成，不在配置里手工输入。
- UDP 校验和包含 12 字节 IPv4 伪首部、8 字节 UDP 首部和应用数据。
- 伪首部依次为源 IP(4)、目的 IP(4)、零(1)、协议号17(1)、UDP 长度的大端字节(2)。
- 伪首部只参与校验，不写进 UDP/IP 最终报文。UDP 配置中的 IP 必须与 IPv4 配置一致。
- 奇数长度数据在校验算法中虚拟补一个零；不增加 UDP Length 或最终输出长度。
- 生成时结果为 0，报文字段写 `0xffff`。
- 解析到校验和字段为 `0x0000`，IPv4 下允许省略：返回 NET_OK，并标记 `NET_CHECK_OMITTED`，打印“未启用，未验证”，不能打印“校验通过”。
- 非零校验和验证失败，返回 `NET_ERR_CHECKSUM`。
- 本工程严格要求 UDP Length==传入的 packet_len，且 >=8、<=1480；后者必须取自 IPv4 view 的 payload_len。
- 端口用 0～65535 的原始数值表达，打印数值和用途。源端口为 0 时表示省略该可选信息。

## 5. 解封装的打印要求

`*_unpack` 不打印；对应 `*_print(FILE *, const *_view_t *)` 由解封装负责人编写。主程序使用 stdout 输出屏幕，也可传入打开的文本文件。只对 NET_OK 的 view 调用 print。

| 层次 | 至少输出 |
|---|---|
| Ethernet | 源/目的 MAC；类型十六进制及 IPv4 含义；数据字段长度（含可能填充）；帧总长；FCS 数值及验证结果 |
| IPv4 | Version；IHL 数值与字节数；TOS/DS 原始值、DSCP 转发待遇码点与 ECN 拥塞通知状态；Total Length；ID；reserved/DF/MF；片偏移及字节单位换算；TTL；Protocol 数值与 UDP 含义；首部校验和及验证结果；源/目的 IP；数据长度；尾随填充长度 |
| UDP | 源/目的端口；Length（含首部）；Checksum 值及验证/省略状态；应用数据长度；应用数据十六进制及可打印文本展示 |

每个字段既给值，也给简单含义，例如“DF=1：禁止分片”“Protocol=17：上层为 UDP”。IPv4 没有选项时也可明确打印“Options: none”。
打印应用数据时遍历精确长度；文本列遇到不可打印字节显示 `.`，不得越过 payload_len。
以太网补零没有独立长度字段；准确的本次填充数量由 IPv4 view 的 trailing_len 提供，主程序可以补充打印。

错误报文由主程序输出错误层与 `net_status_string`；本版本不要求在解析失败后继续显示每个损坏字段。

## 6. 主程序调用顺序

```text
udp_pack → ipv4_pack → ethernet_pack
                           ↓
                十六进制输出 / 可选 frame.bin
                           ↓
ethernet_unpack → ethernet_print
       ↓ data, data_len（含 Ethernet 填充）
ipv4_unpack → ipv4_print
       ↓ payload, payload_len（已去填充）+ src_ip/dst_ip
udp_unpack → udp_print
       ↓
原始应用数据长度与字节逐个比较
```

完整调用示例见 `demo_flow.c`。三个封装函数各自使用独立缓冲区。所有长度从 out_len/view 获取。
可选二进制文件用 `wb`/`rb`，内容为一帧原始字节，不是十六进制文本；读回的真实字节数就是 frame_len。

## 7. 联调验收清单

先验证公共工具，再分别验证模块，最后接上六个模块。

- 校验和工具：`00 01 f2 03 f4 f5 f6 f7` → `0x220d`；单字节 `01` → `0xfeff`；空输入 → `0xffff`。
- CRC 工具：`123456789` → `0xcbf43926`；空输入 → `0x00000000`。
- 普通往返：`hello`，应得到 UDP=13、IP=33、帧=64，最终载荷完全相等。
- 二进制往返：`41 00 42 ff`，不能因为含 00 而提前截断。
- 空载荷：UDP=8、IP=28、帧=64；奇数载荷和偶数载荷都应验证通过。
- 边界：1472 字节应用数据 → UDP=1480、IP=1500、帧=1518；1473 字节应拒绝，不写越界。
- 容量不足：各封装函数返回 `NET_ERR_CAPACITY`，out_len 为零。
- 截断与长度矛盾：各解封装函数返回错误，不越界，不继续下一层。
- 逐层校验失败：分别直接调用目标层解析函数并只破坏其受保护字节；UDP 测试应保留原非零校验和。若从完整帧开始改内层，要重算外层校验，否则会先被外层拦截。
- UDP 校验和为零：解析成功但输出“未启用”，不能声称验证通过。
- 改为其他 EtherType、IPv4 选项、非 UDP 协议或分片时，明确返回不支持。

## 8. 查阅依据

- UDP 字段、伪首部、零校验和含义：RFC 768，https://www.rfc-editor.org/rfc/rfc768.html
- IPv4 首部与首部校验和：RFC 791，https://www.rfc-editor.org/rfc/rfc791.html
- IPv4 的 DSCP、ECN 与标识字段：[RFC 2474](https://www.rfc-editor.org/rfc/rfc2474.html)、[RFC 3168](https://www.rfc-editor.org/rfc/rfc3168.html)、[RFC 6864](https://www.rfc-editor.org/rfc/rfc6864.html)
- IPv4 over Ethernet、类型值及补零不计入 IP 长度：RFC 894，https://www.rfc-editor.org/rfc/rfc894.html
- FCS 覆盖范围：Microchip Ethernet Controller Reference Manual，第 35 节，https://ww1.microchip.com/downloads/aemDocuments/documents/OTH/ProductDocuments/ReferenceManuals/60001155D.pdf
- 本项目 CRC 使用反射算法和字节约定，见头文件；不要把该数值与未反射移位寄存器表示混用。

封装/解封装的函数签名、错误码、缓冲区规则以及实现范围是两人约定，不是 RFC 规定的软件 API。
