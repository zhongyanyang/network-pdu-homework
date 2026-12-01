#include "net_pdu.h"

#include <string.h>

net_status_t ethernet_pack(const ethernet_config_t *cfg,
                           const uint8_t *ipv4_packet, size_t ipv4_packet_len,
                           uint8_t *out, size_t capacity, size_t *out_len)
{
    size_t data_len;
    size_t frame_len;
    uint32_t fcs;

    if (out_len != NULL) {
        *out_len = 0;
    }
    if (cfg == NULL || ipv4_packet == NULL || out == NULL || out_len == NULL) {
        return NET_ERR_ARGUMENT;
    }
    if (ipv4_packet_len < NET_IPV4_HEADER_LEN ||
        ipv4_packet_len > NET_ETH_MAX_DATA_LEN) {
        return NET_ERR_LENGTH;
    }
    data_len = ipv4_packet_len < NET_ETH_MIN_DATA_LEN
                   ? NET_ETH_MIN_DATA_LEN : ipv4_packet_len;
    frame_len = NET_ETH_HEADER_LEN + data_len + NET_ETH_FCS_LEN;
    if (capacity < frame_len) {
        return NET_ERR_CAPACITY;
    }

    /* Ethernet II: destination(6), source(6), EtherType(2), data, FCS. */
    memcpy(out, cfg->dst_mac, NET_MAC_LEN);
    memcpy(out + NET_MAC_LEN, cfg->src_mac, NET_MAC_LEN);
    net_write_be16(out + 12, NET_ETH_TYPE_IPV4);
    memcpy(out + NET_ETH_HEADER_LEN, ipv4_packet, ipv4_packet_len);
    /* Padding belongs to Ethernet, so do not change IPv4/UDP lengths. */
    memset(out + NET_ETH_HEADER_LEN + ipv4_packet_len, 0,
           data_len - ipv4_packet_len);
    fcs = net_crc32(out, frame_len - NET_ETH_FCS_LEN);
    net_write_le32(out + frame_len - NET_ETH_FCS_LEN, fcs);

    *out_len = frame_len;
    return NET_OK;
}
