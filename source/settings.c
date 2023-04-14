/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */

#include <stdio.h>
#include "fsl_debug_console.h"
#include "mflash_drv.h"
#include "settings.h"
#include "serial.h"
#include "ina260.h"

settings_t settings;
calibr_t calibr;
identity_t identity;
charge_t charge;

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

static uint16_t crc(char *data, uint16_t len)
{
    uint16_t crc = 0xFFFF;

    for (uint16_t i = 0; i < len; i++)
        crc = (crc >> 8) ^ crc16table[(crc & 0xFF) ^ data[i]];

    uint8_t temp = crc >> 8;
    crc = (crc << 8) | temp;
    return crc;
}

static uint16_t settings_crc_calc(settings_t *settings)
{
    return crc((char *)settings, sizeof(settings_t));
}

static uint16_t settings_crc_calibr(calibr_t *calibr)
{
    return crc((char *)calibr, sizeof(calibr_t));
}

static uint16_t settings_crc_identity(identity_t *identity)
{
    return crc((char *)identity, sizeof(identity_t));
}

static uint16_t settings_crc_charge(charge_t *charge)
{
    return crc((char *)charge, sizeof(charge_t));
}

static int32_t flash_read(uint32_t addr, uint32_t *buffer, uint32_t len)
{
    uint8_t *buffer_u8 = (uint8_t *)buffer;

    /* inter-page lenght of the first read can be smaller than page size */
    size_t plen = MFLASH_PAGE_SIZE - (addr % MFLASH_PAGE_SIZE);

    while (len > 0)
    {
        size_t readsize = (len > plen) ? plen : len;

#if defined(MFLASH_PAGE_INTEGRITY_CHECKS) && MFLASH_PAGE_INTEGRITY_CHECKS
        if (mflash_drv_is_readable(addr) != kStatus_Success)
        {
            /* PRINTF("%s: UNREADABLE PAGE at %x\n", __func__, addr); */
            memset(buffer_u8, 0xff, readsize);
        }
        else
#endif
        {
            void *flash_ptr = mflash_drv_phys2log(addr, readsize);
            if (flash_ptr == NULL)
            {
                return -1;
            }
            /* use direct memcpy as mflash_drv_read low layer may expects len to be word aligned */
            memcpy(buffer_u8, flash_ptr, readsize);
        }

        len -= readsize;
        addr += readsize;
        buffer_u8 += readsize;

        plen = MFLASH_PAGE_SIZE;
    }

    return 0;
}

static status_t settings_read_config(settings_t *settings, network_t *net)
{
    status_t status;
    uint32_t addr;
    uint32_t len;
    uint16_t crc;

    uint32_t buf[MFLASH_PAGE_SIZE / 4];
    uint16_t *crc_p = (uint16_t *)((uint8_t *)buf + MFLASH_PAGE_SIZE - sizeof(uint16_t));
    settings_t *settings_p = (settings_t *)((uint8_t *)buf);

    len = sizeof(settings_t);
    if (len > MFLASH_PAGE_SIZE)
        return kStatus_InvalidArgument;

    addr = FLASH_AREA_SETTINGS_ADDR;
    status = flash_read(addr, buf, MFLASH_PAGE_SIZE);
    if (status != kStatus_Success)
        return status;

    crc = settings_crc_calc(settings_p);
    if (crc != *crc_p)
    {
        if (*crc_p == 0xFFFF)
        {
            return kStatus_Fail;
        }
        else
        {
            strncpy(net->ip_addr, settings_p->network.ip_addr, IP_ADDRSTRLEN);
            strncpy(net->ip_mask, settings_p->network.ip_mask, IP_ADDRSTRLEN);
            strncpy(net->ip_gtw, settings_p->network.ip_gtw, IP_ADDRSTRLEN);
            return kStatus_OutOfRange;
        }
    }

    memcpy(settings, buf, sizeof(settings_t));

    return status;
}

