/*
 * Copyright (c) 2016, Freescale Semiconductor, Inc.
 * Copyright 2016-2021 NXP
 * All rights reserved.
 *
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*******************************************************************************
 * Includes
 ******************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>
#include <math.h>

#include "lwip/api.h"

#include "pin_mux.h"
#include "clock_config.h"
#include "board.h"
#include "peripherals.h"

#include "ksdk_mbedtls.h"
#include "httpsrv.h"
#include "httpsrv_port.h"

#include "mbedtls/certs.h"

#include "mcuboot_app_support.h"
#include "mflash_drv.h"

#include "timers.h"

#include "fsl_debug_console.h"

#include "fsl_gpio.h"
#include "fsl_iomuxc.h"
#include "lwip/opt.h"
#include "lwip/tcpip.h"
#include "lwip/dhcp.h"
#include "lwip/prot/dhcp.h"
#include "enet_ethernetif.h"

#include "settings.h"
#include "oled_display.h"
#include "serial.h"
#include "tcp_server.h"
#include "read_write_lock.h"
#include "charger.h"
#include "bootloader.h"
#include "udp_server.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/


#ifndef HTTPD_DEBUG
#define HTTPD_DEBUG LWIP_DBG_ON
#endif
#ifndef HTTPD_STACKSIZE
#define HTTPD_STACKSIZE 1000
#endif
#ifndef HTTPD_PRIORITY
#define HTTPD_PRIORITY DEFAULT_THREAD_PRIO
#endif
#ifndef DEBUG_WS
#define DEBUG_WS 0
#endif

#define OTA_UPDATE_PART     (BL_FEATURE_SECONDARY_IMG_START - FlexSPI_AMBA_BASE)
#define OTA_MAX_IMAGE_SIZE  (BL_FEATURE_PRIMARY_IMG_PARTITION_SIZE - BL_IMG_HEADER_SIZE)
#define OTA_IMAGE_LOAD_ADDR (BL_FEATURE_PRIMARY_IMG_START + BL_IMG_HEADER_SIZE)

#define CGI_DATA_LENGTH_MAX (512)

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static int cgi_ota_upload(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_rs485_settings(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_gateway_settings(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_network_settings(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_restart(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_serial_settings(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_switch_settings(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_calibr_out(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_calibr_bat(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_calibr_json(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_output(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_update_mode(HTTPSRV_CGI_REQ_STRUCT *param);
static int cgi_update(HTTPSRV_CGI_REQ_STRUCT *param);

static int ssi_ota_status(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_disabled_input(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_main_status(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_network_settings(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_rs485_settings(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_gateway_settings(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_bq76930_status(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_serial_settings(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_switch_status(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_calibr_ina260(HTTPSRV_SSI_PARAM_STRUCT *param);
static int ssi_output_settings(HTTPSRV_SSI_PARAM_STRUCT *param);

static bool cgi_get_varval(char *src, char *var_name, char *dst, uint32_t length);
static void cgi_urldecode(char *url);

/*******************************************************************************
 * Variables
 ******************************************************************************/

extern const HTTPSRV_FS_DIR_ENTRY httpsrv_fs_data[];

/*
 * Authentication users
 */
static const HTTPSRV_AUTH_USER_STRUCT users[] = {
    {"admin", "pass"}, {NULL, NULL} /* Array terminator */
};

static const HTTPSRV_AUTH_USER_STRUCT extra[] = {
    {"root", "root"}, {NULL, NULL} /* Array terminator */
};

/*
 * Authentication information.
 */
#define REALM_TEXT      "Enter login and password"
static const HTTPSRV_AUTH_REALM_STRUCT auth_realms[] = {
    {REALM_TEXT, "/rs485.shtml", HTTPSRV_AUTH_BASIC, users},
    {REALM_TEXT, "/gateway.shtml", HTTPSRV_AUTH_BASIC, users},
    {REALM_TEXT, "/switch.shtml", HTTPSRV_AUTH_BASIC, users},
    {REALM_TEXT, "/network.shtml", HTTPSRV_AUTH_BASIC, users},
    {REALM_TEXT, "/ota.shtml", HTTPSRV_AUTH_BASIC, users},
    {REALM_TEXT, "/reboot.shtml", HTTPSRV_AUTH_BASIC, users},
    {REALM_TEXT, "/serial.shtml", HTTPSRV_AUTH_BASIC, extra},
    {REALM_TEXT, "/calibr.shtml", HTTPSRV_AUTH_BASIC, extra},
    {NULL, NULL, HTTPSRV_AUTH_INVALID, NULL} /* Array terminator */
};

const HTTPSRV_CGI_LINK_STRUCT cgi_lnk_tbl[] = {
    {"upload", cgi_ota_upload},
    {"rs485", cgi_rs485_settings},
    {"gateway", cgi_gateway_settings},
    {"network", cgi_network_settings},
    {"restart", cgi_restart},
    {"serial", cgi_serial_settings},
    {"switch", cgi_switch_settings},
    {"calibrout", cgi_calibr_out},
    {"calibrbat", cgi_calibr_bat},
    {"jcalibr", cgi_calibr_json},
    {"output", cgi_output},
    {"update_mode", cgi_update_mode},
    {"update", cgi_update},
    {0, 0} // DO NOT REMOVE - last item - end of table
};

const HTTPSRV_SSI_LINK_STRUCT ssi_lnk_tbl[] = {
    {"ota_status", ssi_ota_status},
    {"disabled_input", ssi_disabled_input},
    {"main_status", ssi_main_status},
    {"network_settings", ssi_network_settings},
    {"rs485_settings", ssi_rs485_settings},
    {"gateway_settings", ssi_gateway_settings},
    {"bq76930_status", ssi_bq76930_status},
    {"serial_settings", ssi_serial_settings},
    {"switch_status", ssi_switch_status},
    {"calibr_ina260", ssi_calibr_ina260},
    {"output_settings", ssi_output_settings},
    {0, 0} // DO NOT REMOVE - last item - end of table
};

volatile uint64_t global_tick_counter;
ReadWriteLock_t *charger_lock;
volatile static bool hlk_flag = false;
sys_thread_t oled_display_task;
volatile bool rs_recv_flag;

/*******************************************************************************
 * Code
 ******************************************************************************/
void BOARD_InitModuleClock(void)
{
    const clock_enet_pll_config_t config = {.enableClkOutput = true, .enableClkOutput25M = false, .loopDivider = 1};
    CLOCK_InitEnetPll(&config);
}

void delay(void)
{
    volatile uint32_t i = 0;
    for (i = 0; i < 1000000; ++i)
    {
        __asm("NOP"); /* delay */
    }
}


enum ota_status_t
{
    OTA_STATUS_NONE = 0,
    OTA_STATUS_UPLOADED,
    OTA_STATUS_TESTING,
    OTA_STATUS_BOOTLOADER_ERROR,
} ota_status = OTA_STATUS_NONE;

char *ota_status_strings[] = {
    "Select file with updated firmware and click <b>Upload</b>.",
    "Update image uploaded, click <b>Reboot</b> to start in test mode.",
    "Running in test mode, click <b>Accept update</b> to make it permanent or <br>Reboot</b> for rollback.",
    "<b>Error</b> - check bootloader installation.",
};

/* Server Side Include callback for OTA status. */
static int ssi_ota_status(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    char *status_string = ota_status_strings[ota_status];
    HTTPSRV_ssi_write(param->ses_handle, status_string, strlen(status_string));
    return (0);
}

/* Server Side Include callback to disable inputs that are of no use at the moment. */
static int ssi_disabled_input(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    int disabled = 0;

    if (strcmp(param->com_param, "accept") == 0)
    {
        disabled = (ota_status != OTA_STATUS_TESTING);
    }

    if (disabled)
    {
        HTTPSRV_ssi_write(param->ses_handle, "disabled", strlen("disabled"));
    }

    return (0);
}

