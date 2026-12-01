#include "net_pdu.h"

#include <string.h>

net_status_t udp_pack(const udp_config_t *cfg,
                      const uint8_t *payload, size_t payload_len,
                      uint8_t *out, size_t capacity, size_t *out_len)
{
    uint8_t checksum_input[12 + NET_UDP_HEADER_LEN + NET_UDP_MAX_DATA_LEN];
    size_t udp_len;
    uint16_t checksum;

    if (out_len != NULL) {
        *out_len = 0;
    }
    if (cfg == NULL || out == NULL || out_len == NULL ||
        (payload == NULL && payload_len != 0)) {
        return NET_ERR_ARGUMENT;
    }
    /* Check before adding the header, including for SIZE_MAX inputs. */
    if (payload_len > NET_UDP_MAX_DATA_LEN) {
        return NET_ERR_LENGTH;
    }
    udp_len = NET_UDP_HEADER_LEN + payload_len;
    if (capacity < udp_len) {
        return NET_ERR_CAPACITY;
    }

    net_write_be16(out, cfg->src_port);
    net_write_be16(out + 2, cfg->dst_port);
    net_write_be16(out + 4, (uint16_t)udp_len);
    net_write_be16(out + 6, 0);
    if (payload_len != 0) {
        memcpy(out + NET_UDP_HEADER_LEN, payload, payload_len);
    }

    /* The 12-byte pseudo-header is for checksum calculation only. */
    memcpy(checksum_input, cfg->src_ip, NET_IPV4_ADDR_LEN);
    memcpy(checksum_input + 4, cfg->dst_ip, NET_IPV4_ADDR_LEN);
    checksum_input[8] = 0;
    checksum_input[9] = NET_IP_PROTOCOL_UDP;
    net_write_be16(checksum_input + 10, (uint16_t)udp_len);
    memcpy(checksum_input + 12, out, udp_len);
    checksum = net_checksum16(checksum_input, 12 + udp_len);
    /* Zero in the field means omitted; an actual zero result uses ffff. */
    net_write_be16(out + 6, checksum == 0 ? 0xffffu : checksum);

    *out_len = udp_len;
    return NET_OK;
}
