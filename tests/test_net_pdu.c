#include "net_pdu.h"

#include <stdlib.h>
#include <string.h>

static unsigned checks;

#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static const ethernet_config_t eth_cfg = {
    {0x02, 0, 0, 0, 0, 1}, {0x02, 0, 0, 0, 0, 2}
};
static const ipv4_config_t ip_cfg = {
    {192, 168, 1, 10}, {192, 168, 1, 20}, 0x1234, 64, 0, 1
};
static const udp_config_t udp_cfg = {
    12345, 8080, {192, 168, 1, 10}, {192, 168, 1, 20}
};

/* Independent fixture: Python struct + one's-complement sum + zlib.crc32.
 * Literal bytes prevent pack/unpack sharing the same mistake unnoticed. */
static const uint8_t hello_frame[64] = {
    0x02,0x00,0x00,0x00,0x00,0x02,0x02,0x00,0x00,0x00,0x00,0x01,0x08,0x00,
    0x45,0x00,0x00,0x21,0x12,0x34,0x40,0x00,0x40,0x11,0xa5,0x29,
    0xc0,0xa8,0x01,0x0a,0xc0,0xa8,0x01,0x14,
    0x30,0x39,0x1f,0x90,0x00,0x0d,0xe8,0xc9,0x68,0x65,0x6c,0x6c,0x6f,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x0f,0x6b,0x34,0x92
};

static int all_bytes(const void *data, size_t len, unsigned char value)
{
    const unsigned char *p = data;
    size_t i;
    for (i = 0; i < len; ++i) {
        if (p[i] != value) return 0;
    }
    return 1;
}

static void refresh_ip_checksum(uint8_t *packet)
{
    net_write_be16(packet + 10, 0);
    net_write_be16(packet + 10, net_checksum16(packet, (packet[0] & 15u) * 4u));
}

static void test_utils(void)
{
    const uint8_t words[] = {0,1,0xf2,3,0xf4,0xf5,0xf6,0xf7};
    const uint8_t odd[] = {1};
    const uint8_t crc_input[] = "123456789";
    uint8_t bytes[4];
    uint8_t large[131076]; /* Enough ffff words to overflow a naive uint32 sum. */
    size_t i;

    net_write_be16(bytes, 0xabcd);
    CHECK(bytes[0] == 0xab && bytes[1] == 0xcd);
    CHECK(net_read_be16(bytes) == 0xabcd);
    net_write_le32(bytes, UINT32_C(0x92346b0f));
    CHECK(bytes[0] == 0x0f && bytes[1] == 0x6b && bytes[2] == 0x34 && bytes[3] == 0x92);
    CHECK(net_read_le32(bytes) == UINT32_C(0x92346b0f));
    CHECK(net_checksum16(words, sizeof words) == 0x220d);
    CHECK(net_checksum16(odd, sizeof odd) == 0xfeff);
    CHECK(net_checksum16(NULL, 0) == 0xffff);
    memset(large, 0xff, sizeof large);
    CHECK(net_checksum16(large, sizeof large) == 0);
    CHECK(net_crc32(crc_input, sizeof crc_input - 1) == UINT32_C(0xcbf43926));
    CHECK(net_crc32(NULL, 0) == 0);
    for (i = 0; i <= 6; ++i) {
        CHECK(strcmp(net_status_string((net_status_t)-(int)i), "unknown status") != 0);
    }
    CHECK(strcmp(net_status_string((net_status_t)123), "unknown status") == 0);
    puts("PASS: byte order, independent checksum/CRC vectors and carry overflow");
}