/* Server Side Include callback for main page status. */
static int ssi_main_status(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    char buf[512];
    charger_struct_t chg_temp;
    bool rs[2];
    bool out;
    char pass[] = "pass";

    uint64_t uptime = global_tick_counter / 1000;

    ReaderLock(charger_lock);
    chg_temp = charger;
    ReaderUnlock(charger_lock);

    rs[0] = (GPIO_PinRead(GPIO2, 30U) == 0) ? true : false;
    rs[1] = false;
    out = (GPIO_PinRead(GPIO1, 0U) == 0) ? true : false;

    memset(buf, 0, sizeof(buf));
    sprintf(buf, "\"name\":\"%s\",\"ip\":\"%s\",\"mask\":\"%s\","
            "\"gtw\":\"%s\",\"mac\":\"%s\",\"sw\":\"%s\","
            "\"hw\":\"%s\",\"sn\":\"%s\",\"uptime\":%llu,"
            "\"chlev\":%u,\"volt\":%.1f,\"curr\":%.1f,"
            "\"rs1\":%u,\"rs2\":%u,"
            "\"pwr\":%u,\"chg\":%u,\"load_err\":%u,\"out\":%u,\"pass\":\"%s\"",
            DEVICE_NAME, settings.network.ip_addr,
            settings.network.ip_mask, settings.network.ip_gtw,
            settings.network.mac, SOFTWARE_VER,
            settings.info.hw_ver, settings.info.sn,
            uptime, chg_temp.info.level,
            (charger_calc_voltage(chg_temp.data.ina.voltage, chg_temp.data.cal) / 1000.0),
            (charger_calc_current((int16_t)chg_temp.data.ina.current, chg_temp.data.cal) / 1000.0),
            rs[0], rs[1], chg_temp.info.source,
            chg_temp.info.mode, ((chg_temp.data.error & 0x02) >> 1), out, pass);

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

/* Server Side Include callback for network page settings. */
static int ssi_network_settings(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    char buf[256];

    memset(buf, 0, sizeof(buf));
    sprintf(buf, "\"ip\":\"%s\",\"mask\":\"%s\",\"gtw\":\"%s\"",
            settings.network.ip_addr, settings.network.ip_mask,
            settings.network.ip_gtw);

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

/* Server Side Include callback for RS-485 page settings. */
static int ssi_rs485_settings(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    const char *parity_array[3] = {"none", "odd", "even"};
    char buf[256];

    memset(buf, 0, sizeof(buf));
    sprintf(buf, "\"bitrate\":%u,\"databits\":%u,"
            "\"stopbits\":%u,\"parity\":\"%s\"",
            settings.serial[RS1].baudrate,
            settings.serial[RS1].databits,
            settings.serial[RS1].stopbits,
            parity_array[settings.serial[RS1].parity]);

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

/* Server Side Include callback for Gateway page settings. */
static int ssi_gateway_settings(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    const char *mode_array[4] = {"tcprtu", "rtutcp", "rawtcp", "rtu"};
    char buf[256];

    memset(buf, 0, sizeof(buf));
    sprintf(buf, "\"mode\":\"%s\",\"port\":%u,"
            "\"time\":%u,\"resp\":%u,\"id\":%u",
            mode_array[settings.gateway[RS1].mode],
            settings.gateway[RS1].port,
            settings.gateway[RS1].timeout,
            settings.gateway[RS1].response,
            settings.gateway[RS1].id);

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

/* Server Side Include callback for INA260 page status. */
static int ssi_bq76930_status(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    char buf[1024];
    charger_struct_t chg_temp;

    ReaderLock(charger_lock);
    chg_temp = charger;
    ReaderUnlock(charger_lock);

    memset(buf, 0, sizeof(buf));
    sprintf(buf, "\"sys_stat\":\"0x%02X\",\"cellbal\":\"0x%02X\","
            "\"vc1\":%.3f,\"vc2\":%.3f,\"vc3\":%.3f,\"vc4\":%.3f,"
            "\"vc5\":%.3f,\"vc6\":%.3f,\"vc7\":%.3f,\"vc8\":%.3f,\"vc9\":%.3f,"
            "\"vc10\":%.3f,\"vbat\":%.3f,\"cc\":%.3f,\"cap\":%u,\"ver\":\"%u.%u\"",
            chg_temp.data.bq.status, chg_temp.data.bq.balance,
            (float)(chg_temp.data.bq.cell_volt[0] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[1] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[2] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[3] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[4] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[5] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[6] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[7] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[8] / 1000.0),
            (float)(chg_temp.data.bq.cell_volt[9] / 1000.0),
            (float)(chg_temp.data.bq.voltage / 1000.0),
            (float)((int16_t)chg_temp.data.bq.current / 1000.0),
            chg_temp.data.capacity,
            (chg_temp.data.version >> 8), (chg_temp.data.version & 0xFF));

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

/* Server Side Include callback for serial page settings. */
static int ssi_serial_settings(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    char buf[256];

    memset(buf, 0, sizeof(buf));
    sprintf(buf, "\"mac_0\":\"%02X\",\"mac_1\":\"%02X\","
            "\"sn\":\"%s\",\"hw\":\"%s\"",
            identity.mac[0], identity.mac[1],
            settings.info.sn, settings.info.hw_ver);

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

/* Server Side Include callback for switch page status. */
static int ssi_switch_status(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    char buf[256];
    rtl_stat_t rtl[5];

    memset(buf, 0, sizeof(buf));
    for (uint32_t i = 0; i < 5; i++)
        PHY_RTL8306_GetPortStatus(main_mdio_handle, i + 1, &rtl[i]);

    sprintf(buf, "\"en_\":[%u,%u,%u,%u,%u],\"lnk_\":[%u,%u,%u,%u,%u],"
            "\"an_\":[%u,%u,%u,%u,%u],\"pause_\":[%u,%u,%u,%u,%u],"
            "\"dpx_\":[%u,%u,%u,%u,%u],\"spd_\":[%u,%u,%u,%u,%u]",
            rtl[0].en, rtl[1].en, rtl[2].en, rtl[3].en, rtl[4].en,
            rtl[0].link, rtl[1].link, rtl[2].link, rtl[3].link, rtl[4].link,
            rtl[0].an, rtl[1].an, rtl[2].an, rtl[3].an, rtl[4].an,
            rtl[0].pause, rtl[1].pause, rtl[2].pause, rtl[3].pause, rtl[4].pause,
            rtl[0].duplex, rtl[1].duplex, rtl[2].duplex, rtl[3].duplex, rtl[4].duplex,
            rtl[0].speed, rtl[1].speed, rtl[2].speed, rtl[3].speed, rtl[4].speed);

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

/* Server Side Include callback for calibration page status. */
static int ssi_calibr_ina260(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    char buf[512];
    charger_struct_t chg_temp;

    ReaderLock(charger_lock);
    chg_temp = charger;
    ReaderUnlock(charger_lock);

    memset(buf, 0, sizeof(buf));

    sprintf(buf, "\"vout_\":[%u,%u],\"cout_\":[%d,%d],\"volt_out_1\":[%u,%u],"
            "\"volt_out_2\":[%u,%u],\"curr_out_1\":[%d,%d],\"curr_out_2\":[%d,%d],"
            "\"cbat_\":[%d,%d],\"curr_bat_1\":[%d,%d],\"curr_bat_2\":[%d,%d]",
            (uint16_t)(chg_temp.data.ina.voltage),
            (uint16_t)(charger_calc_voltage(chg_temp.data.ina.voltage, chg_temp.data.cal)),
            (int16_t)(chg_temp.data.ina.current),
            (int16_t)(charger_calc_current((int16_t)chg_temp.data.ina.current, chg_temp.data.cal)),
            chg_temp.data.cal.ina.volt_x[0], chg_temp.data.cal.ina.volt_y[0],
            chg_temp.data.cal.ina.volt_x[1], chg_temp.data.cal.ina.volt_y[1],
            (int16_t)chg_temp.data.cal.ina.curr_x[0],
            (int16_t)chg_temp.data.cal.ina.curr_y[0],
            (int16_t)chg_temp.data.cal.ina.curr_x[1],
            (int16_t)chg_temp.data.cal.ina.curr_y[1],
            (int16_t)chg_temp.data.bq_curr_raw, (int16_t)chg_temp.data.bq.current,
            (int16_t)chg_temp.data.cal.bq.curr_x[0],
            (int16_t)chg_temp.data.cal.bq.curr_y[0],
            (int16_t)chg_temp.data.cal.bq.curr_x[1],
            (int16_t)chg_temp.data.cal.bq.curr_y[1]);

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

/* Server Side Include callback for output page settings. */
static int ssi_output_settings(HTTPSRV_SSI_PARAM_STRUCT *param)
{
    char buf[256];

    memset(buf, 0, sizeof(buf));
    sprintf(buf, "\"enable\":%u", settings.out.enable);

    HTTPSRV_ssi_write(param->ses_handle, buf, strlen(buf));
    return (0);
}

#define MULTIPART_READ_BUFSIZE (200)
#define MULTIPART_MAX_BOUNDARY (70)
#define FORM_DATA_NAME_SIZE    (20)

enum multipart_state
{
    MULTIPART_END = 0,
    MULTIPART_EXPECT_HEADERS,
    MULTIPART_EXPECT_DATA,
    MULTIPART_ERROR,
};

struct multipart_read_ctx
{
    uint32_t ses_handle;

    enum multipart_state state;

    /* Boundary string is 1..70 chars long. Keep 2 more reserved for CRLF */
    char boundary[MULTIPART_MAX_BOUNDARY + 2];
    uint32_t boundary_len; /* Actual lenght of the stored boundary string */

    char buffer[MULTIPART_READ_BUFSIZE];
    uint32_t buf_size; /* Size of the buffer (allocated space), this is to allow for possible dynamic allocation of the
                          buffer */
    char *buf_start;   /* Pointer to valid (not consumed so far) data in the buffer */
    char
        *buf_end; /* Points to location following the valid data, i.e. it may point one byte past the allocated space */

    char form_data_name[FORM_DATA_NAME_SIZE + 1]; /* Extra char for null termination */
};

static int multipart_read_init(struct multipart_read_ctx *ctx, uint32_t ses_handle)
{
    int read;

    memset(ctx, 0, sizeof(*ctx));

    ctx->ses_handle = ses_handle;
    ctx->buf_size   = MULTIPART_READ_BUFSIZE;
    ctx->buf_end = ctx->buf_start = ctx->buffer;

    /* Fill in the buffer with data */
    read = HTTPSRV_cgi_read(ctx->ses_handle, ctx->buffer, ctx->buf_size);
    if (read <= 0)
    {
        ctx->state = MULTIPART_ERROR;
        return -1;
    }
    ctx->buf_end += read;

    /* Determine length of boundary string by scanning its first occurence */
    while (ctx->buf_start < ctx->buf_end)
    {
        if (*ctx->buf_start == ' ' || *ctx->buf_start == '\r')
        {
            /* End of boundary string */
            break;
        }
        ctx->boundary_len++;
        ctx->buf_start++;
    }

    if (ctx->buf_start == ctx->buf_end)
    {
        /* End of buffer reached while boundary end was not found */
        ctx->state = MULTIPART_ERROR;
        return -1;
    }

    if (ctx->boundary_len < 1 || ctx->boundary_len > 70)
    {
        /* Length of  boundary string is out of spec */
        ctx->state = MULTIPART_ERROR;
        return -1;
    }

    /*  RFC: The boundary delimiter MUST occur at the beginning of a line.
        Implementation: Use 2 reserved bytes to prepend boundary with CRLF for convenient matching using a state machine
     */
    ctx->boundary[0] = '\r';
    ctx->boundary[1] = '\n';
    memcpy(ctx->boundary + 2, ctx->buffer, ctx->boundary_len);
    ctx->boundary_len += 2;

    /* There may be whitespaces at the end of boundary line, skip them */
    while (ctx->buf_start < ctx->buf_end && *ctx->buf_start == ' ')
    {
        ctx->buf_start++;
    }

    /* There should be at least 2 chars for line termination remaining */
    if (ctx->buf_end - ctx->buf_start < 2)
    {
        /* Either the buffer is small to fit a single line or we reached the end of the stream */
        ctx->state = MULTIPART_ERROR;
        return -1;
    }

    /* Consume CRLF at the end to the boundary line */
    if (ctx->buf_start[0] != '\r' || ctx->buf_start[1] != '\n')
    {
        ctx->state = MULTIPART_ERROR;
        return -1;
    }
    ctx->buf_start += 2;

    /* Expect headers */
    ctx->state = MULTIPART_EXPECT_HEADERS;

    return 0;
}

static int multipart_proc_header(struct multipart_read_ctx *ctx, char *buffer)
{
    char *param_ptr;

    if (strncmp(buffer, "Content-Disposition:", 20) == 0)
    {
        param_ptr = buffer + 20;
        if (strstr(param_ptr, " form-data;"))
        {
            char *name_ptr;
            char *end_ptr;

            name_ptr = strstr(param_ptr, " name=\"");
            if (name_ptr)
            {
                name_ptr += 7;
                end_ptr = strchr(name_ptr, '\"');
                if (end_ptr)
                {
                    int len = (end_ptr - name_ptr) < FORM_DATA_NAME_SIZE ? (end_ptr - name_ptr) : FORM_DATA_NAME_SIZE;
                    strncpy(ctx->form_data_name, name_ptr, len);
                }
            }
        }
    }
    return 0;
}

static void multipart_clear_headers(struct multipart_read_ctx *ctx)
{
    memset(ctx->form_data_name, 0, sizeof(ctx->form_data_name));
}

static int multipart_read_headers(struct multipart_read_ctx *ctx)
{
    char *line_start;
    char *line_lf;
    int read;
    int num_headers = 0;

    if (ctx->state != MULTIPART_EXPECT_HEADERS)
    {
        return 0;
    }

    multipart_clear_headers(ctx);

    /* Process buffer line by line. End of line is \n or \r\n */
    while (1)
    {
        line_start = ctx->buf_start;
        line_lf    = memchr(line_start, '\n', ctx->buf_end - ctx->buf_start);

        if (line_lf == NULL)
        {
            /* No end of line found in the buffer */
            if (ctx->buf_end - ctx->buf_start == ctx->buf_size)
            {
                /* The buffer is full but probably not large enough to keep the whole header line */
                ctx->state = MULTIPART_ERROR;
                return -1;
            }

            /* Move unprocessed data to the beginning of the buffer */
            memmove(ctx->buffer, ctx->buf_start, ctx->buf_end - ctx->buf_start);
            ctx->buf_end -= ctx->buf_start - ctx->buffer;
            ctx->buf_start = ctx->buffer;

            /* Top up the buffer */
            read = HTTPSRV_cgi_read(ctx->ses_handle, ctx->buf_end, ctx->buf_size - (ctx->buf_end - ctx->buf_start));
            if (read == 0)
            {
                /* End od stream */
                ctx->state = MULTIPART_ERROR;
                return -1;
            }
            ctx->buf_end += read;

            /* And restart parsing */
            continue;
        }

        /* Null terminate the line */
        *line_lf = '\0';
        if ((line_lf > line_start) && (*(line_lf - 1) == '\r'))
        {
            /* Discard optional CR */
            *(line_lf - 1) = '\0';
        }

        /* Move start of valid data in the buffer according to data consumed */
        ctx->buf_start = line_lf + 1;

        /* Empty line indicates end of headers */
        if (*line_start == '\0')
        {
            break;
        }

        /* Process the header */
        multipart_proc_header(ctx, line_start);
        num_headers++;
    }

    ctx->state = MULTIPART_EXPECT_DATA;
    return num_headers;
}

static int32_t multipart_read_data(struct multipart_read_ctx *ctx, uint8_t *buffer, int32_t len)
{
    int match_idx  = 0;
    int read_total = 0;

    if (ctx->state == MULTIPART_ERROR)
    {
        return -1;
    }

    if (ctx->state != MULTIPART_EXPECT_DATA)
    {
        return 0;
    }

    /* Copy data from receive buffer to caller buffer while searching for boundary string using a state machine */
    while (read_total != len)
    {
        /* If the buffer contains just partially matched boundary string (or is completely empty) we need to receive
         * more data */
        if (ctx->buf_start + match_idx >= ctx->buf_end)
        {
            uint32_t read;

            /* Move the unprocessed data (partially matched boundary string) to the beginning of the buffer */
            memmove(ctx->buffer, ctx->buf_start, ctx->buf_end - ctx->buf_start);
            ctx->buf_end -= ctx->buf_start - ctx->buffer;
            ctx->buf_start = ctx->buffer;

            /* Top up the buffer */
            read = HTTPSRV_cgi_read(ctx->ses_handle, ctx->buf_end, ctx->buf_size - (ctx->buf_end - ctx->buf_start));
            if (read == 0)
            {
                /* End od stream unexpected at this point */
                ctx->state = MULTIPART_ERROR;
                return -1;
            }
            ctx->buf_end += read;
        }

        /* If there is a match with boundary string */
        if (ctx->buf_start[match_idx] == ctx->boundary[match_idx])
        {
            /* If this is the last character of the bundary string */
            if (++match_idx == ctx->boundary_len)
            {
                /* Boundary found, consume it and exit the loop (end of data part) */
                ctx->buf_start += match_idx;
                break;
            }
            continue;
        }

        /* Mismatch, reset matching index */
        match_idx = 0;

        /* The character is not part of valid boundary string for sure, copy it to the caller provided buffer */
        if (buffer != NULL)
        {
            *buffer++ = *ctx->buf_start;
        }
        ctx->buf_start++;

        read_total++;
    }

    if (match_idx == ctx->boundary_len)
    {
        /* Boundary was matched, presume that headers will follow unless further reading of the stream indicates the
         * processing should stop */
        ctx->state = MULTIPART_EXPECT_HEADERS;

        /* For simplicity of implementation, the closing double dash of last boundary is not strictly required.
           Just read until encountering single dash, LF or end of stream.  */
        do
        {
            /* Make sure the buffer is not empty */
            if (ctx->buf_end == ctx->buf_start)
            {
                uint32_t read;
                ctx->buf_start = ctx->buf_end = ctx->buffer;
                read                          = HTTPSRV_cgi_read(ctx->ses_handle, ctx->buffer, ctx->buf_size);
                if (read == 0)
                {
                    /* End od stream unexpected at this point */
                    ctx->state = MULTIPART_ERROR;
                    break;
                }
                ctx->buf_end += read;
            }
            if (*ctx->buf_start == '-')
            {
                /* Dash found, assume end of multipart content, rest of the buffer will be ignored */
                ctx->state = MULTIPART_END;
                break;
            }
        } while (*ctx->buf_start++ != '\n');
    }

    return (read_total);
}

/* receive update image and store it in the flash partition */
int32_t store_update_image(struct multipart_read_ctx *ctx, uint32_t partition_log_addr, uint32_t partition_size)
{
    int32_t retval = 0;

    uint32_t partition_phys_addr;

    uint32_t chunk_flash_addr;
    int32_t chunk_len;

    uint32_t next_erase_addr;

    /* Page buffers */
    uint32_t page_size;
    uint32_t *page_buffer;

    /* Received/processed data counter */
    uint32_t total_processed = 0;

    /* Preset result code to indicate "no error" */
    int32_t mflash_result = 0;

    /* Obtain physical address of FLASH to perform operations with */
    partition_phys_addr = mflash_drv_log2phys((void *)partition_log_addr, partition_size);
    if (partition_phys_addr == MFLASH_INVALID_ADDRESS)
        return -1;

    /* Check partition alignment */
    if (!mflash_drv_is_sector_aligned(partition_phys_addr) || !mflash_drv_is_sector_aligned(partition_size))
    {
        PRINTF("store_update_image: partition not aligned\r\n");
        return -1;
    }

    /* Allocate page buffer(s) is one go */
    page_size   = MFLASH_PAGE_SIZE;
    page_buffer = httpsrv_mem_alloc(page_size);
    if (page_buffer == NULL)
    {
        PRINTF("store_update_image: page buffer allocation error\r\n");
        return -1;
    }

    /* Pre-set address of area not erased so far */
    next_erase_addr  = partition_phys_addr;
    chunk_flash_addr = partition_phys_addr;
    total_processed  = 0;

    do
    {
        /* The data is epxected for be received by page sized chunks (except for the last one) */
        chunk_len = multipart_read_data(ctx, (uint8_t *)page_buffer, page_size);

        if (chunk_len > 0)
        {
            if (chunk_flash_addr >= partition_phys_addr + partition_size)
            {
                /* Partition boundary exceeded */
                PRINTF("\rstore_update_image: partition boundary exceedded");
                retval = -1;
                break;
            }

            /* Perform erase when encountering next sector */
            if (chunk_flash_addr >= next_erase_addr)
            {
                mflash_result = mflash_drv_sector_erase(next_erase_addr);
                if (mflash_result != 0)
                {
                    break;
                }
                next_erase_addr += MFLASH_SECTOR_SIZE;
            }

            /* Clear the unused portion of the buffer (applicable to the last chunk) */
            if (chunk_len < page_size)
            {
                memset((uint8_t *)page_buffer + chunk_len, 0xff, page_size - chunk_len);
            }

            /* Program the page */
            mflash_result = mflash_drv_page_program(chunk_flash_addr, page_buffer);
            if (mflash_result != 0)
            {
                break;
            }

            total_processed += chunk_len;
            chunk_flash_addr += chunk_len;

            PRINTF("\rstore_update_image: processed %i bytes", total_processed);
        }

    } while (chunk_len == page_size);

    /* If there was error reading multipart content, report failure */
    if ((chunk_len < 0))
    {
        PRINTF("store_update_image: error reading data\r\n");
        retval = -1;
    }

    /* Check result of the last flash operation */
    if (mflash_result != 0)
    {
        /* Error during flash operation */
        PRINTF("\rstore_update_image: FLASH ERROR AT 0x%x\r\n", chunk_flash_addr);
        retval = -1;
    }

    /* Unless retval is already set (to an error code) */
    if (retval == 0)
    {
        PRINTF("\r\nstore_update_image: upload complete\r\n");
        retval = total_processed;
    }

    /* Clean up */
    httpsrv_mem_free(page_buffer);

    return retval;
}

void reboot_timer_callback(TimerHandle_t timer)
{
    PRINTF("SystemReset\r\n");
    vTaskDelay(100 / portTICK_PERIOD_MS);
    NVIC_SystemReset();
}

static int ota_set_testing(enum ota_status_t status)
{
    static TimerHandle_t update_timer = NULL;

    if (status == OTA_STATUS_UPLOADED)
    {
        /* There is an update waiting, instruct bootloader to test it */
        status_t status;
        status = bl_update_image_state(kSwapType_ReadyForTest);
        PRINTF("update_image_state(%i): %i\r\n", kSwapType_ReadyForTest, status);

        if (update_timer == NULL)
        {
            /* Actual reboot is delayed to give the HTTP server a chance to send the content generated by CGI and gracefully
             * close the connection */
            update_timer = xTimerCreate("update_timer", pdMS_TO_TICKS(3000), pdFALSE, NULL, reboot_timer_callback);
            xTimerStart(update_timer, 0);
        }

        return 0;
    }

    return -1;
}

static int ota_set_permanent(enum ota_status_t status)
{
    if (status == OTA_STATUS_TESTING)
    {
        /* There is an update under test, instruct bootloader to make it permanent */
        status_t status;
        status = bl_update_image_state(kSwapType_Permanent);
        PRINTF("update_image_state(%i): %i\r\n", kSwapType_Permanent, status);
        ota_status = OTA_STATUS_NONE;

        return 0;
    }

    return -1;
}

/* Common Gateway Interface callback for OTA update. */
static int cgi_ota_upload(HTTPSRV_CGI_REQ_STRUCT *param)
{
    struct multipart_read_ctx *mpr_ctx;

    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        mpr_ctx = (struct multipart_read_ctx *)httpsrv_mem_alloc(sizeof(struct multipart_read_ctx));
        if (mpr_ctx == NULL)
        {
            response.status_code = HTTPSRV_CODE_INTERNAL_ERROR;
            return (response.content_length);
        }

        multipart_read_init(mpr_ctx, param->ses_handle);

        while ((mpr_ctx->state == MULTIPART_EXPECT_HEADERS) && (response.status_code == HTTPSRV_CODE_OK))
        {
            int headers;
            headers = multipart_read_headers(mpr_ctx);
            if (headers <= 0)
            {
                response.status_code = HTTPSRV_CODE_BAD_REQ;
                break;
            }
            if (0 == strcmp(mpr_ctx->form_data_name, "update_file"))
            {
                partition_t update_partition;
                int32_t stored;
                if (bl_get_update_partition_info(&update_partition) != kStatus_Success)
                {
                    /* Could not get update partition info */
                    PRINTF("Could not get update partition info\r\n");
                    response.status_code = HTTPSRV_CODE_INTERNAL_ERROR;
                }
                else if ((stored = store_update_image(mpr_ctx, update_partition.start, update_partition.size)) <= 0)
                {
                    /* Error during upload */
                    PRINTF("Error during upload\r\n");
                    response.status_code = HTTPSRV_CODE_INTERNAL_ERROR;
                }
                else if (bl_verify_image((void *)update_partition.start, stored) <= 0)
                {
                    /* Image validation failed */
                    PRINTF("Image validation failed\r\n");
                    response.status_code = HTTPSRV_CODE_INTERNAL_ERROR;
                }
                else
                {
                    /* Image ok */
                    ota_status = OTA_STATUS_UPLOADED;
                    ota_set_testing(ota_status);
                }
            }
            else
            {
                /* Discard unknown multipart data block */
                multipart_read_data(mpr_ctx, NULL, -1);
            }
        }

        httpsrv_mem_free(mpr_ctx);

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
//        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
//        response.data_length    = strlen(response.data);
//        HTTPSRV_cgi_write(&response);

//        if (response.status_code == HTTPSRV_CODE_OK)
//        {
//            response.data        = "<html><head><title>File upload successfull!</title>";
//            response.data_length = strlen(response.data);
//        }
//        else
//        {
//            response.data        = "<html><head><title>File upload failed!</title>";
//            response.data_length = strlen(response.data);
//        }
//
//        HTTPSRV_cgi_write(&response);
//        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=ota.shtml\"></head><body></body></html>";
//        response.data_length = strlen(response.data);
//        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for RS-485 settings. */
static int cgi_rs485_settings(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE];

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            /* RS-485 port */
            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "bitrate", cgi_data, sizeof(cgi_data));
            settings.serial[RS1].baudrate = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "databits", cgi_data, sizeof(cgi_data));
            settings.serial[RS1].databits = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "stopbits", cgi_data, sizeof(cgi_data));
            settings.serial[RS1].stopbits = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "parity", cgi_data, sizeof(cgi_data));
            if (strncmp(cgi_data, "none", 4) == 0)
                settings.serial[RS1].parity = PARITY_NONE;
            else if (strncmp(cgi_data, "odd", 3) == 0)
                settings.serial[RS1].parity = PARITY_ODD;
            else if (strncmp(cgi_data, "even", 4) == 0)
                settings.serial[RS1].parity = PARITY_EVEN;
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=rs485.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for Gateway settings. */
static int cgi_gateway_settings(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE];

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            /* RS-485 port */
            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "mode", cgi_data, sizeof(cgi_data));
            if (strncmp(cgi_data, "tcprtu", 6) == 0)
                settings.gateway[RS1].mode = MODE_MODBUS_TCP_RTU;
            else if (strncmp(cgi_data, "rtutcp", 6) == 0)
                settings.gateway[RS1].mode = MODE_MODBUS_RTU_TCP;
            else if (strncmp(cgi_data, "rawtcp", 6) == 0)
                settings.gateway[RS1].mode = MODE_RAW_TCP;
            else if (strncmp(cgi_data, "rtu", 3) == 0)
                settings.gateway[RS1].mode = MODE_MODBUS_RTU;

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "port", cgi_data, sizeof(cgi_data));
            settings.gateway[RS1].port = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "time", cgi_data, sizeof(cgi_data));
            settings.gateway[RS1].timeout = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "resp", cgi_data, sizeof(cgi_data));
            settings.gateway[RS1].response = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "id", cgi_data, sizeof(cgi_data));
            settings.gateway[RS1].id = strtoul(cgi_data, NULL, 10);
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=gateway.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for Network settings. */
static int cgi_network_settings(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE * 2];

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            memset(cgi_data, 0, sizeof(cgi_data));
            memset(settings.network.ip_addr, 0, sizeof(settings.network.ip_addr));
            cgi_get_varval(buffer, "ip", cgi_data, sizeof(cgi_data));
            strcpy(settings.network.ip_addr, cgi_data);

            memset(cgi_data, 0, sizeof(cgi_data));
            memset(settings.network.ip_mask, 0, sizeof(settings.network.ip_mask));
            cgi_get_varval(buffer, "mask", cgi_data, sizeof(cgi_data));
            strcpy(settings.network.ip_mask, cgi_data);

            memset(cgi_data, 0, sizeof(cgi_data));
            memset(settings.network.ip_gtw, 0, sizeof(settings.network.ip_gtw));
            cgi_get_varval(buffer, "gtw", cgi_data, sizeof(cgi_data));
            strcpy(settings.network.ip_gtw, cgi_data);
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=network.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for Reboot. */
static int cgi_restart(HTTPSRV_CGI_REQ_STRUCT *param)
{
    static TimerHandle_t reboot_timer = NULL;
    bool reboot = false;

    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE * 2];

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            if (strncmp(buffer, "reboot", 6) == 0)
            {
                reboot = true;
            }
            else if (strncmp(buffer, "save", 4) == 0)
            {
                settings_save(&settings);
                reboot = true;
            }
            else if (strncmp(buffer, "reset", 5) == 0)
            {
                settings_reset();
                reboot = true;
            }
            else if (strncmp(buffer, "wifi", 4) == 0)
            {
                GPIO_PinWrite(GPIO3, 26U, 0U);
                hlk_flag = true;
            }

            if (reboot)
            {
                if (reboot_timer == NULL)
                {
                    /* Actual reboot is delayed to give the HTTP server a chance to send the content generated by CGI and gracefully
                     * close the connection */
                    reboot_timer = xTimerCreate("reboot_timer", pdMS_TO_TICKS(1000), pdFALSE, NULL, reboot_timer_callback);
                    xTimerStart(reboot_timer, 0);
                }
            }
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=reboot.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for Serial settings. */
static int cgi_serial_settings(HTTPSRV_CGI_REQ_STRUCT *param)
{
    static TimerHandle_t serial_timer = NULL;

    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE * 2];

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "mac_1", cgi_data, sizeof(cgi_data));
            identity.mac[1] = strtoul(cgi_data, NULL, 16);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "mac_0", cgi_data, sizeof(cgi_data));
            identity.mac[0] = strtoul(cgi_data, NULL, 16);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "sn", cgi_data, sizeof(cgi_data));
            identity.sn = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "hw", cgi_data, sizeof(cgi_data));
            char *tok = strtok(cgi_data, ".");
            identity.hw[1] = strtoul(tok, NULL, 10);
            tok = strtok(NULL, ".");
            identity.hw[0] = strtoul(tok, NULL, 10);

            settings_identity_settings(&identity, &settings);
            settings_identity_save(&identity);

            if (serial_timer == NULL)
            {
                /* Actual reboot is delayed to give the HTTP server a chance to send the content generated by CGI and gracefully
                 * close the connection */
                serial_timer = xTimerCreate("serial_timer", pdMS_TO_TICKS(1000), pdFALSE, NULL, reboot_timer_callback);
                xTimerStart(serial_timer, 0);
            }
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=serial.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for switch settings. */
static int cgi_switch_settings(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE * 2];
        char *en[4] = {"en_1", "en_2", "en_3", "en_4"};
        char *an[4] = {"an_1", "an_2", "an_3", "an_4"};
        char *pause[4] = {"pause_1", "pause_2", "pause_3", "pause_4"};
        char *dpx[4] = {"dpxc_1", "dpxc_2", "dpxc_3", "dpxc_4"};
        char *spd[4] = {"spdc_1", "spdc_2", "spdc_3", "spdc_4"};
        uint32_t port_order[4] = {1, 2, 3, 4};

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            for (int i = 0; i < 4; i++)
            {
                memset(cgi_data, 0, sizeof(cgi_data));
                cgi_get_varval(buffer, en[i], cgi_data, sizeof(cgi_data));
                settings.rtl[i].en = strtoul(cgi_data, NULL, 10);

                memset(cgi_data, 0, sizeof(cgi_data));
                cgi_get_varval(buffer, an[i], cgi_data, sizeof(cgi_data));
                settings.rtl[i].an = strtoul(cgi_data, NULL, 10);

                memset(cgi_data, 0, sizeof(cgi_data));
                cgi_get_varval(buffer, pause[i], cgi_data, sizeof(cgi_data));
                settings.rtl[i].pause = strtoul(cgi_data, NULL, 10);

                memset(cgi_data, 0, sizeof(cgi_data));
                cgi_get_varval(buffer, dpx[i], cgi_data, sizeof(cgi_data));
                settings.rtl[i].duplex = strtoul(cgi_data, NULL, 10);

                memset(cgi_data, 0, sizeof(cgi_data));
                cgi_get_varval(buffer, spd[i], cgi_data, sizeof(cgi_data));
                settings.rtl[i].speed = strtoul(cgi_data, NULL, 10);
            }

            for (uint32_t i = 0; i < 4; i++)
                PHY_RTL8306_SetPortStatus(main_mdio_handle, port_order[i], &settings.rtl[i]);
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=switch.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for calibration settings. */
static int cgi_calibr_out(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE * 2];
        charger_calibr_t cal;

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "volt_out_11", cgi_data, sizeof(cgi_data));
            cal.ina.volt_x[0] = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "volt_out_12", cgi_data, sizeof(cgi_data));
            cal.ina.volt_y[0] = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "volt_out_21", cgi_data, sizeof(cgi_data));
            cal.ina.volt_x[1] = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "volt_out_22", cgi_data, sizeof(cgi_data));
            cal.ina.volt_y[1] = strtoul(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "curr_out_11", cgi_data, sizeof(cgi_data));
            cal.ina.curr_x[0] = (uint16_t)strtol(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "curr_out_12", cgi_data, sizeof(cgi_data));
            cal.ina.curr_y[0] = (uint16_t)strtol(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "curr_out_21", cgi_data, sizeof(cgi_data));
            cal.ina.curr_x[1] = (uint16_t)strtol(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "curr_out_22", cgi_data, sizeof(cgi_data));
            cal.ina.curr_y[1] = (uint16_t)strtol(cgi_data, NULL, 10);

            WriterLock(charger_lock);
            charger.calibr_val[4] = cal.ina.curr_x[0];
            charger.calibr_val[5] = cal.ina.curr_x[1];
            charger.calibr_val[6] = cal.ina.curr_y[0];
            charger.calibr_val[7] = cal.ina.curr_y[1];
            charger.calibr_val[8] = cal.ina.volt_x[0];
            charger.calibr_val[9] = cal.ina.volt_x[1];
            charger.calibr_val[10] = cal.ina.volt_y[0];
            charger.calibr_val[11] = cal.ina.volt_y[1];
            charger.ina_calibr_active = true;
            charger.data.cal.ina = cal.ina;
            WriterUnlock(charger_lock);
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=calibr.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

