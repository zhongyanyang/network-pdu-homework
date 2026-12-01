#include "net_pdu.h"

#include <string.h>

net_status_t ipv4_pack(const ipv4_config_t *cfg,
                       const uint8_t *udp_packet, size_t udp_packet_len,
                       uint8_t *out, size_t capacity, size_t *out_len)
{
    size_t total_len;

    if (out_len != NULL) {
        *out_len = 0;
    }
    if (cfg == NULL || udp_packet == NULL || out == NULL || out_len == NULL ||
        cfg->ttl == 0 || cfg->dont_fragment > 1) {
        return NET_ERR_ARGUMENT;
    }
    if (udp_packet_len < NET_UDP_HEADER_LEN ||
        udp_packet_len > NET_UDP_HEADER_LEN + NET_UDP_MAX_DATA_LEN) {
        return NET_ERR_LENGTH;
    }
    total_len = NET_IPV4_HEADER_LEN + udp_packet_len;
    if (capacity < total_len) {
        return NET_ERR_CAPACITY;
    }

    out[0] = 0x45; /* Version 4, IHL 5 (20 bytes). */
    out[1] = cfg->tos;
    net_write_be16(out + 2, (uint16_t)total_len);
    net_write_be16(out + 4, cfg->identification);
    net_write_be16(out + 6, cfg->dont_fragment ? 0x4000u : 0u);
    out[8] = cfg->ttl;
    out[9] = NET_IP_PROTOCOL_UDP;
    net_write_be16(out + 10, 0);
    memcpy(out + 12, cfg->src_ip, NET_IPV4_ADDR_LEN);
    memcpy(out + 16, cfg->dst_ip, NET_IPV4_ADDR_LEN);
    net_write_be16(out + 10, net_checksum16(out, NET_IPV4_HEADER_LEN));
    memcpy(out + NET_IPV4_HEADER_LEN, udp_packet, udp_packet_len);

    *out_len = total_len;
    return NET_OK;
}