static void test_round_trips(void)
{
    uint8_t payload[NET_UDP_MAX_DATA_LEN];
    uint8_t udp[1480], ip[1500], frame[1519];
    size_t len, i, udp_len, ip_len, frame_len;
    ethernet_view_t ev;
    ipv4_view_t iv;
    udp_view_t uv;

    for (i = 0; i < sizeof payload; ++i) payload[i] = (uint8_t)i;
    /* Includes empty, odd/even, NUL/ff, padding boundaries and maximum. */
    for (len = 0; len <= sizeof payload; ++len) {
        size_t expected_data;
        memset(frame, 0xa5, sizeof frame);
        CHECK(udp_pack(&udp_cfg, len ? payload : NULL, len, udp, sizeof udp, &udp_len) == NET_OK);
        CHECK(udp_len == 8 + len);
        CHECK(net_read_be16(udp + 6) != 0);
        CHECK(ipv4_pack(&ip_cfg, udp, udp_len, ip, sizeof ip, &ip_len) == NET_OK);
        CHECK(ip_len == 28 + len);
        CHECK(ethernet_pack(&eth_cfg, ip, ip_len, frame, sizeof frame, &frame_len) == NET_OK);
        expected_data = ip_len < 46 ? 46 : ip_len;
        CHECK(frame_len == 18 + expected_data);
        CHECK(frame[frame_len] == 0xa5);
        CHECK(all_bytes(frame + 14 + ip_len, expected_data - ip_len, 0));
        CHECK(ethernet_unpack(frame, frame_len, &ev) == NET_OK);
        CHECK(ev.data == frame + 14 && ev.data_len == expected_data);
        CHECK(memcmp(ev.src_mac, eth_cfg.src_mac, 6) == 0);
        CHECK(memcmp(ev.dst_mac, eth_cfg.dst_mac, 6) == 0);
        CHECK(ipv4_unpack(ev.data, ev.data_len, &iv) == NET_OK);
        CHECK(iv.payload_len == udp_len && iv.trailing_len == expected_data - ip_len);
        CHECK(iv.flags == 2 && iv.fragment_offset == 0 && iv.ttl == 64);
        CHECK(iv.total_length == ip_len && iv.header_len == 20);
        CHECK(iv.checksum_check == NET_CHECK_VALID && iv.protocol == 17);
        CHECK(iv.identification == 0x1234 && iv.ihl == 5 && iv.version == 4);
        CHECK(memcmp(iv.src_ip, ip_cfg.src_ip, 4) == 0);
        CHECK(memcmp(iv.dst_ip, ip_cfg.dst_ip, 4) == 0);
        CHECK(udp_unpack(iv.payload, iv.payload_len, iv.src_ip, iv.dst_ip, &uv) == NET_OK);
        CHECK(uv.src_port == 12345 && uv.dst_port == 8080 && uv.length == udp_len);
        CHECK(uv.payload_len == len && uv.checksum_check == NET_CHECK_VALID);
        CHECK(memcmp(uv.payload, payload, len) == 0);
    }
    puts("PASS: all 1473 payload lengths (0..1472), binary data and Ethernet padding");
}

static void test_independent_fixture(void)
{
    const uint8_t hello[] = {'h','e','l','l','o'};
    uint8_t udp[13], ip[33], frame[64];
    size_t un, in, fn;
    ethernet_view_t ev;
    ipv4_view_t iv;
    udp_view_t uv;

    CHECK(udp_pack(&udp_cfg, hello, sizeof hello, udp, sizeof udp, &un) == NET_OK);
    CHECK(ipv4_pack(&ip_cfg, udp, un, ip, sizeof ip, &in) == NET_OK);
    CHECK(ethernet_pack(&eth_cfg, ip, in, frame, sizeof frame, &fn) == NET_OK);
    CHECK(fn == sizeof hello_frame && memcmp(frame, hello_frame, fn) == 0);
    CHECK(ethernet_unpack(hello_frame, sizeof hello_frame, &ev) == NET_OK);
    CHECK(ev.fcs == UINT32_C(0x92346b0f));
    CHECK(ipv4_unpack(ev.data, ev.data_len, &iv) == NET_OK);
    CHECK(iv.header_checksum == 0xa529 && iv.trailing_len == 13);
    CHECK(udp_unpack(iv.payload, iv.payload_len, iv.src_ip, iv.dst_ip, &uv) == NET_OK);
    CHECK(uv.checksum == 0xe8c9 && uv.payload_len == sizeof hello);
    CHECK(memcmp(uv.payload, hello, sizeof hello) == 0);
    puts("PASS: complete 64-byte frame matches independently generated fixture");
}