static int cgi_calibr_bat(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE * 2];
        charger_calibr_t cal;

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "curr_bat_11", cgi_data, sizeof(cgi_data));
            cal.bq.curr_x[0] = (uint16_t)strtol(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "curr_bat_12", cgi_data, sizeof(cgi_data));
            cal.bq.curr_y[0] = (uint16_t)strtol(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "curr_bat_21", cgi_data, sizeof(cgi_data));
            cal.bq.curr_x[1] = (uint16_t)strtol(cgi_data, NULL, 10);

            memset(cgi_data, 0, sizeof(cgi_data));
            cgi_get_varval(buffer, "curr_bat_22", cgi_data, sizeof(cgi_data));
            cal.bq.curr_y[1] = (uint16_t)strtol(cgi_data, NULL, 10);

            WriterLock(charger_lock);
            charger.calibr_val[0] = cal.bq.curr_x[0];
            charger.calibr_val[1] = cal.bq.curr_x[1];
            charger.calibr_val[2] = cal.bq.curr_y[0];
            charger.calibr_val[3] = cal.bq.curr_y[1];
            charger.bq_calibr_active = true;
            charger.data.cal.bq = cal.bq;
            WriterUnlock(charger_lock);
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=calibr.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for calibration json. */
static int cgi_calibr_json(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_GET)
    {
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        charger_struct_t chg_temp;

        ReaderLock(charger_lock);
        chg_temp = charger;
        ReaderUnlock(charger_lock);

        sprintf(buffer, "{\"vout_\":[%u,%u],\"cout_\":[%d,%d],\"cbat_\":[%d,%d]}",
                (uint16_t)(chg_temp.data.ina.voltage),
                (uint16_t)(charger_calc_voltage(chg_temp.data.ina.voltage, chg_temp.data.cal)),
                (int16_t)(chg_temp.data.ina.current),
                (int16_t)(charger_calc_current((int16_t)chg_temp.data.ina.current, chg_temp.data.cal)),
                (int16_t)chg_temp.data.bq_curr_raw,
                (int16_t)chg_temp.data.bq.current);

        response.content_type   = HTTPSRV_CONTENT_TYPE_PLAIN;
        response.data           = buffer;
        response.data_length    = strlen(response.data);
        response.content_length = response.data_length;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

static TimerHandle_t output_timer = NULL;

void output_timer_callback(TimerHandle_t timer)
{
    GPIO_PinWrite(GPIO1, 0U, 0);
    xTimerDelete(timer, 0);
    output_timer = NULL;
}

/* Common Gateway Interface callback for Output management. */
static int cgi_output(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};
        char cgi_data[MIN_BUF_SIZE * 2];
        bool enable = false;
        uint32_t time;

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            if (strncmp(buffer, "on", 2) == 0)
            {
                GPIO_PinWrite(GPIO1, 0U, 0);
            }
            else if (strncmp(buffer, "off", 3) == 0)
            {
                GPIO_PinWrite(GPIO1, 0U, 1);
            }
            else if (strncmp(buffer, "enable", 6) == 0)
            {
                enable = true;
                memset(cgi_data, 0, sizeof(cgi_data));
                cgi_get_varval(buffer, "enable", cgi_data, sizeof(cgi_data));
                settings.out.enable = strtoul(cgi_data, NULL, 10);
            }
            else if (strncmp(buffer, "time", 4) == 0)
            {
                memset(cgi_data, 0, sizeof(cgi_data));
                cgi_get_varval(buffer, "time", cgi_data, sizeof(cgi_data));
                time = strtoul(cgi_data, NULL, 10);
                time *= 1000;

                if (output_timer == NULL)
                {
                    GPIO_PinWrite(GPIO1, 0U, 1);
                    output_timer = xTimerCreate("output_timer", pdMS_TO_TICKS(time), pdFALSE, NULL, output_timer_callback);
                    xTimerStart(output_timer, 0);
                }
            }
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);

        if (enable)
            response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=output.shtml\"></head><body></body></html>";
        else
            response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=main.shtml\"></head><body></body></html>";

        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/* Common Gateway Interface callback for Update Mode. */
