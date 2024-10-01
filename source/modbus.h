#ifndef _MODBUS_H_
#define _MODBUS_H_

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define MODBUS_READ_HOLDING_REGS        0x03
#define MODBUS_WRITE_HOLDING_REG        0x06
#define MODBUS_ADU_WITHOUT_CRC_SIZE     6
#define MODBUS_ADU_LEN                  8

#define MODBUS_SLAVE_ID                 0
#define MODBUS_FUNC_CODE                1

#define MODBUS_DATA_NUM                 2
#define MODBUS_DATA_BYTE                3

#define MODBUS_EXCEPT_CODE              2
#define MODBUS_EXCEPT_CRC               3

#define MODBUS_TRANSACTION_ID           0
#define MODBUS_PROTOCOL_ID              2
#define MODBUS_MESSAGE_LENGHT           4

#define MODBUS_TCP_MBAP_HEADER          6

typedef enum modbus_slave_error {
    NO_RESPONSE = 0x00,
    ILLEGAL_FUNCTION = 0x01,
    ILLEGAL_DATA_ADDRESS = 0x02,
    ILLEGAL_DATA_VALUE = 0x03,
    SLAVE_DEVICE_FAILURE = 0x04,
    ACKNOWLEDGE = 0x05,
    SLAVE_DEVICE_BUSY = 0x06,
    NEGATIVE_ACKNOWLEDGE = 0x07,
    MEMORY_PARITY_ERROR = 0x08,
    GATEWAY_PATH_UNAVAILABLE = 0x0A,
    GATEWAY_FAILED_DEVICE = 0x0B
} modbus_slave_error_t;

typedef enum modbus_status {
    MODBUS_OK,
    MODBUS_SLAVE_ID_ERROR,
    MODBUS_FUNC_CODE_ERROR,
    MODBUS_REG_ADDR_ERROR,
    MODBUS_REG_NUM_ERROR,
    MODBUS_CRC_ERROR
} modbus_status_t;

struct modbus_rtu {
    uint8_t slave_id;
    uint8_t func_code;
    uint16_t reg_addr;
    union {
        uint16_t reg_num;
        uint16_t reg_val;
    };
    uint16_t crc;
} __attribute__((packed));

struct modbus_tcp {
    uint16_t trans_id;
    uint16_t proto_id;
    uint16_t lenght;
    uint8_t unit_id;
    uint8_t func_code;
    uint16_t reg_addr;
    union {
        uint16_t reg_num;
        uint16_t reg_val;
    };
} __attribute__((packed));

typedef struct modbus_settings {
    uint8_t slave_id;
    uint8_t func_code[2];
    uint16_t reg_addr_start;
    uint16_t reg_num_max;
} modbus_settings_t;

typedef struct modbus_data {
    uint8_t *rx;
    uint8_t *tx;
    modbus_status_t stat;
    modbus_slave_error_t err;
    uint16_t *data;
} modbus_data_t;

void modbus_rtu_read(uint32_t port, modbus_data_t *mbd);
uint32_t modbus_rtu_response(modbus_data_t *mbd, void (*set_callback)(uint16_t reg, uint16_t val));
void modbus_tcp_read(modbus_data_t *mbd);
uint32_t modbus_tcp_response(modbus_data_t *mbd, void (*set_callback)(uint16_t reg, uint16_t val));
void modbus_set_slave_id(uint32_t port, uint8_t id);
void modbus_tcp_rtu(modbus_data_t *tcp, modbus_data_t *rtu, uint32_t *len);
bool modbus_crc_check(modbus_data_t *rtu, uint32_t *len);
void modbus_crc_error(modbus_data_t *rtu, uint32_t *len);
void modbus_slave_timeout(modbus_data_t *rtu, uint32_t *len);
void modbus_rtu_tcp(modbus_data_t *tcp, modbus_data_t *rtu, uint32_t *len);
uint32_t modbus_rtu_master_request(uint8_t id, uint16_t s_addr, uint16_t num, modbus_data_t *rtu);
int modbus_rtu_master_response(modbus_data_t *rtu);
uint32_t modbus_rtu_master_output(uint8_t id, uint16_t s_addr, uint16_t val, modbus_data_t *rtu);
void modbus_set_register(uint16_t reg, uint16_t val);
void modbus_get_registers(uint16_t *data);

#endif /* _MODBUS_H_ */
