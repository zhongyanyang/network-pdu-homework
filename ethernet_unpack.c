#include "net_pdu.h"

#include <string.h>

net_status_t ethernet_unpack(const uint8_t *frame, size_t frame_len,
                             ethernet_view_t *view)
{
    ethernet_view_t parsed = {0};
    uint32_t expected_fcs;

    if (view != NULL) {
        memset(view, 0, sizeof *view);
    }
    if (frame == NULL || view == NULL) {
        return NET_ERR_ARGUMENT;
    }
    if (frame_len < NET_ETH_MIN_FRAME_LEN ||
        frame_len > NET_ETH_MAX_FRAME_LEN) {
        return NET_ERR_LENGTH;
    }

    parsed.data_len = frame_len - NET_ETH_HEADER_LEN - NET_ETH_FCS_LEN;
    if (parsed.data_len < NET_ETH_MIN_DATA_LEN ||
        parsed.data_len > NET_ETH_MAX_DATA_LEN) {
        return NET_ERR_LENGTH;
    }
    parsed.ether_type = net_read_be16(frame + 12);
    if (parsed.ether_type != NET_ETH_TYPE_IPV4) {
        return NET_ERR_UNSUPPORTED;
    }

    parsed.fcs = net_read_le32(frame + frame_len - NET_ETH_FCS_LEN);
    expected_fcs = net_crc32(frame, frame_len - NET_ETH_FCS_LEN);
    if (parsed.fcs != expected_fcs) {
        return NET_ERR_CHECKSUM;
    }

    memcpy(parsed.dst_mac, frame, NET_MAC_LEN);
    memcpy(parsed.src_mac, frame + NET_MAC_LEN, NET_MAC_LEN);
    parsed.data = frame + NET_ETH_HEADER_LEN;
    parsed.fcs_check = NET_CHECK_VALID;
    parsed.frame_len = frame_len;
    *view = parsed;
    return NET_OK;
}

static void print_mac(FILE *stream, const uint8_t mac[NET_MAC_LEN])
{
    size_t i;
    for (i = 0; i < NET_MAC_LEN; ++i) {
        fprintf(stream, "%s%02x", i == 0 ? "" : ":", (unsigned)mac[i]);
    }
}

void ethernet_print(FILE *stream, const ethernet_view_t *view)
{
    if (stream == NULL || view == NULL) {
        return;
    }
    fprintf(stream, "Ethernet II frame:\n");
    fprintf(stream, "  Destination MAC: ");
    print_mac(stream, view->dst_mac);
    fprintf(stream, " (receiver's link-layer address)\n");
    fprintf(stream, "  Source MAC:      ");
    print_mac(stream, view->src_mac);
    fprintf(stream, " (sender's link-layer address)\n");
    fprintf(stream, "  EtherType:       0x%04x (IPv4 payload)\n",
            (unsigned)view->ether_type);
    fprintf(stream, "  Data field:      %zu bytes (IPv4 packet plus any Ethernet padding)\n",
            view->data_len);
    fprintf(stream, "  Frame length:    %zu bytes (14-byte header, data, 4-byte FCS; no preamble)\n",
            view->frame_len);
    fprintf(stream, "  FCS:             0x%08x (%s; CRC-32 over header and data)\n",
            (unsigned)view->fcs,
            view->fcs_check == NET_CHECK_VALID ? "verified" : "not verified");
}
