/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */

#include "modbus.h"
#include "charger.h"
#include "read_write_lock.h"
#include "fsl_gpio.h"
#include "timers.h"
#include "fsl_debug_console.h"

static modbus_settings_t mb_set = {
    .slave_id = 0x01,
    .func_code = { MODBUS_READ_HOLDING_REGS, MODBUS_WRITE_HOLDING_REG },
    .reg_addr_start = 0,
    .reg_num_max = 10
};

static uint8_t rtu_id[2] = {0x01, 0x01};
extern ReadWriteLock_t *charger_lock;

static const uint16_t crc16table[] = {
    0x0000, 0xC0C1, 0xC181, 0x0140, 0xC301, 0x03C0, 0x0280, 0xC241,
    0xC601, 0x06C0, 0x0780, 0xC741, 0x0500, 0xC5C1, 0xC481, 0x0440,
    0xCC01, 0x0CC0, 0x0D80, 0xCD41, 0x0F00, 0xCFC1, 0xCE81, 0x0E40,
    0x0A00, 0xCAC1, 0xCB81, 0x0B40, 0xC901, 0x09C0, 0x0880, 0xC841,
    0xD801, 0x18C0, 0x1980, 0xD941, 0x1B00, 0xDBC1, 0xDA81, 0x1A40,
    0x1E00, 0xDEC1, 0xDF81, 0x1F40, 0xDD01, 0x1DC0, 0x1C80, 0xDC41,
    0x1400, 0xD4C1, 0xD581, 0x1540, 0xD701, 0x17C0, 0x1680, 0xD641,
    0xD201, 0x12C0, 0x1380, 0xD341, 0x1100, 0xD1C1, 0xD081, 0x1040,
    0xF001, 0x30C0, 0x3180, 0xF141, 0x3300, 0xF3C1, 0xF281, 0x3240,
    0x3600, 0xF6C1, 0xF781, 0x3740, 0xF501, 0x35C0, 0x3480, 0xF441,
    0x3C00, 0xFCC1, 0xFD81, 0x3D40, 0xFF01, 0x3FC0, 0x3E80, 0xFE41,
    0xFA01, 0x3AC0, 0x3B80, 0xFB41, 0x3900, 0xF9C1, 0xF881, 0x3840,
    0x2800, 0xE8C1, 0xE981, 0x2940, 0xEB01, 0x2BC0, 0x2A80, 0xEA41,
    0xEE01, 0x2EC0, 0x2F80, 0xEF41, 0x2D00, 0xEDC1, 0xEC81, 0x2C40,
    0xE401, 0x24C0, 0x2580, 0xE541, 0x2700, 0xE7C1, 0xE681, 0x2640,
    0x2200, 0xE2C1, 0xE381, 0x2340, 0xE101, 0x21C0, 0x2080, 0xE041,
    0xA001, 0x60C0, 0x6180, 0xA141, 0x6300, 0xA3C1, 0xA281, 0x6240,
    0x6600, 0xA6C1, 0xA781, 0x6740, 0xA501, 0x65C0, 0x6480, 0xA441,
    0x6C00, 0xACC1, 0xAD81, 0x6D40, 0xAF01, 0x6FC0, 0x6E80, 0xAE41,
    0xAA01, 0x6AC0, 0x6B80, 0xAB41, 0x6900, 0xA9C1, 0xA881, 0x6840,
    0x7800, 0xB8C1, 0xB981, 0x7940, 0xBB01, 0x7BC0, 0x7A80, 0xBA41,
    0xBE01, 0x7EC0, 0x7F80, 0xBF41, 0x7D00, 0xBDC1, 0xBC81, 0x7C40,
    0xB401, 0x74C0, 0x7580, 0xB541, 0x7700, 0xB7C1, 0xB681, 0x7640,
    0x7200, 0xB2C1, 0xB381, 0x7340, 0xB101, 0x71C0, 0x7080, 0xB041,
    0x5000, 0x90C1, 0x9181, 0x5140, 0x9301, 0x53C0, 0x5280, 0x9241,
    0x9601, 0x56C0, 0x5780, 0x9741, 0x5500, 0x95C1, 0x9481, 0x5440,
    0x9C01, 0x5CC0, 0x5D80, 0x9D41, 0x5F00, 0x9FC1, 0x9E81, 0x5E40,
    0x5A00, 0x9AC1, 0x9B81, 0x5B40, 0x9901, 0x59C0, 0x5880, 0x9841,
    0x8801, 0x48C0, 0x4980, 0x8941, 0x4B00, 0x8BC1, 0x8A81, 0x4A40,
    0x4E00, 0x8EC1, 0x8F81, 0x4F40, 0x8D01, 0x4DC0, 0x4C80, 0x8C41,
    0x4400, 0x84C1, 0x8581, 0x4540, 0x8701, 0x47C0, 0x4680, 0x8641,
    0x8201, 0x42C0, 0x4380, 0x8341, 0x4100, 0x81C1, 0x8081, 0x4040
};

