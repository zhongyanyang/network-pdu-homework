#include "net_pdu.h"

#include <string.h>

net_status_t ipv4_unpack(const uint8_t *packet, size_t available_len,
                         ipv4_view_t *view)
{
    ipv4_view_t parsed = {0};
    uint16_t flags_offset;

    if (view != NULL) {
        memset(view, 0, sizeof *view);
    }
    if (packet == NULL || view == NULL) {
        return NET_ERR_ARGUMENT;
    }
    if (available_len < NET_IPV4_HEADER_LEN) {
        return NET_ERR_LENGTH;
    }
    parsed.version = (uint8_t)(packet[0] >> 4);
    parsed.ihl = (uint8_t)(packet[0] & 0x0fu);
    if (parsed.version != 4) {
        return NET_ERR_UNSUPPORTED;
    }
    if (parsed.ihl < 5) {
        return NET_ERR_FORMAT;
    }
    parsed.header_len = (size_t)parsed.ihl * 4;
    parsed.total_length = net_read_be16(packet + 2);
    if (parsed.header_len > available_len ||
        parsed.total_length < parsed.header_len ||
        parsed.total_length > available_len ||
        parsed.total_length > NET_ETH_MAX_DATA_LEN) {
        return NET_ERR_LENGTH;
    }
    if (parsed.ihl != 5) {
        return NET_ERR_UNSUPPORTED;
    }

    flags_offset = net_read_be16(packet + 6);
    parsed.flags = (uint8_t)(flags_offset >> 13);
    parsed.fragment_offset = (uint16_t)(flags_offset & 0x1fffu);
    if ((parsed.flags & 4u) != 0) {
        return NET_ERR_FORMAT;
    }
    if ((parsed.flags & 1u) != 0 || parsed.fragment_offset != 0) {
        return NET_ERR_UNSUPPORTED;
    }
    parsed.protocol = packet[9];
    if (parsed.protocol != NET_IP_PROTOCOL_UDP) {
        return NET_ERR_UNSUPPORTED;
    }
    if (net_checksum16(packet, parsed.header_len) != 0) {
        return NET_ERR_CHECKSUM;
    }

    parsed.tos = packet[1];
    parsed.identification = net_read_be16(packet + 4);
    parsed.ttl = packet[8];
    parsed.header_checksum = net_read_be16(packet + 10);
    parsed.checksum_check = NET_CHECK_VALID;
    memcpy(parsed.src_ip, packet + 12, NET_IPV4_ADDR_LEN);
    memcpy(parsed.dst_ip, packet + 16, NET_IPV4_ADDR_LEN);
    parsed.payload = packet + parsed.header_len;
    /* Total Length, not available_len, excludes link-layer padding. */
    parsed.payload_len = parsed.total_length - parsed.header_len;
    parsed.trailing_len = available_len - parsed.total_length;
    *view = parsed;
    return NET_OK;
}

static void print_ip(FILE *stream, const uint8_t ip[NET_IPV4_ADDR_LEN])
{
    fprintf(stream, "%u.%u.%u.%u", (unsigned)ip[0], (unsigned)ip[1],
            (unsigned)ip[2], (unsigned)ip[3]);
}

void ipv4_print(FILE *stream, const ipv4_view_t *view)
{
    static const char *const ecn_meanings[] = {
        "Not-ECT (packet does not use ECN)",
        "ECT(1) (ECN-capable packet)",
        "ECT(0) (ECN-capable packet)",
        "CE (congestion experienced)"
    };
    unsigned dscp, ecn;

    if (stream == NULL || view == NULL) {
        return;
    }
    dscp = (unsigned)(view->tos >> 2);
    ecn = (unsigned)(view->tos & 3u);
    fprintf(stream, "IPv4 datagram:\n");
    fprintf(stream, "  Version:          %u (Internet Protocol version 4)\n",
            (unsigned)view->version);
    fprintf(stream, "  IHL:              %u words = %zu bytes (header length)\n",
            (unsigned)view->ihl, view->header_len);
    fprintf(stream, "  TOS/DS:           0x%02x (DSCP and ECN)\n",
            (unsigned)view->tos);
    fprintf(stream, "    DSCP (6 bits):  %u (%s)\n", dscp,
            dscp == 0 ? "default forwarding treatment"
                      : "code point for forwarding treatment");
    fprintf(stream, "    ECN (2 bits):   %u (Explicit Congestion Notification): %s\n",
            ecn, ecn_meanings[ecn]);
    fprintf(stream, "  Total Length:     %u bytes (IPv4 header plus payload)\n",
            (unsigned)view->total_length);
    fprintf(stream, "  Identification:   0x%04x (%u, used to match fragments for reassembly)\n",
            (unsigned)view->identification, (unsigned)view->identification);
    fprintf(stream, "  Reserved flag:    %u (must be zero)\n",
            (unsigned)((view->flags >> 2) & 1u));
    fprintf(stream, "  DF flag:          %u (%s)\n",
            (unsigned)((view->flags >> 1) & 1u),
            (view->flags & 2u) ? "do not fragment" : "fragmentation allowed");
    fprintf(stream, "  MF flag:          %u (%s)\n",
            (unsigned)(view->flags & 1u),
            (view->flags & 1u) ? "more fragments follow" : "no more fragments");
    fprintf(stream, "  Fragment Offset:  %u units = %u bytes "
                    "(8-byte units, position in original IP payload)\n",
            (unsigned)view->fragment_offset,
            (unsigned)view->fragment_offset * 8u);
    fprintf(stream, "  TTL:              %u (%s)\n", (unsigned)view->ttl,
            view->ttl == 0 ? "expired; no forwarding in this program"
                           : "time to live; not decremented during parsing");
    fprintf(stream, "  Protocol:         %u (UDP)\n", (unsigned)view->protocol);
    fprintf(stream, "  Header Checksum:  0x%04x (%s; IPv4 header only)\n",
            (unsigned)view->header_checksum,
            view->checksum_check == NET_CHECK_VALID ? "verified" : "not verified");
    fprintf(stream, "  Source IP:        ");
    print_ip(stream, view->src_ip);
    fprintf(stream, " (sender's network-layer address)\n  Destination IP:   ");
    print_ip(stream, view->dst_ip);
    fprintf(stream, " (receiver's network-layer address)\n");
    fprintf(stream, "  Options:          none (fixed 20-byte header)\n");
    fprintf(stream, "  Payload:          %zu bytes (UDP datagram)\n", view->payload_len);
    fprintf(stream, "  Trailing bytes:   %zu (outside IP Total Length; Ethernet padding)\n",
            view->trailing_len);
}
