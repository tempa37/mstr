#ifndef _INC_BOOTLOADER_H_
#define _INC_BOOTLOADER_H_

#include <string.h>
#include <stdint.h>

#define TARGET_FLASH_START_ADDRESS	0x08000000		/* Sets the FLASH Start Address of the Target device 										*/
#define TARGET_FLASH_END_ADDRESS	0x08007fff		/* Sets the FLASH End Address of the Target device 	 										*/									*/

#define GET_CMD_COMMAND        0x00U
#define GET_VER_COMMAND        0x01U
#define GET_ID_COMMAND         0x02U
#define RMEM_COMMAND           0x11U
#define GO_COMMAND             0x21U
#define WMEM_COMMAND           0x31U
#define EMEM_COMMAND           0x43U
#define EX_EMEM_COMMAND        0x44U
#define SPECIAL_CMD_COMMAND    0x50U
#define EX_SPECIAL_CMD_COMMAND 0x51U
#define WP_COMMAND             0x63U
#define WU_COMMAND             0x73U
#define RP_COMMAND             0x82U
#define RU_COMMAND             0x92U
#define GET_CKSUM_COMMAND      0xA1U
#define NOT_VALID_COMMAND      0xFFU
#define STM32_CMD_GET_LENGTH	17

#define BL_UART_SOF 		   0x7F
#define BL_ACK				   0x79U
#define BL_NAK 				   0x1FU

#define ERASE_ALL    		   0xFFFFU
#define ERASE_BANK1  		   0xFFFEU
#define ERASE_BANK2  		   0xFFFDU

#define DEFAULT_TIMEOUT 100

typedef enum {
	STM32_ERR_OK      = 0x00,
	STM32_ERR_UNKNOWN = 0x01,
	STM32_ERR_NACK    = 0x02,
	STM32_ERR_NO_CMD  = 0x03	/* Command not available in bootloader */
} stm32_err_t;

stm32_err_t stm32_init(void);
stm32_err_t stm32_read_memory(uint32_t address, uint8_t data[], unsigned int len);
stm32_err_t stm32_write_memory(uint32_t address, const uint8_t data[], unsigned int len);
stm32_err_t stm32_erase_memory(uint8_t cmd, uint16_t spage, uint16_t pages);
stm32_err_t stm32_go(uint32_t address);

#endif /* _INC_BOOTLOADER_H_ */