static void modbus_tcp_set_reg(modbus_data_t *mbd, struct modbus_tcp *recv,
                               void (*set_callback)(uint16_t reg, uint16_t val));

static void modbus_rtu_set_reg(modbus_data_t *mbd, struct modbus_rtu *recv,
                               void (*set_callback)(uint16_t reg, uint16_t val));

static uint16_t modbus_crc(unsigned char* data, int32_t len)
{
    uint16_t crc = 0xFFFF;

    for (uint16_t i = 0; i < len; i++)
        crc = (crc >> 8) ^ crc16table[(crc & 0xFF) ^ data[i]];

    unsigned char temp = crc >> 8;
    crc = (crc << 8) | temp;
    return crc;
}

void modbus_set_slave_id(uint32_t port, uint8_t id)
{
    rtu_id[port] = id;
}

static uint16_t swap_b16(uint16_t num)
{
    return (((num & 0x00FF) << 8) | ((num & 0xFF00) >> 8));
}

static modbus_status_t modbus_rtu_validate(uint32_t port, uint8_t *data)
{
    struct modbus_rtu rtu;
    struct modbus_rtu *adu = (struct modbus_rtu *)data;
    uint16_t crc;

    rtu.slave_id = adu->slave_id;
    rtu.func_code = adu->func_code;
    rtu.reg_addr = swap_b16(adu->reg_addr);
    rtu.reg_num = swap_b16(adu->reg_num);
    rtu.crc = swap_b16(adu->crc);

    if (rtu.slave_id != rtu_id[port])
        return MODBUS_SLAVE_ID_ERROR;

    if ((rtu.func_code != mb_set.func_code[0]) && (rtu.func_code != mb_set.func_code[1]))
        return MODBUS_FUNC_CODE_ERROR;

    if ((rtu.reg_addr < mb_set.reg_addr_start) || (rtu.reg_addr >= (mb_set.reg_addr_start + mb_set.reg_num_max)))
        return MODBUS_REG_ADDR_ERROR;

    if (rtu.func_code == mb_set.func_code[0])
    {
        if ((rtu.reg_num > mb_set.reg_num_max) || ((rtu.reg_addr + rtu.reg_num) > (mb_set.reg_addr_start + mb_set.reg_num_max)))
            return MODBUS_REG_NUM_ERROR;
    }

    crc = modbus_crc(data, MODBUS_ADU_WITHOUT_CRC_SIZE);
    if ((crc ^ rtu.crc) != 0)
        return MODBUS_CRC_ERROR;

    return MODBUS_OK;
}

void modbus_rtu_read(uint32_t port, modbus_data_t *mbd)
{
    mbd->stat = modbus_rtu_validate(port, mbd->rx);
}

static modbus_slave_error_t modbus_set_exception(modbus_status_t status)
{
    modbus_slave_error_t mb_err;

    switch (status) {
    case MODBUS_FUNC_CODE_ERROR:
        mb_err = ILLEGAL_FUNCTION;
        break;
    case MODBUS_REG_ADDR_ERROR:
        mb_err = ILLEGAL_DATA_ADDRESS;
        break;
    case MODBUS_REG_NUM_ERROR:
        mb_err = ILLEGAL_DATA_VALUE;
        break;
    default:
        mb_err = NO_RESPONSE;
        break;
    }

    return mb_err;
}

static uint32_t modbus_rtu_except_write(modbus_data_t *mbd, struct modbus_rtu *recv)
{
    uint8_t *send = mbd->tx;
    uint16_t crc;

    send[MODBUS_SLAVE_ID] = recv->slave_id;
    send[MODBUS_FUNC_CODE] = recv->func_code | 0x80;
    send[MODBUS_EXCEPT_CODE] = (uint8_t)mbd->err;
    crc = modbus_crc(send, 3);
    send[MODBUS_EXCEPT_CRC] = (uint8_t)((crc & 0xFF00) >> 8);
    send[MODBUS_EXCEPT_CRC + 1] = (uint8_t)(crc & 0x00FF);

    return 5;
}