static void test_nondefault_fields_and_binary_output(void)
{
    const uint8_t payload[] = {'A', 0, 'B', 0xff};
    const ethernet_config_t ec = {
        {0x10, 0x20, 0x30, 0x40, 0x50, 0x60},
        {0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0xf6}
    };
    const ipv4_config_t ic = {
        {10, 0, 0, 1}, {10, 0, 0, 2}, 0xbeef, 1, 0xab, 0
    };
    const udp_config_t uc = {
        0, 65535, {10, 0, 0, 1}, {10, 0, 0, 2}
    };
    uint8_t udp[12], ip[32], frame[64];
    size_t udp_len, ip_len, frame_len, text_len;
    ethernet_view_t ev;
    ipv4_view_t iv;
    udp_view_t uv;
    FILE *stream;
    char text[8192];

    CHECK(udp_pack(&uc, payload, sizeof payload, udp, sizeof udp, &udp_len) == NET_OK);
    CHECK(udp_len == 12 && net_read_be16(udp) == 0);
    CHECK(net_read_be16(udp + 2) == 65535 && net_read_be16(udp + 4) == 12);
    CHECK(ipv4_pack(&ic, udp, udp_len, ip, sizeof ip, &ip_len) == NET_OK);
    CHECK(ip_len == 32 && ip[0] == 0x45 && ip[1] == 0xab);
    CHECK(net_read_be16(ip + 4) == 0xbeef && net_read_be16(ip + 6) == 0);
    CHECK(ip[8] == 1 && ip[9] == NET_IP_PROTOCOL_UDP);
    CHECK(net_checksum16(ip, NET_IPV4_HEADER_LEN) == 0);
    CHECK(ethernet_pack(&ec, ip, ip_len, frame, sizeof frame, &frame_len) == NET_OK);
    CHECK(frame_len == 64 && net_read_le32(frame + 60) == net_crc32(frame, 60));
    CHECK(memcmp(frame, ec.dst_mac, NET_MAC_LEN) == 0);
    CHECK(memcmp(frame + NET_MAC_LEN, ec.src_mac, NET_MAC_LEN) == 0);
    CHECK(all_bytes(frame + NET_ETH_HEADER_LEN + ip_len, 46 - ip_len, 0));

    CHECK(ethernet_unpack(frame, frame_len, &ev) == NET_OK);
    CHECK(ipv4_unpack(ev.data, ev.data_len, &iv) == NET_OK);
    CHECK(iv.tos == 0xab && iv.identification == 0xbeef);
    CHECK(iv.flags == 0 && iv.ttl == 1 && iv.trailing_len == 14);
    CHECK(udp_unpack(iv.payload, iv.payload_len, iv.src_ip, iv.dst_ip, &uv) == NET_OK);
    CHECK(uv.src_port == 0 && uv.dst_port == 65535);
    CHECK(uv.checksum_check == NET_CHECK_VALID && uv.payload_len == sizeof payload);
    CHECK(memcmp(uv.payload, payload, sizeof payload) == 0);

    stream = tmpfile();
    CHECK(stream != NULL);
    ipv4_print(stream, &iv);
    udp_print(stream, &uv);
    CHECK(fflush(stream) == 0 && fseek(stream, 0, SEEK_SET) == 0);
    text_len = fread(text, 1, sizeof text - 1, stream);
    CHECK(!ferror(stream) && text_len < sizeof text - 1);
    text[text_len] = '\0';
    CHECK(strstr(text, "TOS/DS:           0xab (DSCP and ECN)") != NULL);
    CHECK(strstr(text, "DSCP (6 bits):  42 (code point for forwarding treatment)") != NULL);
    CHECK(strstr(text, "ECN (2 bits):   3 (Explicit Congestion Notification): CE") != NULL);
    CHECK(strstr(text, "DF flag:          0 (fragmentation allowed)") != NULL);
    CHECK(strstr(text, "Source port:      0 (source port omitted)") != NULL);
    CHECK(strstr(text, "Destination port: 65535 ") != NULL);
    CHECK(strstr(text, "Payload hex:      41 00 42 ff") != NULL);
    CHECK(strstr(text, "Payload text:     A.B.") != NULL);
    CHECK(fclose(stream) == 0);
    puts("PASS: non-default IPv4 fields, port limits and binary-safe field output");
}

