#include "net_pdu.h"

uint16_t net_read_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

void net_write_be16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

uint32_t net_read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void net_write_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

uint16_t net_checksum16(const uint8_t *data, size_t len)
{
    uint32_t sum = 0;

    while (len >= 2) {
        sum += net_read_be16(data);
        /* Fold each word so even very large inputs cannot overflow sum. */
        sum = (sum & 0xffffu) + (sum >> 16);
        data += 2;
        len -= 2;
    }
    if (len != 0) {
        sum += (uint32_t)data[0] << 8;
    }
    while (sum >> 16) {
        sum = (sum & 0xffffu) + (sum >> 16);
    }
    return (uint16_t)(~sum & 0xffffu);
}

uint32_t net_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = UINT32_C(0xffffffff);
    size_t i;
    unsigned bit;

    for (i = 0; i < len; ++i) {
        crc ^= data[i];
        for (bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xedb88320) : 0u);
        }
    }
    return crc ^ UINT32_C(0xffffffff);
}

const char *net_status_string(net_status_t status)
{
    switch (status) {
    case NET_OK: return "success";
    case NET_ERR_ARGUMENT: return "invalid argument or configuration";
    case NET_ERR_CAPACITY: return "output buffer too small";
    case NET_ERR_LENGTH: return "invalid or truncated PDU length";
    case NET_ERR_UNSUPPORTED: return "unsupported protocol, options or fragments";
    case NET_ERR_CHECKSUM: return "checksum verification failed";
    case NET_ERR_FORMAT: return "malformed header field";
    default: return "unknown status";
    }
}

void net_hexdump(FILE *stream, const uint8_t *data, size_t len)
{
    size_t offset = 0;

    if (stream == NULL || (data == NULL && len != 0)) {
        return;
    }
    if (len == 0) {
        fputs("(empty)\n", stream);
    }
    while (offset < len) {
        size_t count = len - offset < 16 ? len - offset : 16;
        size_t i;
        fprintf(stream, "%04zx  ", offset);
        for (i = 0; i < 16; ++i) {
            if (i < count) {
                fprintf(stream, "%02x ", (unsigned)data[offset + i]);
            } else {
                fputs("   ", stream);
            }
        }
        fputs(" |", stream);
        for (i = 0; i < count; ++i) {
            uint8_t byte = data[offset + i];
            fputc(byte >= 0x20 && byte <= 0x7e ? byte : '.', stream);
        }
        fputs("|\n", stream);
        offset += count;
    }
}