static uint32_t modbus_rtu_write(modbus_data_t *mbd, struct modbus_rtu *recv)
{
    uint8_t *send = mbd->tx;
    uint16_t crc, data_idx;
    uint32_t len;

    send[MODBUS_SLAVE_ID] = recv->slave_id;
    send[MODBUS_FUNC_CODE] = recv->func_code;
    send[MODBUS_DATA_NUM] = (uint8_t)(recv->reg_num * 2);

    data_idx = recv->reg_addr - mb_set.reg_addr_start;
    len = 3;

    for (uint16_t i = 0; i < recv->reg_num; i++)
    {
        send[MODBUS_DATA_BYTE + i * 2] = (uint8_t)((mbd->data[data_idx] & 0xFF00) >> 8);
        send[MODBUS_DATA_BYTE + i * 2 + 1] = (uint8_t)(mbd->data[data_idx++] & 0x00FF);
        len += 2;
    }

    crc = modbus_crc(send, len);
    send[len] = (uint8_t)((crc & 0xFF00) >> 8);
    send[len + 1] = (uint8_t)(crc & 0x00FF);
    len += 2;

    return len;
}

uint32_t modbus_rtu_response(modbus_data_t *mbd,
                             void (*set_callback)(uint16_t reg, uint16_t val))
{
    uint32_t len;
    struct modbus_rtu recv;
    struct modbus_rtu *adu = (struct modbus_rtu *)mbd->rx;

    recv.slave_id = adu->slave_id;
    recv.func_code = adu->func_code;
    recv.reg_addr = swap_b16(adu->reg_addr);
    recv.reg_num = swap_b16(adu->reg_num);
    recv.crc = swap_b16(adu->crc);

    if (mbd->stat != MODBUS_OK)
    {
        mbd->err = modbus_set_exception(mbd->stat);
        if (mbd->err != NO_RESPONSE)
            len = modbus_rtu_except_write(mbd, &recv);
        else
            return 0;
    }
    else
    {
        if (recv.func_code == mb_set.func_code[0])
        {
            len = modbus_rtu_write(mbd, &recv);
        }
        else
        {
            len = MODBUS_ADU_LEN;
            memcpy(mbd->tx, mbd->rx, len);
            modbus_rtu_set_reg(mbd, &recv, set_callback);
        }
    }

    return len;
}

static modbus_status_t modbus_tcp_validate(uint8_t *data)
{
    struct modbus_tcp tcp;
    struct modbus_tcp *adu = (struct modbus_tcp *)data;

    tcp.unit_id = adu->unit_id;
    tcp.func_code = adu->func_code;
    tcp.reg_addr = swap_b16(adu->reg_addr);
    tcp.reg_num = swap_b16(adu->reg_num);

    if (tcp.unit_id != mb_set.slave_id)
        return MODBUS_SLAVE_ID_ERROR;

    if ((tcp.func_code != mb_set.func_code[0]) && (tcp.func_code != mb_set.func_code[1]))
        return MODBUS_FUNC_CODE_ERROR;

    if ((tcp.reg_addr < mb_set.reg_addr_start) || (tcp.reg_addr >= (mb_set.reg_addr_start + mb_set.reg_num_max)))
        return MODBUS_REG_ADDR_ERROR;

    if (tcp.func_code == mb_set.func_code[0])
    {
        if ((tcp.reg_num > mb_set.reg_num_max) || ((tcp.reg_addr + tcp.reg_num) > (mb_set.reg_addr_start + mb_set.reg_num_max)))
            return MODBUS_REG_NUM_ERROR;
    }

    return MODBUS_OK;
}

void modbus_tcp_read(modbus_data_t *mbd)
{
    mbd->stat = modbus_tcp_validate(mbd->rx);
}

static uint32_t modbus_tcp_except_write(modbus_data_t *mbd, struct modbus_tcp *recv)
{
    uint8_t *send = mbd->tx;

    send[MODBUS_TRANSACTION_ID] = (uint8_t)((recv->trans_id & 0xFF00) >> 8);
    send[MODBUS_TRANSACTION_ID + 1] = (uint8_t)(recv->trans_id & 0x00FF);
    send[MODBUS_PROTOCOL_ID] = (uint8_t)((recv->proto_id & 0xFF00) >> 8);
    send[MODBUS_PROTOCOL_ID + 1] = (uint8_t)(recv->proto_id & 0x00FF);
    send[MODBUS_MESSAGE_LENGHT] = 0;
    send[MODBUS_MESSAGE_LENGHT + 1] = 3;
    send[MODBUS_TCP_MBAP_HEADER + MODBUS_SLAVE_ID] = recv->unit_id;
    send[MODBUS_TCP_MBAP_HEADER + MODBUS_FUNC_CODE] = recv->func_code | 0x80;
    send[MODBUS_TCP_MBAP_HEADER + MODBUS_EXCEPT_CODE] = (uint8_t)mbd->err;

    return 9;
}