static void expect_ip_error(const uint8_t *ip, size_t len, net_status_t expected)
{
    ipv4_view_t view;
    memset(&view, 0xa5, sizeof view);
    CHECK(ipv4_unpack(ip, len, &view) == expected);
    CHECK(all_bytes(&view, sizeof view, 0));
}

static void test_invalid_ipv4(void)
{
    uint8_t ip[1501];
    size_t len;
    ipv4_view_t view;

    for (len = 0; len < 33; ++len) {
        expect_ip_error(hello_frame + 14, len, NET_ERR_LENGTH);
    }
    expect_ip_error(NULL, 0, NET_ERR_ARGUMENT);
    CHECK(ipv4_unpack(hello_frame + 14, 33, NULL) == NET_ERR_ARGUMENT);

    memcpy(ip, hello_frame + 14, 33);
    ip[0] = 0x65;
    expect_ip_error(ip, 33, NET_ERR_UNSUPPORTED);
    ip[0] = 0x44;
    expect_ip_error(ip, 33, NET_ERR_FORMAT);
    ip[0] = 0x46;
    refresh_ip_checksum(ip);
    expect_ip_error(ip, 33, NET_ERR_UNSUPPORTED);
    expect_ip_error(ip, 20, NET_ERR_LENGTH);
    ip[0] = 0x45;
    net_write_be16(ip + 2, 19);
    expect_ip_error(ip, 33, NET_ERR_LENGTH);
    net_write_be16(ip + 2, 1501);
    expect_ip_error(ip, sizeof ip, NET_ERR_LENGTH);
    net_write_be16(ip + 2, 33);
    net_write_be16(ip + 6, 0x8000);
    expect_ip_error(ip, 33, NET_ERR_FORMAT);
    net_write_be16(ip + 6, 0x2000);
    expect_ip_error(ip, 33, NET_ERR_UNSUPPORTED);
    net_write_be16(ip + 6, 1);
    expect_ip_error(ip, 33, NET_ERR_UNSUPPORTED);
    net_write_be16(ip + 6, 0x4000);
    ip[9] = 6;
    expect_ip_error(ip, 33, NET_ERR_UNSUPPORTED);

    memcpy(ip, hello_frame + 14, 33);
    ip[8] ^= 1;
    expect_ip_error(ip, 33, NET_ERR_CHECKSUM);
    ip[8] = 0;
    ip[1] = 0xab;
    net_write_be16(ip + 6, 0);
    refresh_ip_checksum(ip);
    CHECK(ipv4_unpack(ip, 33, &view) == NET_OK);
    CHECK(view.ttl == 0 && view.tos == 0xab && view.flags == 0);
    /* A layer must not validate the next layer or count L2 trailing bytes. */
    ip[25] ^= 1;
    memset(ip + 33, 0x7e, 13);
    CHECK(ipv4_unpack(ip, 46, &view) == NET_OK);
    CHECK(view.payload_len == 13 && view.trailing_len == 13);
    puts("PASS: IPv4 truncation, invalid headers, options/fragments and zeroed error views");
}