static int cgi_update_mode(HTTPSRV_CGI_REQ_STRUCT *param)
{
    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        uint32_t length = 0;
        uint32_t read;
        char buffer[CGI_DATA_LENGTH_MAX] = {0};

        length = param->content_length;
        read = HTTPSRV_cgi_read(param->ses_handle, buffer, (length > sizeof(buffer)) ? sizeof(buffer) : length);

        if (read > 0)
        {
            if (strncmp(buffer, "upd_mode", 8) == 0)
            {
                WriterLock(charger_lock);
                charger.update_active = true;
                WriterUnlock(charger_lock);
            }
        }

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data           = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\">";
        response.data_length    = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<html><head><title>Success</title>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data        = "<meta http-equiv=\"refresh\" content=\"0; url=battery.shtml\"></head><body></body></html>";
        response.data_length = strlen(response.data);
        HTTPSRV_cgi_write(&response);
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

/*!
 * @brief service function
 */
static void update_thread(void *arg)
{
    uint8_t buff[MFLASH_PAGE_SIZE];
    uint32_t addr;
    stm32_err_t err;

    LWIP_UNUSED_ARG(arg);

    vTaskDelay(pdMS_TO_TICKS(500));

    stm32_init();

    err = stm32_erase_memory(EX_EMEM_COMMAND, 0, 256);
    if (err == STM32_ERR_OK)
    {
        PRINTF("STM32: Mass erase completed successfully!\r\n");

        addr = FLASH_AREA_STM32_ADDR;

        for (uint16_t i = 0; i < FLASH_AREA_STM32_SIZE; i += MFLASH_PAGE_SIZE)
        {
            flash_read(addr + i, (uint32_t *)buff, MFLASH_PAGE_SIZE);
            err = stm32_write_memory(TARGET_FLASH_START_ADDRESS + i, buff, MFLASH_PAGE_SIZE);
            if (err != STM32_ERR_OK)
                PRINTF("STM32: Address write error = 0x%08X\r\n", TARGET_FLASH_START_ADDRESS + i);
        }
    }

    stm32_go(TARGET_FLASH_START_ADDRESS);

    vTaskDelete(NULL);
}

/* Common Gateway Interface callback for STM32 update. */
static int cgi_update(HTTPSRV_CGI_REQ_STRUCT *param)
{
    struct multipart_read_ctx *mpr_ctx;

    HTTPSRV_CGI_RES_STRUCT response = {0};
    response.ses_handle             = param->ses_handle;
    response.status_code            = HTTPSRV_CODE_OK;

    if (param->request_method == HTTPSRV_REQ_POST)
    {
        mpr_ctx = (struct multipart_read_ctx *)httpsrv_mem_alloc(sizeof(struct multipart_read_ctx));
        if (mpr_ctx == NULL)
        {
            response.status_code = HTTPSRV_CODE_INTERNAL_ERROR;
            return (response.content_length);
        }

        multipart_read_init(mpr_ctx, param->ses_handle);

        while ((mpr_ctx->state == MULTIPART_EXPECT_HEADERS) && (response.status_code == HTTPSRV_CODE_OK))
        {
            int headers;
            headers = multipart_read_headers(mpr_ctx);
            if (headers <= 0)
            {
                response.status_code = HTTPSRV_CODE_BAD_REQ;
                break;
            }
            if (0 == strcmp(mpr_ctx->form_data_name, "update_file"))
            {
                partition_t update_partition;
                int32_t stored;

                update_partition.start = BOOT_FLASH_BASE | FLASH_AREA_STM32_ADDR;
                update_partition.size  = FLASH_AREA_STM32_SIZE;

                if ((stored = store_update_image(mpr_ctx, update_partition.start, update_partition.size)) <= 0)
                {
                    /* Error during upload */
                    PRINTF("Error during upload\r\n");
                    response.status_code = HTTPSRV_CODE_INTERNAL_ERROR;
                }

                if (sys_thread_new("update", update_thread, NULL, 1024, DEFAULT_THREAD_PRIO) == NULL)
                    LWIP_ASSERT("cgi_update(): Task creation failed.", 0);
            }
            else
            {
                /* Discard unknown multipart data block */
                multipart_read_data(mpr_ctx, NULL, -1);
            }
        }

        httpsrv_mem_free(mpr_ctx);

        /* Write the response using chunked transmission coding. */
        response.content_type = HTTPSRV_CONTENT_TYPE_HTML;
        /* Set content length to -1 to indicate unknown content length. */
        response.content_length = -1;
        response.data_length = 0;
        HTTPSRV_cgi_write(&response);
    }

    return (response.content_length);
}

static bool cgi_get_varval(char *src, char *var_name, char *dst, uint32_t length)
{
    char *name;
    bool result;
    uint32_t index;
    uint32_t n_length;

    result = false;
    dst[0] = 0;
    name   = src;

    n_length = strlen(var_name);

    while ((name != NULL) && ((name = strstr(name, var_name)) != NULL))
    {
        if (name[n_length] == '=')
        {
            name += n_length + 1;

            index = strcspn(name, "&");
            if (index >= length)
            {
                index = length - 1;
            }
            strncpy(dst, name, index);
            dst[index] = '\0';
            result     = true;
            break;
        }
        else
        {
            name = strchr(name, '&');
        }
    }

    return (result);
}

/* Decode URL encoded string in place. */
static void cgi_urldecode(char *url)
{
    char *src = url;
    char *dst = url;

    while (*src != '\0')
    {
        if ((*src == '%') && (isxdigit((unsigned char)*(src + 1))) && (isxdigit((unsigned char)*(src + 2))))
        {
            *src       = *(src + 1);
            *(src + 1) = *(src + 2);
            *(src + 2) = '\0';
            *dst++     = strtol(src, NULL, 16);
            src += 3;
        }
        else
        {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
}

#if HTTPSRV_CFG_MBEDTLS_ENABLE
static HTTPSRV_TLS_PARAM_STRUCT tls_params;
#endif

/*!
 * @brief Initializes server.
 */
static void http_server_socket_init(void)
{
    HTTPSRV_PARAM_STRUCT params;
    uint32_t httpsrv_handle;

    /* Init Fs*/
    HTTPSRV_FS_init(httpsrv_fs_data);

    /* Init HTTPSRV parameters.*/
    memset(&params, 0, sizeof(params));
    params.root_dir   = "";
    params.index_page = "/index.html";
    params.auth_table  = auth_realms;
    params.cgi_lnk_tbl = cgi_lnk_tbl;
    params.ssi_lnk_tbl = ssi_lnk_tbl;
#if HTTPSRV_CFG_MBEDTLS_ENABLE
    tls_params.certificate_buffer      = (const unsigned char *)mbedtls_test_srv_crt;
    tls_params.certificate_buffer_size = mbedtls_test_srv_crt_len;
    tls_params.private_key_buffer      = (const unsigned char *)mbedtls_test_srv_key;
    tls_params.private_key_buffer_size = mbedtls_test_srv_key_len;

    params.tls_param = &tls_params;
#endif
    /* Init HTTP Server.*/
    httpsrv_handle = HTTPSRV_init(&params);
    if (httpsrv_handle == 0)
    {
        LWIP_PLATFORM_DIAG(("HTTPSRV_init() is Failed"));
    }
}

/*!
 * @brief Initializes lwIP stack.
 */
int initNetwork(void);

/*!
 * @brief The main function containing server thread.
 */
static void main_thread(void *arg)
{
    LWIP_UNUSED_ARG(arg);

    initNetwork();

    http_server_socket_init();

    PHY_RTL8306_InitSwitch(main_mdio_handle, &settings.rtl[0]);

    vTaskDelete(NULL);
}

/*!
 * @brief The oled display function
 */
static void oled_display_thread(void *arg)
{
    LWIP_UNUSED_ARG(arg);

    oled_display_init();

    while (1)
    {
        oled_display_routine();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    vTaskDelete(NULL);
}

/*!
 * @brief Serial port function
 */
static void serial_thread(void *arg)
{
    uint32_t port = (uint32_t)arg;

    serial_init(port);

    while (1)
    {
        serial_routine(port);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    vTaskDelete(NULL);
}

/*!
 * @brief TCP server function
 */
static void tcp_server_thread(void *arg)
{
    LWIP_UNUSED_ARG(arg);
    int socket;

    socket = tcp_server_init(TCP_PORT);

    while (1)
    {
        tcp_server_routine(socket);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    vTaskDelete(NULL);
}

/*!
 * @brief UDP server function
 */
static void udp_server_thread(void *arg)
{
    LWIP_UNUSED_ARG(arg);
    int socket;

    socket = udp_server_init(UDP_PORT);

    while (1)
    {
        udp_server_routine(socket);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    vTaskDelete(NULL);
}

static void reset_routine(uint64_t curr_time)
{
    static uint64_t reset_prev_time = 0;
    static bool reset_flag = false;
    uint32_t reset_button;

    reset_button = GPIO_PinRead(GPIO2, 2U);
    if (!reset_button)
    {
        if (!reset_flag)
        {
            reset_flag = true;
            reset_prev_time = curr_time;
        }
        if ((reset_prev_time != 0) && ((curr_time - reset_prev_time) > 5000))
        {
            settings_reset();
            NVIC_SystemReset();
        }
    }
    else
    {
        reset_prev_time = 0;
        reset_flag = false;
    }
}

static void watchdog_routine(void)
{
    GPIO_PortToggle(GPIO2, (1UL << 15U));
}

static void led_routine(void)
{
    static uint8_t led_counter = 0;

    if (led_counter++ >= 5)
    {
        led_counter = 0;
        GPIO_PortToggle(GPIO1, (1UL << 9U));
    }
}

static void hlk_reset_routine(void)
{
    static uint16_t hlk_counter = 0;

    if (hlk_flag)
    {
        if (hlk_counter++ >= 100)
        {
            hlk_flag = false;
            GPIO_PinWrite(GPIO3, 26U, 1U);
        }
    }
    else
    {
        hlk_counter = 0;
    }
}

static void rs_led_routine(void)
{
    bool led_state;
    static bool prev_state;

    led_state = (GPIO_PinRead(GPIO2, 30U) == 0) ? true : false;

    if (led_state)
    {
        if (rs_recv_flag)
        {
            rs_recv_flag = false;

            if (!prev_state)
            {
                prev_state = true;
                GPIO_PinWrite(GPIO1, 15U, 1);
                return;
            }
            prev_state = false;
            GPIO_PinWrite(GPIO1, 15U, 0);
        }
        else
        {
            prev_state = true;
            GPIO_PinWrite(GPIO1, 15U, 1);
        }
    }
    else
    {
        GPIO_PinWrite(GPIO1, 15U, 0);
    }
}

/*!
 * @brief service function
 */
static void service_thread(void *arg)
{
    LWIP_UNUSED_ARG(arg);
    uint64_t curr_time;

    while (1)
    {
        curr_time = global_tick_counter;
        reset_routine(curr_time);
        watchdog_routine();
        led_routine();
        rs_led_routine();
        hlk_reset_routine();
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    vTaskDelete(NULL);
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;

    PRINTF("FreeRTOS: stack overflow occurred in %s\r\n", pcTaskName);
    taskDISABLE_INTERRUPTS();
    for (;;);
}

void vApplicationMallocFailedHook(void)
{
    PRINTF("FreeRTOS malloc() failed\r\n");
    taskDISABLE_INTERRUPTS();
    for (;;);
}

/*!
 * @brief Main function.
 */
int main(void)
{
    uint32_t state;

    BOARD_ConfigMPU();
    BOARD_InitBootPins();
    BOARD_InitBootClocks();
    BOARD_InitDebugConsole();
    BOARD_InitModuleClock();
    BOARD_InitBootPeripherals();

    NVIC_SetPriority(LPSPI1_IRQn, 9);
    NVIC_SetPriority(DMA0_DMA16_IRQn, 9);
    NVIC_SetPriority(DMA1_DMA17_IRQn, 9);

    NVIC_SetPriority(LPUART2_IRQn, 8);
    NVIC_SetPriority(DMA2_DMA18_IRQn, 8);
    NVIC_SetPriority(DMA3_DMA19_IRQn, 8);

    NVIC_SetPriority(LPUART1_IRQn, 8);
    NVIC_SetPriority(DMA4_DMA20_IRQn, 8);
    NVIC_SetPriority(DMA5_DMA21_IRQn, 8);

    NVIC_SetPriority(LPI2C1_IRQn, 7);

    IOMUXC_EnableMode(IOMUXC_GPR, kIOMUXC_GPR_ENET1TxClkOutputDir, true);

    /* ENET_RST */
    GPIO_WritePinOutput(GPIO1, 2, 0);
    delay();
    GPIO_WritePinOutput(GPIO1, 2, 1);
    CRYPTO_InitHardware();

    mflash_drv_init();

    /* Query bootloader for state */
    if (bl_get_image_state(&state) != kStatus_Success)
    {
        /* Error retrieving status, the bootloader might not be installed correctly */
        ota_status = OTA_STATUS_BOOTLOADER_ERROR;
    }
    else if (state == kSwapType_Testing)
    {
        /* Device is executing in test mode */
        ota_status = OTA_STATUS_TESTING;
        ota_set_permanent(ota_status);
    }

    settings_init(&settings);

    if (!settings.out.enable)
        GPIO_PinWrite(GPIO1, 0U, 1);

    charger_lock = CreateReadWriteLockPreferWriter();

    PRINTF("Build " __DATE__ " " __TIME__ "\r\n");
    PRINTF("CPU clock frequency = %u Hz\r\n", CLOCK_GetCpuClkFreq());

    /* create server thread in RTOS */
    if (sys_thread_new("main", main_thread, NULL, HTTPD_STACKSIZE, HTTPD_PRIORITY) == NULL)
        LWIP_ASSERT("main(): Task creation failed.", 0);

    oled_display_task = sys_thread_new("oled_display", oled_display_thread, NULL, OLED_DISPLAY_STACKSIZE, DEFAULT_THREAD_PRIO);
    if (oled_display_task == NULL)
        LWIP_ASSERT("main(): Task creation failed.", 0);

    if (sys_thread_new("serial_rs1", serial_thread, (void *)RS1, SERIAL_STACKSIZE, DEFAULT_THREAD_PRIO) == NULL)
        LWIP_ASSERT("main(): Task creation failed.", 0);

    if (sys_thread_new("serial_rs2", serial_thread, (void *)RS2, SERIAL_STACKSIZE, DEFAULT_THREAD_PRIO) == NULL)
        LWIP_ASSERT("main(): Task creation failed.", 0);

    if (sys_thread_new("tcp_server", tcp_server_thread, NULL, TCP_SERVER_STACKSIZE, DEFAULT_THREAD_PRIO) == NULL)
        LWIP_ASSERT("main(): Task creation failed.", 0);

    if (sys_thread_new("udp_server", udp_server_thread, NULL, UDP_SERVER_STACKSIZE, DEFAULT_THREAD_PRIO) == NULL)
        LWIP_ASSERT("main(): Task creation failed.", 0);

    if (sys_thread_new("service", service_thread, NULL, 256, DEFAULT_THREAD_PRIO) == NULL)
        LWIP_ASSERT("main(): Task creation failed.", 0);

    /* run RTOS */
    vTaskStartScheduler();

    /* should not reach this statement */
    for (;;)
        ;
}
