#ifndef _SETTINGS_H_
#define _SETTINGS_H_

#include <stdint.h>
#include "fsl_common.h"
#include "fsl_phyrtl8306.h"
#include "fsl_phyksz8081.h"

#define IP_ADDRSTRLEN       16
#define MAC_ADDRSTRLEN      20
#define MIN_BUF_SIZE        8

#define FLASH_AREA_SETTINGS_ADDR    0x00300000
#define FLASH_AREA_CALIBR_ADDR      0x00301000
#define FLASH_AREA_IDENTITY_ADDR    0x00302000
#define FLASH_AREA_CHARGE_ADDR      0x00303000

#define DEVICE_NAME         "IMPULS-2"
#define HARDWARE_VER        "2.4"
#define SOFTWARE_VER        "2.1"

#define DEFAULT_IP_ADDR     "192.168.60.1"
#define DEFAULT_NETMASK     "255.255.255.0"
#define DEFAULT_GATEWAY     "192.168.60.254"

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
    char hw_ver[MIN_BUF_SIZE];
    char sn[MIN_BUF_SIZE];
} info_t;//size = 16 bytes

typedef struct network_struct {
    char ip_addr[IP_ADDRSTRLEN];
    char ip_mask[IP_ADDRSTRLEN];
    char ip_gtw[IP_ADDRSTRLEN];
    char mac[MAC_ADDRSTRLEN];
} network_t;//size = 68 bytes

typedef struct serial_struct {
    uint32_t baudrate;
    uint16_t databits;
    uint16_t stopbits;
    parity_e parity;
} serial_t;//size = 12 bytes

typedef struct gateway_struct {
    mode_e mode;
    uint16_t port;
    uint16_t timeout;
    uint16_t response;
    uint16_t id;
} gateway_t;//size = 8 bytes

typedef struct settings_struct {
    info_t info;
    network_t network;
    serial_t serial[2];
    gateway_t gateway[2];
    rtl_set_t rtl[3];
} settings_t;

typedef struct calibr_struct {
    float capacity;
    bool is_active;
} calibr_t;//size = 5 bytes

typedef struct identity_struct {
    uint16_t hw[2];
    uint16_t sn;
    uint8_t mac[2];
} identity_t;//size = 8 bytes

typedef struct charge_struct {
    uint16_t key;
    uint16_t level;
    uint32_t addr;
} charge_t;//size = 8 bytes

extern settings_t settings;
extern calibr_t calibr;
extern identity_t identity;
extern charge_t charge;

void settings_init(settings_t *settings);
int settings_save(settings_t *settings);
int settings_calibr_save(calibr_t *calibr);
int settings_identity_save(identity_t *identity);
int settings_reset(void);
void settings_identity_settings(identity_t *identity, settings_t *settings);
int settings_set_mac_address(uint8_t (*macAddr)[6]);
int settings_charge_save(charge_t *charge);

#endif /* _SETTINGS_H_ */