static void test_invalid_ethernet_udp(void)
{
    uint8_t frame[1519], udp[1481], wrong_ip[4];
    ethernet_view_t ev;
    udp_view_t uv;
    size_t len;

    for (len = 0; len < 64; ++len) {
        memset(&ev, 0xa5, sizeof ev);
        CHECK(ethernet_unpack(hello_frame, len, &ev) == NET_ERR_LENGTH);
        CHECK(all_bytes(&ev, sizeof ev, 0));
    }
    memset(&ev, 0xa5, sizeof ev);
    CHECK(ethernet_unpack(NULL, 64, &ev) == NET_ERR_ARGUMENT);
    CHECK(all_bytes(&ev, sizeof ev, 0));
    CHECK(ethernet_unpack(hello_frame, 64, NULL) == NET_ERR_ARGUMENT);
    CHECK(ethernet_unpack(frame, sizeof frame, &ev) == NET_ERR_LENGTH);
    memcpy(frame, hello_frame, 64);
    frame[0] ^= 1;
    CHECK(ethernet_unpack(frame, 64, &ev) == NET_ERR_CHECKSUM);
    CHECK(all_bytes(&ev, sizeof ev, 0));
    memcpy(frame, hello_frame, 64);
    net_write_be16(frame + 12, 0x86dd);
    net_write_le32(frame + 60, net_crc32(frame, 60));
    CHECK(ethernet_unpack(frame, 64, &ev) == NET_ERR_UNSUPPORTED);

    for (len = 0; len < 13; ++len) {
        memset(&uv, 0xa5, sizeof uv);
        CHECK(udp_unpack(hello_frame + 34, len, ip_cfg.src_ip, ip_cfg.dst_ip, &uv) == NET_ERR_LENGTH);
        CHECK(all_bytes(&uv, sizeof uv, 0));
    }
    CHECK(udp_unpack(udp, sizeof udp, ip_cfg.src_ip, ip_cfg.dst_ip, &uv) == NET_ERR_LENGTH);
    CHECK(udp_unpack(NULL, 13, ip_cfg.src_ip, ip_cfg.dst_ip, &uv) == NET_ERR_ARGUMENT);
    CHECK(udp_unpack(hello_frame + 34, 13, NULL, ip_cfg.dst_ip, &uv) == NET_ERR_ARGUMENT);
    CHECK(udp_unpack(hello_frame + 34, 13, ip_cfg.src_ip, NULL, &uv) == NET_ERR_ARGUMENT);
    CHECK(udp_unpack(hello_frame + 34, 13, ip_cfg.src_ip, ip_cfg.dst_ip, NULL) == NET_ERR_ARGUMENT);
    memcpy(udp, hello_frame + 34, 13);
    udp[8] ^= 1;
    CHECK(udp_unpack(udp, 13, ip_cfg.src_ip, ip_cfg.dst_ip, &uv) == NET_ERR_CHECKSUM);
    CHECK(all_bytes(&uv, sizeof uv, 0));
    memcpy(udp, hello_frame + 34, 13);
    memcpy(wrong_ip, ip_cfg.src_ip, 4);
    wrong_ip[3] ^= 1;
    CHECK(udp_unpack(udp, 13, wrong_ip, ip_cfg.dst_ip, &uv) == NET_ERR_CHECKSUM);
    net_write_be16(udp + 4, 7);
    CHECK(udp_unpack(udp, 13, ip_cfg.src_ip, ip_cfg.dst_ip, &uv) == NET_ERR_LENGTH);
    net_write_be16(udp + 4, 13);
    net_write_be16(udp + 6, 0);
    CHECK(udp_unpack(udp, 13, ip_cfg.src_ip, ip_cfg.dst_ip, &uv) == NET_OK);
    CHECK(uv.checksum_check == NET_CHECK_OMITTED);
    puts("PASS: Ethernet/UDP invalid lengths, corruption, pseudo-header mismatch and omitted checksum");
}

