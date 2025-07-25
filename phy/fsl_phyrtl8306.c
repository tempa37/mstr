/*
 * Copyright 2020 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "fsl_phyrtl8306.h"
#include "fsl_debug_console.h"
#include "fsl_gpio.h"
#include "task.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/*! @brief Defines the PHY RTL8306 vendor defined registers. */
#define PHY_CONTROL1_REG 0x1EU /*!< The PHY control one register. */
#define PHY_CONTROL2_REG 0x1FU /*!< The PHY control two register. */

/*! @brief Defines the PHY RTL8306 ID number. */
#define PHY_CONTROL_ID1 0x22U /*!< The PHY ID1 */

/*! @brief Defines the mask flag of operation mode in control registers */
#define PHY_CTL2_REMOTELOOP_MASK    0x0004U /*!< The PHY remote loopback mask. */
#define PHY_CTL2_REFCLK_SELECT_MASK 0x0080U /*!< The PHY RMII reference clock select. */
#define PHY_CTL1_10HALFDUPLEX_MASK  0x0001U /*!< The PHY 10M half duplex mask. */
#define PHY_CTL1_100HALFDUPLEX_MASK 0x0002U /*!< The PHY 100M half duplex mask. */
#define PHY_CTL1_10FULLDUPLEX_MASK  0x0005U /*!< The PHY 10M full duplex mask. */
#define PHY_CTL1_100FULLDUPLEX_MASK 0x0006U /*!< The PHY 100M full duplex mask. */
#define PHY_CTL1_SPEEDUPLX_MASK     0x0007U /*!< The PHY speed and duplex mask. */
#define PHY_CTL1_ENERGYDETECT_MASK  0x10U   /*!< The PHY signal present on rx differential pair. */
#define PHY_CTL1_LINKUP_MASK        0x100U  /*!< The PHY link up. */
#define PHY_LINK_READY_MASK         (PHY_CTL1_ENERGYDETECT_MASK | PHY_CTL1_LINKUP_MASK)

/*! @brief Defines the timeout macro. */
#define PHY_READID_TIMEOUT_COUNT 1000U
/*! @brief Defines the PHY RTL8306 vendor defined registers. */
#define PHY_CONTROL_REG             0x00U
#define PHY_STATUS_REG              0x01U
#define PHY_AN_ADVERT_REG           0x04U
#define PHY_AN_LINK_PART_REG        0x05U
#define PHY_CTRL_REG                0x1FU
/*! @brief Defines the mask flag of operation mode in control register */
#define PHY_CONTROL_SPEED_MASK      0x2000U
#define PHY_CONTROL_AN_EN_MASK      0x1000U
#define PHY_CONTROL_PWR_DWN_MASK    0x0800U
#define PHY_CONTROL_AN_REST_MASK    0x0200U
#define PHY_CONTROL_DUPLEX_MASK     0x0100U

#define PHY_CTRL_SPEED_MASK         0x0020U
#define PHY_CTRL_DUPLEX_MASK        0x0008U
/*! @brief Defines the mask flag of operation mode in status register */
#define PHY_STATUS_LINK_MASK        0x0004U
/*! @brief Defines the mask flag of operation mode in auto-negotiation register */
#define PHY_AN_ADVERT_PAUSE_MASK    0x0C00U
#define PHY_AN_ADVERT_MODE_MASK     0x01E0U
/*! @brief Defines the mask flag of operation mode in auto-negotiation partner register */
#define PHY_AN_LINK_PART_PAUSE_MASK 0x0400U

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

/*******************************************************************************
 * Variables
 ******************************************************************************/
const phy_operations_t phyrtl8306_ops = {.phyInit            = PHY_RTL8306_Init,
                                         .phyWrite           = PHY_RTL8306_Write,
                                         .phyRead            = PHY_RTL8306_Read,
                                         .getAutoNegoStatus  = PHY_RTL8306_GetAutoNegotiationStatus,
                                         .getLinkStatus      = PHY_RTL8306_GetLinkStatus,
                                         .getLinkSpeedDuplex = PHY_RTL8306_GetLinkSpeedDuplex,
                                         .setLinkSpeedDuplex = PHY_RTL8306_SetLinkSpeedDuplex,
                                         .enableLoopback     = PHY_RTL8306_EnableLoopback};

mdio_handle_t *main_mdio_handle;

/*******************************************************************************
 * Code
 ******************************************************************************/