static uint32_t modbus_tcp_write(modbus_data_t *mbd, struct modbus_tcp *recv)
{
    uint8_t *send = mbd->tx;
    uint16_t data_idx;
    uint32_t len;
    uint16_t lenght;

    send[MODBUS_TRANSACTION_ID] = (uint8_t)((recv->trans_id & 0xFF00) >> 8);
    send[MODBUS_TRANSACTION_ID + 1] = (uint8_t)(recv->trans_id & 0x00FF);
    send[MODBUS_PROTOCOL_ID] = (uint8_t)((recv->proto_id & 0xFF00) >> 8);
    send[MODBUS_PROTOCOL_ID + 1] = (uint8_t)(recv->proto_id & 0x00FF);
    send[MODBUS_TCP_MBAP_HEADER + MODBUS_SLAVE_ID] = recv->unit_id;
    send[MODBUS_TCP_MBAP_HEADER + MODBUS_FUNC_CODE] = recv->func_code;
    send[MODBUS_TCP_MBAP_HEADER + MODBUS_DATA_NUM] = (uint8_t)(recv->reg_num * 2);

    data_idx = recv->reg_addr - mb_set.reg_addr_start;
    len = 9;

    for (uint16_t i = 0; i < recv->reg_num; i++)
    {
        send[MODBUS_TCP_MBAP_HEADER + MODBUS_DATA_BYTE + i * 2] = (uint8_t)((mbd->data[data_idx] & 0xFF00) >> 8);
        send[MODBUS_TCP_MBAP_HEADER + MODBUS_DATA_BYTE + i * 2 + 1] = (uint8_t)(mbd->data[data_idx++] & 0x00FF);
        len += 2;
    }

    lenght = (uint16_t)(len - MODBUS_TCP_MBAP_HEADER);
    send[MODBUS_MESSAGE_LENGHT] = (uint8_t)((lenght & 0xFF00) >> 8);
    send[MODBUS_MESSAGE_LENGHT + 1] = (uint8_t)(lenght & 0x00FF);

    return len;
}

uint32_t modbus_tcp_response(modbus_data_t *mbd,
                             void (*set_callback)(uint16_t reg, uint16_t val))
{
    uint32_t len;
    struct modbus_tcp recv;
    struct modbus_tcp *adu = (struct modbus_tcp *)mbd->rx;

    recv.trans_id = swap_b16(adu->trans_id);
    recv.proto_id = swap_b16(adu->proto_id);
    recv.lenght = swap_b16(adu->lenght);
    recv.unit_id = adu->unit_id;
    recv.func_code = adu->func_code;
    recv.reg_addr = swap_b16(adu->reg_addr);
    recv.reg_num = swap_b16(adu->reg_num);

    if (mbd->stat != MODBUS_OK)
    {
        mbd->err = modbus_set_exception(mbd->stat);
        if (mbd->err != NO_RESPONSE)
            len = modbus_tcp_except_write(mbd, &recv);
        else
            return 0;
    }
    else
    {
        if (recv.func_code == mb_set.func_code[0])
        {
            len = modbus_tcp_write(mbd, &recv);
        }
        else
        {
            len = MODBUS_TCP_MBAP_HEADER + MODBUS_ADU_WITHOUT_CRC_SIZE;
            memcpy(mbd->tx, mbd->rx, len);
            modbus_tcp_set_reg(mbd, &recv, set_callback);
        }
    }

    return len;
}

void modbus_tcp_rtu(modbus_data_t *tcp, modbus_data_t *rtu, uint32_t *len)
{
    uint16_t crc;
    uint32_t lenght;

    lenght = *len - 6;
    for (uint32_t i = 0; i < lenght; i++)
        rtu->tx[i] = tcp->rx[6 + i];

    crc = modbus_crc(rtu->tx, lenght);
    rtu->tx[lenght] = (uint8_t)((crc & 0xFF00) >> 8);
    rtu->tx[lenght + 1] = (uint8_t)(crc & 0x00FF);

    *len = lenght + 2;
}