static void test_pack_errors(void)
{
    uint8_t out[1519], data[1501] = {0};
    size_t n, capacity;
    ipv4_config_t config = ip_cfg;

    /* Every insufficient capacity must fail before any buffer write. */
    for (capacity = 0; capacity < 64; ++capacity) {
        memset(out, 0xa5, sizeof out);
        n = 123;
        CHECK(ethernet_pack(&eth_cfg, hello_frame + 14, 33, out, capacity, &n) == NET_ERR_CAPACITY);
        CHECK(n == 0 && all_bytes(out, sizeof out, 0xa5));
    }
    for (capacity = 0; capacity < 33; ++capacity) {
        n = 123;
        CHECK(ipv4_pack(&ip_cfg, hello_frame + 34, 13, out, capacity, &n) == NET_ERR_CAPACITY);
        CHECK(n == 0 && all_bytes(out, sizeof out, 0xa5));
    }
    for (capacity = 0; capacity < 13; ++capacity) {
        n = 123;
        CHECK(udp_pack(&udp_cfg, hello_frame + 42, 5, out, capacity, &n) == NET_ERR_CAPACITY);
        CHECK(n == 0 && all_bytes(out, sizeof out, 0xa5));
    }
    CHECK(ethernet_pack(&eth_cfg, data, 19, out, sizeof out, &n) == NET_ERR_LENGTH && n == 0);
    CHECK(ethernet_pack(&eth_cfg, data, 1501, out, sizeof out, &n) == NET_ERR_LENGTH && n == 0);
    CHECK(ethernet_pack(&eth_cfg, data, SIZE_MAX, out, sizeof out, &n) == NET_ERR_LENGTH);
    CHECK(ipv4_pack(&ip_cfg, data, 7, out, sizeof out, &n) == NET_ERR_LENGTH && n == 0);
    CHECK(ipv4_pack(&ip_cfg, data, 1481, out, sizeof out, &n) == NET_ERR_LENGTH && n == 0);
    CHECK(ipv4_pack(&ip_cfg, data, SIZE_MAX, out, sizeof out, &n) == NET_ERR_LENGTH);
    CHECK(udp_pack(&udp_cfg, data, 1473, out, sizeof out, &n) == NET_ERR_LENGTH && n == 0);
    CHECK(udp_pack(&udp_cfg, data, SIZE_MAX, out, sizeof out, &n) == NET_ERR_LENGTH);

    CHECK(ethernet_pack(NULL, data, 20, out, sizeof out, &n) == NET_ERR_ARGUMENT && n == 0);
    CHECK(ethernet_pack(&eth_cfg, NULL, 20, out, sizeof out, &n) == NET_ERR_ARGUMENT);
    CHECK(ethernet_pack(&eth_cfg, data, 20, NULL, sizeof out, &n) == NET_ERR_ARGUMENT);
    CHECK(ethernet_pack(&eth_cfg, data, 20, out, sizeof out, NULL) == NET_ERR_ARGUMENT);
    CHECK(ipv4_pack(NULL, data, 8, out, sizeof out, &n) == NET_ERR_ARGUMENT && n == 0);
    CHECK(ipv4_pack(&ip_cfg, NULL, 8, out, sizeof out, &n) == NET_ERR_ARGUMENT);
    CHECK(ipv4_pack(&ip_cfg, data, 8, NULL, sizeof out, &n) == NET_ERR_ARGUMENT);
    CHECK(ipv4_pack(&ip_cfg, data, 8, out, sizeof out, NULL) == NET_ERR_ARGUMENT);
    config.ttl = 0;
    CHECK(ipv4_pack(&config, data, 8, out, sizeof out, &n) == NET_ERR_ARGUMENT && n == 0);
    config = ip_cfg; config.dont_fragment = 2;
    CHECK(ipv4_pack(&config, data, 8, out, sizeof out, &n) == NET_ERR_ARGUMENT);
    CHECK(udp_pack(NULL, data, 1, out, sizeof out, &n) == NET_ERR_ARGUMENT && n == 0);
    CHECK(udp_pack(&udp_cfg, NULL, 1, out, sizeof out, &n) == NET_ERR_ARGUMENT);
    CHECK(udp_pack(&udp_cfg, data, 1, NULL, sizeof out, &n) == NET_ERR_ARGUMENT);
    CHECK(udp_pack(&udp_cfg, data, 1, out, sizeof out, NULL) == NET_ERR_ARGUMENT);
    puts("PASS: all undersized capacities, oversized input, null arguments and invalid configs");
}