static status_t settings_read_calibr(calibr_t *calibr)
{
    status_t status;
    uint32_t addr;
    uint32_t len;
    uint16_t crc;

    uint32_t buf[MFLASH_PAGE_SIZE / 4];
    uint16_t *crc_p = (uint16_t *)((uint8_t *)buf + MFLASH_PAGE_SIZE - sizeof(uint16_t));
    calibr_t *calibr_p = (calibr_t *)((uint8_t *)buf);

    len = sizeof(calibr_t);
    if (len > MFLASH_PAGE_SIZE)
        return kStatus_InvalidArgument;

    addr = FLASH_AREA_CALIBR_ADDR;
    status = flash_read(addr, buf, MFLASH_PAGE_SIZE);
    if (status != kStatus_Success)
        return status;

    crc = settings_crc_calibr(calibr_p);
    if (crc != *crc_p)
        return kStatus_Fail;

    memcpy(calibr, buf, sizeof(calibr_t));

    return status;
}

static status_t settings_read_identity(identity_t *identity)
{
    status_t status;
    uint32_t addr;
    uint32_t len;
    uint16_t crc;

    uint32_t buf[MFLASH_PAGE_SIZE / 4];
    uint16_t *crc_p = (uint16_t *)((uint8_t *)buf + MFLASH_PAGE_SIZE - sizeof(uint16_t));
    identity_t *identity_p = (identity_t *)((uint8_t *)buf);

    len = sizeof(identity_t);
    if (len > MFLASH_PAGE_SIZE)
        return kStatus_InvalidArgument;

    addr = FLASH_AREA_IDENTITY_ADDR;
    status = flash_read(addr, buf, MFLASH_PAGE_SIZE);
    if (status != kStatus_Success)
        return status;

    crc = settings_crc_identity(identity_p);
    if (crc != *crc_p)
        return kStatus_Fail;

    memcpy(identity, buf, sizeof(identity_t));

    return status;
}

static status_t settings_read_charge(uint32_t addr, charge_t *charge)
{
    status_t status;
    uint32_t len;
    uint16_t crc;

    uint32_t buf[MFLASH_PAGE_SIZE / 4];
    uint16_t *crc_p = (uint16_t *)((uint8_t *)buf + MFLASH_PAGE_SIZE - sizeof(uint16_t));
    charge_t *charge_p = (charge_t *)((uint8_t *)buf);

    len = sizeof(charge_t);
    if (len > MFLASH_PAGE_SIZE)
        return kStatus_InvalidArgument;

    status = flash_read(addr, buf, MFLASH_PAGE_SIZE);
    if (status != kStatus_Success)
        return status;

    crc = settings_crc_charge(charge_p);
    if (crc != *crc_p)
        return kStatus_Fail;

    memcpy(charge, buf, sizeof(charge_t));

    return status;
}

static status_t settings_write_config(settings_t *settings)
{
    status_t status;
    uint32_t addr;
    uint32_t len;

    uint32_t buf[MFLASH_PAGE_SIZE / 4];
    uint16_t *crc_p = (uint16_t *)((uint8_t *)buf + MFLASH_PAGE_SIZE - sizeof(uint16_t));

    len = sizeof(settings_t);
    if (len > MFLASH_PAGE_SIZE)
        return kStatus_InvalidArgument;

    addr = FLASH_AREA_SETTINGS_ADDR;

    memset(buf, 0xFF, MFLASH_PAGE_SIZE);
    memcpy(buf, settings, sizeof(settings_t));
    *crc_p = settings_crc_calc(settings);

    status = mflash_drv_sector_erase(addr);
    if (status != kStatus_Success)
        return status;

    status = mflash_drv_page_program(addr, buf);
    if (status != kStatus_Success)
        return status;

    return status;
}

static status_t settings_write_calibr(calibr_t *calibr)
{
    status_t status;
    uint32_t addr;
    uint32_t len;

    uint32_t buf[MFLASH_PAGE_SIZE / 4];
    uint16_t *crc_p = (uint16_t *)((uint8_t *)buf + MFLASH_PAGE_SIZE - sizeof(uint16_t));

    len = sizeof(calibr_t);
    if (len > MFLASH_PAGE_SIZE)
        return kStatus_InvalidArgument;

    addr = FLASH_AREA_CALIBR_ADDR;

    memset(buf, 0xFF, MFLASH_PAGE_SIZE);
    memcpy(buf, calibr, sizeof(calibr_t));
    *crc_p = settings_crc_calibr(calibr);

    status = mflash_drv_sector_erase(addr);
    if (status != kStatus_Success)
        return status;

    status = mflash_drv_page_program(addr, buf);
    if (status != kStatus_Success)
        return status;

    return status;
}