bool modbus_crc_check(modbus_data_t *rtu, uint32_t *len)
{
    uint8_t lenght;
    uint16_t crc;

    switch (rtu->rx[1]) {
    case 0x01:
    case 0x02:
    case 0x03:
    case 0x04:
        lenght = 3 + rtu->rx[2];
        break;
    case 0x05:
    case 0x06:
    case 0x0F:
    case 0x10:
        lenght = 6;
        break;
    default:
        lenght = 3;
    }
    crc = modbus_crc(rtu->rx, lenght);
    if ((rtu->rx[lenght] != (uint8_t)((crc & 0xFF00) >> 8)) ||
            (rtu->rx[lenght + 1] != (uint8_t)(crc & 0x00FF)))
        return false;

    *len = lenght + 2;

    return true;
}

void modbus_crc_error(modbus_data_t *rtu, uint32_t *len)
{
    uint16_t crc;

    rtu->rx[0] = rtu->tx[0];
    rtu->rx[1] = rtu->tx[1] | 0x80;
    rtu->rx[2] = 0x04;

    crc = modbus_crc(rtu->rx, 3);
    rtu->rx[3] = (uint8_t)((crc & 0xFF00) >> 8);
    rtu->rx[4] = (uint8_t)(crc & 0x00FF);

    *len = 5;
}

void modbus_slave_timeout(modbus_data_t *rtu, uint32_t *len)
{
    uint16_t crc;

    rtu->rx[0] = rtu->tx[0];
    rtu->rx[1] = rtu->tx[1] | 0x80;
    rtu->rx[2] = 0x0B;

    crc = modbus_crc(rtu->rx, 3);
    rtu->rx[3] = (uint8_t)((crc & 0xFF00) >> 8);
    rtu->rx[4] = (uint8_t)(crc & 0x00FF);

    *len = 5;
}

void modbus_rtu_tcp(modbus_data_t *tcp, modbus_data_t *rtu, uint32_t *len)
{
    uint16_t lenght;

    for (uint8_t i = 0; i < 4; i++)
        tcp->tx[i] = tcp->rx[i];

    lenght = *len - 2;
    tcp->tx[4] = (uint8_t)((lenght & 0xFF00) >> 8);
    tcp->tx[5] = (uint8_t)(lenght & 0x00FF);

    for (uint8_t i = 0; i < lenght; i++)
        tcp->tx[6 + i] = rtu->rx[i];

    *len = lenght + 6;
}

uint32_t modbus_rtu_master_request(uint8_t id, uint16_t s_addr, uint16_t num, modbus_data_t *rtu)
{
    uint16_t crc;
    uint32_t len;

    rtu->tx[MODBUS_SLAVE_ID] = id;
    rtu->tx[MODBUS_FUNC_CODE] = MODBUS_READ_HOLDING_REGS;
    rtu->tx[MODBUS_FUNC_CODE + 1] = (uint8_t)((s_addr & 0xFF00) >> 8);
    rtu->tx[MODBUS_FUNC_CODE + 2] = (uint8_t)(s_addr & 0x00FF);
    rtu->tx[MODBUS_FUNC_CODE + 3] = (uint8_t)((num & 0xFF00) >> 8);
    rtu->tx[MODBUS_FUNC_CODE + 4] = (uint8_t)(num & 0x00FF);

    crc = modbus_crc(rtu->tx, 6);
    rtu->tx[MODBUS_FUNC_CODE + 5] = (uint8_t)((crc & 0xFF00) >> 8);
    rtu->tx[MODBUS_FUNC_CODE + 6] = (uint8_t)(crc & 0x00FF);

    len = 8;
    return len;
}

static modbus_status_t modbus_rtu_master_validate(modbus_data_t *rtu)
{
    uint16_t crc, crc_rtu;
    uint8_t nb = MODBUS_ADU_WITHOUT_CRC_SIZE;

    if (rtu->rx[MODBUS_SLAVE_ID] != rtu->tx[MODBUS_SLAVE_ID])
        return MODBUS_SLAVE_ID_ERROR;

    if (rtu->rx[MODBUS_FUNC_CODE] != rtu->tx[MODBUS_FUNC_CODE])
        return MODBUS_FUNC_CODE_ERROR;

    if (rtu->rx[MODBUS_FUNC_CODE] == MODBUS_READ_HOLDING_REGS)
        nb = 3 + rtu->rx[MODBUS_DATA_NUM];

    crc_rtu = (rtu->rx[nb] << 8) | rtu->rx[nb + 1];

    crc = modbus_crc(rtu->rx, nb);
    if ((crc ^ crc_rtu) != 0)
        return MODBUS_CRC_ERROR;

    return MODBUS_OK;
}

