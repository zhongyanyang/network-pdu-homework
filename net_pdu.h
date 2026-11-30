#ifndef NET_PDU_H
#define NET_PDU_H

/* Interface contract v1.0: C99, Ethernet II + IPv4 + UDP, offline only.
 * Structs below are API objects, NEVER wire layouts. See INTERFACES.md.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NET_MAC_LEN             6u
#define NET_IPV4_ADDR_LEN       4u
#define NET_ETH_HEADER_LEN     14u
#define NET_ETH_FCS_LEN         4u
#define NET_ETH_MIN_DATA_LEN   46u
#define NET_ETH_MAX_DATA_LEN 1500u
#define NET_ETH_MIN_FRAME_LEN  64u
#define NET_ETH_MAX_FRAME_LEN 1518u
#define NET_IPV4_HEADER_LEN    20u
#define NET_UDP_HEADER_LEN      8u
#define NET_UDP_MAX_DATA_LEN 1472u
#define NET_ETH_TYPE_IPV4    0x0800u
#define NET_IP_PROTOCOL_UDP    17u

typedef enum {
    NET_OK = 0,
    NET_ERR_ARGUMENT = -1,    /* NULL required argument, invalid config */
    NET_ERR_CAPACITY = -2,    /* destination buffer too small */
    NET_ERR_LENGTH = -3,      /* truncated/inconsistent/oversized PDU */
    NET_ERR_UNSUPPORTED = -4, /* other protocol, options or fragments */
    NET_ERR_CHECKSUM = -5,    /* Ethernet FCS, IPv4 or UDP checksum error */
    NET_ERR_FORMAT = -6       /* malformed field, e.g. IPv4 reserved flag */
} net_status_t;

typedef enum {
    NET_CHECK_NOT_CHECKED = 0,
    NET_CHECK_VALID = 1,
    NET_CHECK_OMITTED = 2      /* legal zero UDP checksum in IPv4 */
} net_check_t;

typedef struct {
    uint8_t src_mac[NET_MAC_LEN];
    uint8_t dst_mac[NET_MAC_LEN];
} ethernet_config_t;

typedef struct {
    uint8_t src_ip[NET_IPV4_ADDR_LEN];
    uint8_t dst_ip[NET_IPV4_ADDR_LEN];
    uint16_t identification;
    uint8_t ttl;               /* pack requires 1..255 */
    uint8_t tos;               /* raw DS/TOS octet; example uses zero */
    uint8_t dont_fragment;     /* 0 or 1; MF=0, fragment offset=0 */
} ipv4_config_t;

typedef struct {
    uint16_t src_port;
    uint16_t dst_port;
    uint8_t src_ip[NET_IPV4_ADDR_LEN]; /* IPv4 pseudo-header only */
    uint8_t dst_ip[NET_IPV4_ADDR_LEN]; /* must match ipv4_config_t */
} udp_config_t;

typedef struct {
    uint8_t dst_mac[NET_MAC_LEN];
    uint8_t src_mac[NET_MAC_LEN];
    uint16_t ether_type;
    const uint8_t *data;       /* BORROWED; includes Ethernet padding */
    size_t data_len;           /* excludes Ethernet header and FCS */
    uint32_t fcs;              /* reflected CRC-32 numeric result */
    net_check_t fcs_check;
    size_t frame_len;          /* includes FCS; excludes preamble/SFD */
} ethernet_view_t;

typedef struct {
    uint8_t version;
    uint8_t ihl;               /* unit: 32-bit words, always 5 in v1 */
    uint8_t tos;
    uint16_t total_length;
    uint16_t identification;
    uint8_t flags;             /* bit2=reserved, bit1=DF, bit0=MF */
    uint16_t fragment_offset;  /* unit: 8 bytes; always 0 in v1 */
    uint8_t ttl;
    uint8_t protocol;
    uint16_t header_checksum;
    net_check_t checksum_check;
    uint8_t src_ip[NET_IPV4_ADDR_LEN];
    uint8_t dst_ip[NET_IPV4_ADDR_LEN];
    const uint8_t *payload;    /* BORROWED; excludes Ethernet padding */
    size_t payload_len;
    size_t header_len;         /* bytes, always 20 in v1 */
    size_t trailing_len;       /* bytes after total_length; L2 padding */
} ipv4_view_t;

typedef struct {
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t length;
    uint16_t checksum;
    net_check_t checksum_check; /* VALID or OMITTED on success */
    const uint8_t *payload;     /* BORROWED; binary data, not a C string */
    size_t payload_len;
} udp_view_t;