status_t PHY_RTL8306_Init(phy_handle_t *handle, const phy_config_t *config)
{
    uint32_t counter  = PHY_READID_TIMEOUT_COUNT;
    status_t result   = kStatus_Success;
    uint32_t regValue = 0;

    /* Init MDIO interface. */
    MDIO_Init(handle->mdioHandle);
    main_mdio_handle = handle->mdioHandle;

    /* Assign phy address. */
    handle->phyAddr = config->phyAddr;

    /* Check PHY ID. */
    do
    {
        result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_ID1_REG, &regValue);
        if (result != kStatus_Success)
        {
            return result;
        }
        counter--;
    } while ((regValue != PHY_CONTROL_ID1) && (counter != 0U));

    if (counter == 0U)
    {
        PRINTF("KSZ8567 switch not found!!!\r\n");
    }
    else
    {
        PRINTF("KSZ8567 switch detected!!!\r\n");
    }

#if 0
    /* Reset PHY. */
    result = MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG, PHY_BCTL_RESET_MASK);
    if (result == kStatus_Success)
    {
        if (config->autoNeg)
        {
            /* Set the auto-negotiation then start it. */
            result =
                MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_AUTONEG_ADVERTISE_REG,
                           (PHY_100BASETX_FULLDUPLEX_MASK | PHY_100BASETX_HALFDUPLEX_MASK |
                            PHY_10BASETX_FULLDUPLEX_MASK | PHY_10BASETX_HALFDUPLEX_MASK | PHY_IEEE802_3_SELECTOR_MASK));
            if (result == kStatus_Success)
            {
                result = MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG,
                                    (PHY_BCTL_AUTONEG_MASK | PHY_BCTL_RESTART_AUTONEG_MASK));
            }
        }
        else
        {
            /* This PHY only supports 10/100M speed. */
            assert(config->speed <= kPHY_Speed100M);

            /* Disable isolate mode */
            result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG, &regValue);
            if (result != kStatus_Success)
            {
                return result;
            }
            regValue &= ~PHY_BCTL_ISOLATE_MASK;
            result = MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG, regValue);
            if (result != kStatus_Success)
            {
                return result;
            }

            /* Disable the auto-negotiation and set user-defined speed/duplex configuration. */
            result = PHY_RTL8306_SetLinkSpeedDuplex(handle, config->speed, config->duplex);
        }
    }
#endif
    return result;
}

status_t PHY_RTL8306_Write(phy_handle_t *handle, uint32_t phyReg, uint32_t data)
{
    return MDIO_Write(handle->mdioHandle, handle->phyAddr, phyReg, data);
}

status_t PHY_RTL8306_Read(phy_handle_t *handle, uint32_t phyReg, uint32_t *dataPtr)
{
    return MDIO_Read(handle->mdioHandle, handle->phyAddr, phyReg, dataPtr);
}

status_t PHY_RTL8306_GetAutoNegotiationStatus(phy_handle_t *handle, bool *status)
{
    assert(status);

    status_t result;
    uint32_t regValue;

    *status = true;
    result = kStatus_Success;
#if 0
    /* Check auto negotiation complete. */
    result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_BASICSTATUS_REG, &regValue);
    if (result == kStatus_Success)
    {
        if ((regValue & PHY_BSTATUS_AUTONEGCOMP_MASK) != 0U)
        {
            *status = true;
        }
    }
#endif
    return result;
}

status_t PHY_RTL8306_GetLinkStatus(phy_handle_t *handle, bool *status)
{
    assert(status);

    status_t result;
    uint32_t regValue;

    *status = true;
    result = kStatus_Success;
#if 0
    /* Read the basic status register. */
    result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_BASICSTATUS_REG, &regValue);
    if (result == kStatus_Success)
    {
        if ((PHY_BSTATUS_LINKSTATUS_MASK & regValue) != 0U)
        {
            /* Link up. */
            *status = true;
        }
        else
        {
            /* Link down. */
            *status = false;
        }
    }
#endif
    return result;
}