int modbus_rtu_master_response(modbus_data_t *rtu)
{
    modbus_status_t status;
    uint8_t len;

    status = modbus_rtu_master_validate(rtu);
    if (status != MODBUS_OK)
        return -1;

    if (rtu->rx[MODBUS_FUNC_CODE] == MODBUS_WRITE_HOLDING_REG)
    {
        if (memcmp(rtu->rx, rtu->tx, MODBUS_ADU_LEN) == 0)
            return 0;
        else
            return -1;
    }

    len = rtu->rx[MODBUS_DATA_NUM] / 2;

    for (uint8_t idx = 0; idx < len; idx++)
    {
        rtu->data[idx] = (rtu->rx[3 + 2 * idx] << 8) | rtu->rx[3 + 2 * idx + 1];
    }

    return 0;
}

uint32_t modbus_rtu_master_output(uint8_t id, uint16_t s_addr, uint16_t val, modbus_data_t *rtu)
{
    uint16_t crc;
    uint32_t len;

    rtu->tx[MODBUS_SLAVE_ID] = id;
    rtu->tx[MODBUS_FUNC_CODE] = MODBUS_WRITE_HOLDING_REG;
    rtu->tx[MODBUS_FUNC_CODE + 1] = (uint8_t)((s_addr & 0xFF00) >> 8);
    rtu->tx[MODBUS_FUNC_CODE + 2] = (uint8_t)(s_addr & 0x00FF);
    rtu->tx[MODBUS_FUNC_CODE + 3] = (uint8_t)((val & 0xFF00) >> 8);
    rtu->tx[MODBUS_FUNC_CODE + 4] = (uint8_t)(val & 0x00FF);

    crc = modbus_crc(rtu->tx, 6);
    rtu->tx[MODBUS_FUNC_CODE + 5] = (uint8_t)((crc & 0xFF00) >> 8);
    rtu->tx[MODBUS_FUNC_CODE + 6] = (uint8_t)(crc & 0x00FF);

    len = 8;
    return len;
}

static void modbus_tcp_set_reg(modbus_data_t *mbd, struct modbus_tcp *recv,
                               void (*set_callback)(uint16_t reg, uint16_t val))
{
    mbd->data[recv->reg_addr] = recv->reg_val;
    set_callback(recv->reg_addr, recv->reg_val);
}

static void modbus_rtu_set_reg(modbus_data_t *mbd, struct modbus_rtu *recv,
                               void (*set_callback)(uint16_t reg, uint16_t val))
{
    mbd->data[recv->reg_addr] = recv->reg_val;
    set_callback(recv->reg_addr, recv->reg_val);
}

void reboot(TimerHandle_t timer)
{
    PRINTF("SystemReset\r\n");
    vTaskDelay(100 / portTICK_PERIOD_MS);
    NVIC_SystemReset();
}

void modbus_set_register(uint16_t reg, uint16_t val)
{
    switch (reg) {
    case 0:
        if (val == 12345)
        {
            TimerHandle_t timer = xTimerCreate("timer", pdMS_TO_TICKS(1000), pdFALSE, NULL, reboot);
            xTimerStart(timer, 0);
        }
        break;
    case 6:
        if (val)
            GPIO_PinWrite(GPIO1, 0U, 0);
        else
            GPIO_PinWrite(GPIO1, 0U, 1);
        break;
    }
}

void modbus_get_registers(uint16_t *data)
{
    charger_struct_t chg_temp;

    ReaderLock(charger_lock);
    chg_temp = charger;
    ReaderUnlock(charger_lock);

    data[0] = (uint16_t)(charger_calc_voltage(chg_temp.data.ina.voltage, chg_temp.data.cal));
    data[1] = (uint16_t)(charger_calc_current((int16_t)chg_temp.data.ina.current, chg_temp.data.cal));
    data[2] = chg_temp.info.level;
    data[3] = chg_temp.info.source;
    data[4] = chg_temp.info.mode;
    data[5] = (GPIO_PinRead(GPIO2, 30U) == 0) ? true : false;
    data[6] = (GPIO_PinRead(GPIO1, 0U) == 0) ? true : false;
}
