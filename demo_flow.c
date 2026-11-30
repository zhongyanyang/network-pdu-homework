/* Call-flow example only. Implement the six modules and net_utils.c
 * before linking this program. No network access is performed.
 */
#include "net_pdu.h"
#include <string.h>

int main(void)
{
    const uint8_t message[] = {'h', 'e', 'l', 'l', 'o'};
    const uint8_t src_ip[4] = {192, 168, 1, 10};
    const uint8_t dst_ip[4] = {192, 168, 1, 20};
    uint8_t udp_packet[NET_ETH_MAX_DATA_LEN];
    uint8_t ip_packet[NET_ETH_MAX_DATA_LEN];
    uint8_t frame[NET_ETH_MAX_FRAME_LEN];
    size_t udp_len = 0, ip_len = 0, frame_len = 0;
    udp_config_t udp_cfg = {0};
    ipv4_config_t ip_cfg = {0};
    ethernet_config_t eth_cfg = {
        {0x02, 0, 0, 0, 0, 1}, /* source */
        {0x02, 0, 0, 0, 0, 2}  /* destination */
    };
    ethernet_view_t eth_view;
    ipv4_view_t ip_view;
    udp_view_t udp_view;
    net_status_t status;
    const char *stage = "configuration";

    udp_cfg.src_port = 12345;
    udp_cfg.dst_port = 8080;
    memcpy(udp_cfg.src_ip, src_ip, sizeof src_ip);
    memcpy(udp_cfg.dst_ip, dst_ip, sizeof dst_ip);
    memcpy(ip_cfg.src_ip, src_ip, sizeof src_ip);
    memcpy(ip_cfg.dst_ip, dst_ip, sizeof dst_ip);
    ip_cfg.identification = 0x1234;
    ip_cfg.ttl = 64;
    ip_cfg.tos = 0;
    ip_cfg.dont_fragment = 1;

    stage = "UDP pack";
    status = udp_pack(&udp_cfg, message, sizeof message,
                      udp_packet, sizeof udp_packet, &udp_len);
    if (status != NET_OK) goto fail;

    stage = "IPv4 pack";
    status = ipv4_pack(&ip_cfg, udp_packet, udp_len,
                       ip_packet, sizeof ip_packet, &ip_len);
    if (status != NET_OK) goto fail;

    stage = "Ethernet pack";
    status = ethernet_pack(&eth_cfg, ip_packet, ip_len,
                           frame, sizeof frame, &frame_len);
    if (status != NET_OK) goto fail;

    printf("Lengths: app=%zu UDP=%zu IPv4=%zu Ethernet=%zu (with FCS)\n",
           sizeof message, udp_len, ip_len, frame_len);
    net_hexdump(stdout, frame, frame_len);

    /* Optional file handoff: write/read these frame_len bytes in binary. */
    stage = "Ethernet unpack";
    status = ethernet_unpack(frame, frame_len, &eth_view);
    if (status != NET_OK) goto fail;
    ethernet_print(stdout, &eth_view);

    stage = "IPv4 unpack";
    status = ipv4_unpack(eth_view.data, eth_view.data_len, &ip_view);
    if (status != NET_OK) goto fail;
    ipv4_print(stdout, &ip_view);

    stage = "UDP unpack";
    status = udp_unpack(ip_view.payload, ip_view.payload_len,
                        ip_view.src_ip, ip_view.dst_ip, &udp_view);
    if (status != NET_OK) goto fail;
    udp_print(stdout, &udp_view);

    if (udp_view.payload_len != sizeof message ||
        memcmp(udp_view.payload, message, sizeof message) != 0) {
        fprintf(stderr, "FAIL: application payload differs\n");
        return 1;
    }
    puts("PASS: application payload round-trip matches exactly.");
    return 0;

fail:
    fprintf(stderr, "%s failed: %s (%d)\n",
            stage, net_status_string(status), (int)status);
    return 1;
}
