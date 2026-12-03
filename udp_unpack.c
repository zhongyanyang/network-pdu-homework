#include "net_pdu.h"

#include <string.h>

net_status_t udp_unpack(const uint8_t *packet, size_t packet_len,
                        const uint8_t src_ip[NET_IPV4_ADDR_LEN],
                        const uint8_t dst_ip[NET_IPV4_ADDR_LEN],
                        udp_view_t *view)
{
    udp_view_t parsed = {0};
    uint8_t checksum_input[12 + NET_UDP_HEADER_LEN + NET_UDP_MAX_DATA_LEN];

    if (view != NULL) {
        memset(view, 0, sizeof *view);
    }
    if (packet == NULL || src_ip == NULL || dst_ip == NULL || view == NULL) {
        return NET_ERR_ARGUMENT;
    }
    if (packet_len < NET_UDP_HEADER_LEN ||
        packet_len > NET_UDP_HEADER_LEN + NET_UDP_MAX_DATA_LEN) {
        return NET_ERR_LENGTH;
    }

    parsed.length = net_read_be16(packet + 4);
    if (parsed.length != packet_len) {
        return NET_ERR_LENGTH;
    }
    parsed.checksum = net_read_be16(packet + 6);
    if (parsed.checksum == 0) {
        parsed.checksum_check = NET_CHECK_OMITTED;
    } else {
        /* The pseudo-header participates in checksum validation only. */
        memcpy(checksum_input, src_ip, NET_IPV4_ADDR_LEN);
        memcpy(checksum_input + 4, dst_ip, NET_IPV4_ADDR_LEN);
        checksum_input[8] = 0;
        checksum_input[9] = NET_IP_PROTOCOL_UDP;
        net_write_be16(checksum_input + 10, (uint16_t)packet_len);
        memcpy(checksum_input + 12, packet, packet_len);
        if (net_checksum16(checksum_input, 12 + packet_len) != 0) {
            return NET_ERR_CHECKSUM;
        }
        parsed.checksum_check = NET_CHECK_VALID;
    }

    parsed.src_port = net_read_be16(packet);
    parsed.dst_port = net_read_be16(packet + 2);
    parsed.payload = packet + NET_UDP_HEADER_LEN;
    parsed.payload_len = packet_len - NET_UDP_HEADER_LEN;
    *view = parsed;
    return NET_OK;
}

void udp_print(FILE *stream, const udp_view_t *view)
{
    size_t i;

    if (stream == NULL || view == NULL) {
        return;
    }
    fprintf(stream, "UDP datagram:\n");
    fprintf(stream, "  Source port:      %u (%s)\n",
            (unsigned)view->src_port,
            view->src_port == 0 ? "source port omitted"
                                : "sending application endpoint");
    fprintf(stream, "  Destination port: %u (receiving application endpoint)\n",
            (unsigned)view->dst_port);
    fprintf(stream, "  Length:           %u bytes (8-byte header plus application data)\n",
            (unsigned)view->length);
    if (view->checksum_check == NET_CHECK_OMITTED) {
        fprintf(stream, "  Checksum:         0x%04x (not enabled; not verified)\n",
                (unsigned)view->checksum);
    } else {
        fprintf(stream, "  Checksum:         0x%04x (%s; includes IPv4 pseudo-header)\n",
                (unsigned)view->checksum,
                view->checksum_check == NET_CHECK_VALID ? "verified" : "not verified");
    }
    fprintf(stream, "  Application data: %zu bytes\n", view->payload_len);
    fprintf(stream, "  Payload hex:      ");
    for (i = 0; i < view->payload_len; ++i) {
        fprintf(stream, "%s%02x", i == 0 ? "" : " ",
                (unsigned)view->payload[i]);
    }
    fprintf(stream, "\n  Payload text:     ");
    for (i = 0; i < view->payload_len; ++i) {
        unsigned char byte = view->payload[i];
        fputc(byte >= 0x20 && byte <= 0x7e ? byte : '.', stream);
    }
    fputc('\n', stream);
}
