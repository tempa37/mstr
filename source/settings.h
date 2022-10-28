#ifndef _SETTINGS_H_
#define _SETTINGS_H_

#define MAC_ADDRSTRLEN      18
#define MIN_BUF_SIZE        8

const char *parity_array[3] = {"none", "odd", "even"};
const char *mode_array[4] = {"tcprtu", "rtutcp", "rawtcp", "rtu"};

typedef enum parity_enum {
    PARITY_NONE,
    PARITY_ODD,
    PARITY_EVEN
} parity_e;

typedef enum mode_enum {
    MODE_MODBUS_TCP_RTU,
    MODE_MODBUS_RTU_TCP,
    MODE_RAW_TCP,
    MODE_MODBUS_RTU
} mode_e;

typedef struct info_struct {
    char name[MIN_BUF_SIZE * 2];
    char sw_ver[MIN_BUF_SIZE];
    char hw_ver[MIN_BUF_SIZE];
    char sn[MIN_BUF_SIZE];
} info_t;

typedef struct network_struct {
    char ip_addr[INET_ADDRSTRLEN];
    char ip_mask[INET_ADDRSTRLEN];
    char ip_gtw[INET_ADDRSTRLEN];
    char mac[MAC_ADDRSTRLEN];
} network_t;

typedef struct serial_struct {
    uint32_t baudrate;
    uint8_t databits;
    uint8_t stopbits;
    parity_e parity;
} serial_t;

typedef struct gateway_struct {
    mode_e mode;
    uint16_t port;
    uint8_t timeout;
} gateway_t;

typedef struct settings_struct {
    info_t info;
    network_t network;
    serial_t serial[2];
    gateway_t gateway[2];
} settings_t;

#endif /* _SETTINGS_H_ */