status_t PHY_RTL8306_GetLinkSpeedDuplex(phy_handle_t *handle, phy_speed_t *speed, phy_duplex_t *duplex)
{
    assert(!((speed == NULL) && (duplex == NULL)));

    status_t result;
    uint32_t regValue;
    uint32_t flag;

    *speed = kPHY_Speed100M;
    *duplex = kPHY_FullDuplex;
    result = kStatus_Success;
#if 0
    /* Read the control register. */
    result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_CONTROL1_REG, &regValue);
    if (result == kStatus_Success)
    {
        if (speed != NULL)
        {
            flag = regValue & PHY_CTL1_SPEEDUPLX_MASK;
            if ((PHY_CTL1_100HALFDUPLEX_MASK == flag) || (PHY_CTL1_100FULLDUPLEX_MASK == flag))
            {
                *speed = kPHY_Speed100M;
            }
            else
            {
                *speed = kPHY_Speed10M;
            }
        }

        if (duplex != NULL)
        {
            flag = regValue & PHY_CTL1_SPEEDUPLX_MASK;
            if ((PHY_CTL1_10FULLDUPLEX_MASK == flag) || (PHY_CTL1_100FULLDUPLEX_MASK == flag))
            {
                *duplex = kPHY_FullDuplex;
            }
            else
            {
                *duplex = kPHY_HalfDuplex;
            }
        }
    }
#endif
    return result;
}

status_t PHY_RTL8306_SetLinkSpeedDuplex(phy_handle_t *handle, phy_speed_t speed, phy_duplex_t duplex)
{
    /* This PHY only supports 10/100M speed. */
    assert(speed <= kPHY_Speed100M);

    status_t result;
    uint32_t regValue;

    result = kStatus_Success;
#if 0
    result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG, &regValue);
    if (result == kStatus_Success)
    {
        /* Disable the auto-negotiation and set according to user-defined configuration. */
        regValue &= ~PHY_BCTL_AUTONEG_MASK;
        if (speed == kPHY_Speed100M)
        {
            regValue |= PHY_BCTL_SPEED0_MASK;
        }
        else
        {
            regValue &= ~PHY_BCTL_SPEED0_MASK;
        }
        if (duplex == kPHY_FullDuplex)
        {
            regValue |= PHY_BCTL_DUPLEX_MASK;
        }
        else
        {
            regValue &= ~PHY_BCTL_DUPLEX_MASK;
        }
        result = MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG, regValue);
    }
#endif
    return result;
}

status_t PHY_RTL8306_EnableLoopback(phy_handle_t *handle, phy_loop_t mode, phy_speed_t speed, bool enable)
{
    /* This PHY only supports local/remote loopback and 10/100M speed. */
    assert(mode <= kPHY_RemoteLoop);
    assert(speed <= kPHY_Speed100M);

    status_t result;
    uint32_t regValue;

    result = kStatus_Success;
#if 0
    /* Set the loop mode. */
    if (enable)
    {
        if (mode == kPHY_LocalLoop)
        {
            if (speed == kPHY_Speed100M)
            {
                regValue = PHY_BCTL_SPEED0_MASK | PHY_BCTL_DUPLEX_MASK | PHY_BCTL_LOOP_MASK;
            }
            else
            {
                regValue = PHY_BCTL_DUPLEX_MASK | PHY_BCTL_LOOP_MASK;
            }
            return MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG, regValue);
        }
        else
        {
            /* Remote loopback only supports 100M full-duplex. */
            assert(speed == kPHY_Speed100M);

            regValue = PHY_BCTL_SPEED0_MASK | PHY_BCTL_DUPLEX_MASK | PHY_BCTL_LOOP_MASK;
            result   = MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG, regValue);
            if (result != kStatus_Success)
            {
                return result;
            }
            /* Set the remote loopback bit. */
            result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_CONTROL2_REG, &regValue);
            if (result == kStatus_Success)
            {
                return MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_CONTROL2_REG,
                                  (regValue | PHY_CTL2_REMOTELOOP_MASK));
            }
        }
    }
    else
    {
        /* Disable the loop mode. */
        if (mode == kPHY_LocalLoop)
        {
            /* First read the current status in control register. */
            result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG, &regValue);
            if (result == kStatus_Success)
            {
                regValue &= ~PHY_BCTL_LOOP_MASK;
                return MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_BASICCONTROL_REG,
                                  (regValue | PHY_BCTL_RESTART_AUTONEG_MASK));
            }
        }
        else
        {
            /* First read the current status in control one register. */
            result = MDIO_Read(handle->mdioHandle, handle->phyAddr, PHY_CONTROL2_REG, &regValue);
            if (result == kStatus_Success)
            {
                return MDIO_Write(handle->mdioHandle, handle->phyAddr, PHY_CONTROL2_REG,
                                  (regValue & ~PHY_CTL2_REMOTELOOP_MASK));
            }
        }
    }
#endif
    return result;
}