/* PACK: caller owns out; input and output must not overlap.
 * All lengths are bytes. cfg/out/out_len are required.
 * payload may be NULL iff payload_len==0 (UDP only in this profile).
 * On entry: set *out_len=0 when out_len!=NULL. On success: exact length.
 * On failure: out contents are unspecified; never read/send them.
 */

/* A (repository initiator): writes header, zero padding, and 4-byte FCS.
 * ipv4_packet_len: 20..1500; caller guarantees an IPv4 packet.
 */
net_status_t ethernet_pack(const ethernet_config_t *cfg,
                           const uint8_t *ipv4_packet, size_t ipv4_packet_len,
                           uint8_t *out, size_t capacity, size_t *out_len);

/* B (partner): IPv4 version=4, IHL=5, protocol=17; checksum auto-generated.
 * udp_packet_len: 8..1480; caller guarantees a UDP datagram.
 */
net_status_t ipv4_pack(const ipv4_config_t *cfg,
                       const uint8_t *udp_packet, size_t udp_packet_len,
                       uint8_t *out, size_t capacity, size_t *out_len);

/* A: payload_len 0..1472; always generate UDP checksum, including
 * IPv4 pseudo-header. Calculated zero must be encoded as 0xffff.
 */
net_status_t udp_pack(const udp_config_t *cfg,
                      const uint8_t *payload, size_t payload_len,
                      uint8_t *out, size_t capacity, size_t *out_len);

/* UNPACK: packet/view required. Does not modify input or allocate memory.
 * Zero *view before validation when view!=NULL. On any failure, leave
 * *view all-zero (parse into a local temporary and commit on success).
 * On success view pointers borrow packet storage; do not free them.
 * Each function parses ONLY its own layer; main coordinates the calls.
 */

/* B: frame_len includes the required FCS. Check 64..1518, FCS
 * and EtherType=0x0800. data includes any L2 padding.
 */
net_status_t ethernet_unpack(const uint8_t *frame, size_t frame_len,
                             ethernet_view_t *view);

/* A: available_len may include L2 padding. Check total_length <=
 * available_len and <=1500; payload_len=total_length-header_len.
 * Validate version/IHL/flags/protocol/header checksum; reject fragments.
 */
net_status_t ipv4_unpack(const uint8_t *packet, size_t available_len,
                         ipv4_view_t *view);

/* B: src_ip/dst_ip come from the SUCCESSFUL ipv4_unpack view.
 * Require UDP length == packet_len (strict local profile).
 * Check pseudo-header checksum unless field is zero (OMITTED).
 */
net_status_t udp_unpack(const uint8_t *packet, size_t packet_len,
                        const uint8_t src_ip[NET_IPV4_ADDR_LEN],
                        const uint8_t dst_ip[NET_IPV4_ADDR_LEN],
                        udp_view_t *view);

/* Implemented by each layer's UNPACK owner. Read-only output to stream;
 * stream and view must be non-NULL; view must come from NET_OK.
 * Explain every header field and checksum state; see INTERFACES.md.
 */
void ethernet_print(FILE *stream, const ethernet_view_t *view);
void ipv4_print(FILE *stream, const ipv4_view_t *view);
void udp_print(FILE *stream, const udp_view_t *view);

/* Shared net_utils.c, initial owner: A. These are declarations only.
 * read/write helpers require at least 2 or 4 accessible bytes.
 */
uint16_t net_read_be16(const uint8_t *p);
void net_write_be16(uint8_t *p, uint16_t value);
uint32_t net_read_le32(const uint8_t *p);
void net_write_le32(uint8_t *p, uint32_t value);

/* Internet checksum: big-endian 16-bit words, end-around carry,
 * one's complement. Odd final byte is the HIGH byte of a zero-padded
 * word; conceptual padding is NOT appended to the PDU. Return host value.
 * For generation clear the checksum field first; for validation,
 * checksum over the complete checked region must return zero.
 * data==NULL is allowed only for len==0 (result 0xffff).
 */
uint16_t net_checksum16(const uint8_t *data, size_t len);

/* Ethernet reflected CRC-32: init=0xffffffff, polynomial=0xedb88320,
 * final XOR=0xffffffff. Check: ASCII 123456789 -> 0xcbf43926.
 * FCS serializes this reflected numeric result least-significant
 * byte first using net_write_le32 (not net_write_be16).
 * data==NULL is allowed only for len==0 (result zero).
 */
uint32_t net_crc32(const uint8_t *data, size_t len);
const char *net_status_string(net_status_t status);
void net_hexdump(FILE *stream, const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif
#endif /* NET_PDU_H */