static void test_zero_checksum_and_prints(void)
{
    const uint8_t zero_result_payload[] = {0x2c, 0xa2};
    uint8_t udp[10];
    size_t n;
    ethernet_view_t ev;
    ipv4_view_t iv;
    udp_view_t uv;
    FILE *stream;
    char text[8192];
    size_t count;

    CHECK(udp_pack(&udp_cfg, zero_result_payload, 2, udp, sizeof udp, &n) == NET_OK);
    CHECK(n == 10 && net_read_be16(udp + 6) == 0xffff);
    CHECK(udp_unpack(udp, n, ip_cfg.src_ip, ip_cfg.dst_ip, &uv) == NET_OK);
    CHECK(uv.checksum_check == NET_CHECK_VALID);
    CHECK(ethernet_unpack(hello_frame, 64, &ev) == NET_OK);
    CHECK(ipv4_unpack(ev.data, ev.data_len, &iv) == NET_OK);
    CHECK(udp_unpack(iv.payload, iv.payload_len, iv.src_ip, iv.dst_ip, &uv) == NET_OK);
    stream = tmpfile();
    CHECK(stream != NULL);
    ethernet_print(stream, &ev);
    ipv4_print(stream, &iv);
    udp_print(stream, &uv);
    net_hexdump(stream, hello_frame, sizeof hello_frame);
    net_hexdump(stream, NULL, 0);
    memcpy(udp, hello_frame + 34, 8);
    net_write_be16(udp + 4, 8);
    net_write_be16(udp + 6, 0);
    CHECK(udp_unpack(udp, 8, ip_cfg.src_ip, ip_cfg.dst_ip, &uv) == NET_OK);
    udp_print(stream, &uv);
    CHECK(fflush(stream) == 0);
    CHECK(fseek(stream, 0, SEEK_SET) == 0);
    count = fread(text, 1, sizeof text - 1, stream);
    CHECK(!ferror(stream));
    text[count] = '\0';
    CHECK(strstr(text, "Ethernet II frame:") != NULL);
    CHECK(strstr(text, "IPv4 datagram:") != NULL);
    CHECK(strstr(text, "DSCP (6 bits):  0 (default forwarding treatment)") != NULL);
    CHECK(strstr(text, "ECN (2 bits):   0 (Explicit Congestion Notification): Not-ECT") != NULL);
    CHECK(strstr(text, "Header Checksum:  0xa529 (verified") != NULL);
    CHECK(strstr(text, "UDP datagram:") != NULL);
    CHECK(strstr(text, "hello") != NULL);
    CHECK(strstr(text, "not enabled; not verified") != NULL);
    CHECK(fclose(stream) == 0);
    puts("PASS: UDP zero-result encoding (ffff) and field output to a file stream");
}

int main(void)
{
    test_utils();
    test_independent_fixture();
    test_nondefault_fields_and_binary_output();
    test_round_trips();
    test_invalid_ipv4();
    test_invalid_ethernet_udp();
    test_pack_errors();
    test_zero_checksum_and_prints();
    printf("All tests passed (%u checks).\n", checks);
    return EXIT_SUCCESS;
}