status_t PHY_RTL8306_GetPortStatus(mdio_handle_t *handle, uint32_t phy, rtl_stat_t *rtl)
{
    status_t result;
    uint32_t reg_val;

    memset(rtl, 0, sizeof(rtl_stat_t));
    rtl->speed = 10;

    result = MDIO_Read(handle, phy, PHY_CONTROL_REG, &reg_val);
    if (result == kStatus_Success)
    {
        if (reg_val & PHY_CONTROL_AN_EN_MASK)
            rtl->an = true;

        if (rtl->an == false)
        {
            if (reg_val & PHY_CONTROL_SPEED_MASK)
                rtl->speed = 100;

            if (reg_val & PHY_CONTROL_DUPLEX_MASK)
                rtl->duplex = true;
        }

        if (reg_val & PHY_CONTROL_PWR_DWN_MASK)
            rtl->en = true;
    }

    if (rtl->an == true)
    {
        result = MDIO_Read(handle, phy, PHY_CTRL_REG, &reg_val);
        if (result == kStatus_Success)
        {
            if (reg_val & PHY_CTRL_SPEED_MASK)
                rtl->speed = 100;

            if (reg_val & PHY_CTRL_DUPLEX_MASK)
                rtl->duplex = true;
        }
    }

    result = MDIO_Read(handle, phy, PHY_STATUS_REG, &reg_val);
    if (result == kStatus_Success)
    {
        result = MDIO_Read(handle, phy, PHY_STATUS_REG, &reg_val);
        if (result == kStatus_Success)
        {
            if (reg_val & PHY_STATUS_LINK_MASK)
                rtl->link = true;
        }
    }

    result = MDIO_Read(handle, phy, PHY_AN_ADVERT_REG, &reg_val);
    if (result == kStatus_Success)
    {
        if (reg_val & PHY_AN_ADVERT_PAUSE_MASK)
            rtl->pause = true;
    }

    return result;
}

status_t PHY_RTL8306_SetPortStatus(mdio_handle_t *handle, uint32_t phy, rtl_set_t *rtl)
{
    status_t result;
    uint32_t reg_val;

    result = MDIO_Read(handle, phy, PHY_AN_ADVERT_REG, &reg_val);
    if (result == kStatus_Success)
    {
        if (rtl->an)
            reg_val |= PHY_AN_ADVERT_MODE_MASK;

        if (rtl->pause)
            reg_val |= PHY_AN_ADVERT_PAUSE_MASK;
        else
            reg_val &= ~PHY_AN_ADVERT_PAUSE_MASK;

        result = MDIO_Write(handle, phy, PHY_AN_ADVERT_REG, reg_val);
    }

    result = MDIO_Read(handle, phy, PHY_CONTROL_REG, &reg_val);
    if (result == kStatus_Success)
    {
        if (rtl->an)
        {
            reg_val |= PHY_CONTROL_AN_EN_MASK;
            reg_val |= 0x40; //reserved
            reg_val |= 0x200; //restart auto-negotiation
        }
        else
        {
            reg_val &= ~PHY_CONTROL_AN_EN_MASK;
            reg_val &= ~0x40; //reserved

            if (rtl->speed == 100)
                reg_val |= PHY_CONTROL_SPEED_MASK;
            else
                reg_val &= ~PHY_CONTROL_SPEED_MASK;

            if (rtl->duplex)
                reg_val |= PHY_CONTROL_DUPLEX_MASK;
            else
                reg_val &= ~PHY_CONTROL_DUPLEX_MASK;
        }

        if (rtl->en)
            reg_val &= ~PHY_CONTROL_PWR_DWN_MASK;
        else
            reg_val |= PHY_CONTROL_PWR_DWN_MASK;

        result = MDIO_Write(handle, phy, PHY_CONTROL_REG, reg_val);
    }

    return result;
}

status_t PHY_RTL8306_InitSwitch(mdio_handle_t *handle, rtl_set_t *rtl)
{
    status_t result;
    uint32_t port_order[4] = {1, 2, 3, 4};

    // reset switch
    GPIO_PinWrite(GPIO2, 31U, 0U);
    vTaskDelay(pdMS_TO_TICKS(100));

    GPIO_PinWrite(GPIO2, 31U, 1U);
    vTaskDelay(pdMS_TO_TICKS(300));

    for (uint32_t i = 0; i < 4; i++)
        result = PHY_RTL8306_SetPortStatus(handle, port_order[i], &rtl[i]);

    return result;
}