static status_t settings_write_identity(identity_t *identity)
{
    status_t status;
    uint32_t addr;
    uint32_t len;

    uint32_t buf[MFLASH_PAGE_SIZE / 4];
    uint16_t *crc_p = (uint16_t *)((uint8_t *)buf + MFLASH_PAGE_SIZE - sizeof(uint16_t));

    len = sizeof(identity_t);
    if (len > MFLASH_PAGE_SIZE)
        return kStatus_InvalidArgument;

    addr = FLASH_AREA_IDENTITY_ADDR;

    memset(buf, 0xFF, MFLASH_PAGE_SIZE);
    memcpy(buf, identity, sizeof(identity_t));
    *crc_p = settings_crc_identity(identity);

    status = mflash_drv_sector_erase(addr);
    if (status != kStatus_Success)
        return status;

    status = mflash_drv_page_program(addr, buf);
    if (status != kStatus_Success)
        return status;

    return status;
}

static status_t settings_write_charge(uint32_t addr, charge_t *charge)
{
    status_t status;
    uint32_t len;

    uint32_t buf[MFLASH_PAGE_SIZE / 4];
    uint16_t *crc_p = (uint16_t *)((uint8_t *)buf + MFLASH_PAGE_SIZE - sizeof(uint16_t));

    len = sizeof(charge_t);
    if (len > MFLASH_PAGE_SIZE)
        return kStatus_InvalidArgument;

    memset(buf, 0xFF, MFLASH_PAGE_SIZE);
    memcpy(buf, charge, sizeof(charge_t));
    *crc_p = settings_crc_charge(charge);

    status = mflash_drv_page_program(addr, buf);
    if (status != kStatus_Success)
        return status;

    return status;
}

static status_t settings_charge_erase(void)
{
    return mflash_drv_sector_erase(FLASH_AREA_CHARGE_ADDR);
}

static void settings_set_default(settings_t *settings, network_t *net)
{
    memset(settings, 0, sizeof(settings_t));

    if (net == NULL)
    {
        strcpy(settings->network.ip_addr, DEFAULT_IP_ADDR);
        strcpy(settings->network.ip_mask, DEFAULT_NETMASK);
        strcpy(settings->network.ip_gtw, DEFAULT_GATEWAY);
    }
    else
    {
        strncpy(settings->network.ip_addr, net->ip_addr, IP_ADDRSTRLEN);
        strncpy(settings->network.ip_mask, net->ip_mask, IP_ADDRSTRLEN);
        strncpy(settings->network.ip_gtw, net->ip_gtw, IP_ADDRSTRLEN);
    }

    settings->serial[RS1].baudrate = 9600;
    settings->serial[RS1].databits = 8;
    settings->serial[RS1].stopbits = 1;
    settings->serial[RS1].parity = PARITY_NONE;

    settings->serial[RS2].baudrate = 9600;
    settings->serial[RS2].databits = 8;
    settings->serial[RS2].stopbits = 1;
    settings->serial[RS2].parity = PARITY_NONE;

    settings->gateway[RS1].mode = MODE_MODBUS_RTU;
    settings->gateway[RS1].port = 502;
    settings->gateway[RS1].timeout = 5;
    settings->gateway[RS1].response = 2000;
    settings->gateway[RS1].id = 1;

    settings->gateway[RS2].mode = MODE_MODBUS_RTU;
    settings->gateway[RS2].port = 502;
    settings->gateway[RS2].timeout = 5;
    settings->gateway[RS2].response = 2000;
    settings->gateway[RS2].id = 1;

    for (uint8_t idx = 0; idx < 3; idx++)
    {
        settings->rtl[idx].en = 1;
        settings->rtl[idx].an = 1;
        settings->rtl[idx].pause = 1;
        settings->rtl[idx].duplex = 1;
        settings->rtl[idx].speed = 100;
    }
}

static void settings_calibr_default(calibr_t *calibr)
{
    memset(calibr, 0, sizeof(calibr_t));

    calibr->capacity = INA260_DEF_CAPACITY;
    calibr->is_active = false;
}

static void settings_identity_default(identity_t *identity)
{
    memset(identity, 0, sizeof(identity_t));

    identity->hw[0] = 0;
    identity->hw[1] = 3;
    identity->sn = 1;
    identity->mac[0] = 0x01;
    identity->mac[1] = 0x00;
}

static void settings_calibr_init(calibr_t *calibr)
{
    status_t status;

    status = settings_read_calibr(calibr);
    if (status != kStatus_Success)
    {
        settings_calibr_default(calibr);
    }
}

static void settings_identity_init(identity_t *identity)
{
    status_t status;

    status = settings_read_identity(identity);
    if (status != kStatus_Success)
    {
        settings_identity_default(identity);
    }
}

static void settings_charge_init(charge_t *charge)
{
    status_t status;

    for (uint32_t addr = FLASH_AREA_CHARGE_ADDR;
            addr < (FLASH_AREA_CHARGE_ADDR + MFLASH_SECTOR_SIZE);
            addr += MFLASH_PAGE_SIZE)
    {
        status = settings_read_charge(addr, charge);
        if (status != kStatus_Success)
            break;
    }
}

void settings_identity_settings(identity_t *identity, settings_t *settings)
{
    memset(&settings->info, 0, sizeof(info_t));
    memset(settings->network.mac, 0, MAC_ADDRSTRLEN);

    sprintf(settings->info.hw_ver, "%u.%u", identity->hw[1], identity->hw[0]);
    sprintf(settings->info.sn, "%04u", identity->sn);
    sprintf(settings->network.mac, "00:10:A1:30:%02X:%02X", identity->mac[1], identity->mac[0]);
}

int settings_set_mac_address(uint8_t (*macAddr)[6])
{
    status_t status;
    identity_t identity_temp;

    status = settings_read_identity(&identity_temp);
    if (status != kStatus_Success)
        return -1;

    /* Set TMT OUI. */
    macAddr[0][0] = 0x00;
    macAddr[0][1] = 0x10;
    macAddr[0][2] = 0xA1;

    macAddr[0][3] = 0x30;
    macAddr[0][4] = identity.mac[1];
    macAddr[0][5] = identity.mac[0];

    return 0;
}

void settings_init(settings_t *settings)
{
    status_t status;
    network_t net;

    memset(&net, 0, sizeof(network_t));

    settings_calibr_init(&calibr);
    settings_identity_init(&identity);
    status = settings_read_config(settings, &net);
    if (status != kStatus_Success)
    {
        if (status == kStatus_OutOfRange)
            settings_set_default(settings, &net);
        else
            settings_set_default(settings, NULL);
    }
    settings_identity_settings(&identity, settings);
    settings_charge_init(&charge);
}

int settings_save(settings_t *settings)
{
    status_t status;

    status = settings_write_config(settings);
    if (status != kStatus_Success)
        return -1;

    return 0;
}

int settings_calibr_save(calibr_t *calibr)
{
    status_t status;

    status = settings_write_calibr(calibr);
    if (status != kStatus_Success)
        return -1;

    return 0;
}

int settings_identity_save(identity_t *identity)
{
    status_t status;

    status = settings_write_identity(identity);
    if (status != kStatus_Success)
        return -1;

    return 0;
}

int settings_charge_save(charge_t *charge)
{
    status_t status;
    uint32_t addr;
    uint32_t last_addr;

    last_addr = FLASH_AREA_CHARGE_ADDR + MFLASH_SECTOR_SIZE - MFLASH_PAGE_SIZE;

    if ((charge->addr == last_addr) || (charge->addr == 0))
        addr = FLASH_AREA_CHARGE_ADDR;
    else
        addr = charge->addr + MFLASH_PAGE_SIZE;

    if (addr == FLASH_AREA_CHARGE_ADDR)
    {
        status = settings_charge_erase();
        if (status != kStatus_Success)
            return -1;
    }

    charge->addr = addr;
    charge->key = 0x1234;

    status = settings_write_charge(addr, charge);
    if (status != kStatus_Success)
        return -1;

    return 0;
}

int settings_reset(void)
{
    status_t status;
    uint32_t addr;

    addr = FLASH_AREA_SETTINGS_ADDR;

    status = mflash_drv_sector_erase(addr);
    if (status != kStatus_Success)
        return status;

    return status;
}
