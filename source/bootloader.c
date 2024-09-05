
/* Include files */
#include "bootloader.h"
#include "fsl_lpuart.h"
#include "fsl_debug_console.h"
#include "serial.h"

stm32_err_t stm32_send_init_seq(void);

stm32_err_t stm32_port_serial_write(const uint8_t *pData, size_t Size)
{
    serial_stm32_write(pData, Size);

    return STM32_ERR_OK;
}

stm32_err_t stm32_port_serial_read(uint8_t *pData, size_t Size)
{
    serial_stm32_read(pData, Size);

    return STM32_ERR_OK;
}

stm32_err_t stm32_init(void)
{
    return stm32_send_init_seq();
}

stm32_err_t stm32_get_ack(void)
{
	/* Local Variables */
	uint8_t byte;


	/* Receives ACK/NACK Byte with a defined Timeout */
	if (stm32_port_serial_read((uint8_t *)&byte, 1) != STM32_ERR_OK)
	{
		/* Print a debug message in case of fail to read ACK byte */
		PRINTF("STM32: Failed to read ACK byte\r\n");
		return STM32_ERR_UNKNOWN;
	}

	if (byte == BL_ACK)
	{
		return STM32_ERR_OK;
	}
	else if (byte == BL_NAK)
	{
		return STM32_ERR_NACK;
	}
	else
	{
		PRINTF("STM32: Got byte 0x%02x instead of ACK\r\n", byte);
		return STM32_ERR_UNKNOWN;
	}
}

stm32_err_t stm32_send_command(const uint8_t cmd)
{
	/* Local Variables */
	stm32_err_t s_err;
	uint8_t cmd_frame[2];

	/* Sends cmd command */
	cmd_frame[0] = cmd;

	/* Sends bitwise XOR of cmd and 0xFF - Simple error-checking mechanism */
	cmd_frame[1] = cmd ^ 0xFF;

	/* Sends cmd frame over UART */
	stm32_port_serial_write(cmd_frame, 2U);

	/* Receives ACK/NACK byte within a given time and registers it */
	s_err = stm32_get_ack();

	/* In case of ACK, returns Status OK */
	if (s_err == STM32_ERR_OK)
		return STM32_ERR_OK;

	/* Prints debug messages in case of Status different than OK */
	if (s_err == STM32_ERR_NACK)
		PRINTF("STM32: Got NACK from device on command 0x%02x\r\n", cmd);
	else
		PRINTF("STM32: Unexpected reply from device on command 0x%02x\r\n", cmd);

	return STM32_ERR_UNKNOWN;
}

stm32_err_t stm32_read_memory(uint32_t address,	uint8_t data[], unsigned int len)
{
	/* Local Variables */
	uint8_t buf[5];

	/* If len equals to 0, returns Status OK and ends function execution */
	if (!len)
		return STM32_ERR_OK;

	/* If len > 256, prints debug message with the length limit and returns Status Unknown */
	if (len > 256)
	{
		PRINTF("STM32: Error: READ length limit at 256 bytes\r\n");
		return STM32_ERR_UNKNOWN;
	}

	if (stm32_send_command(RMEM_COMMAND) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Sends the address to be read */

	/* Byte 3: MSB */
	buf[0] = address >> 24;
	/* Byte 4 */
	buf[1] = (address >> 16) & 0xFF;
	/* Byte 5 */
	buf[2] = (address >> 8) & 0xFF;
	/* Byte 6: LSB */
	buf[3] = address & 0xFF;

	/* Performs checksum by performing a bitwise XOR between bytes 3 - 6*/
	buf[4] = buf[0] ^ buf[1] ^ buf[2] ^ buf[3];

	/* Sends the above address over UART and checks the returned Status */
	if (stm32_port_serial_write(buf, 5) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Receives ACK/NACK byte within a given time and checks the returned Status */
	if (stm32_get_ack() != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Sends the number of bytes to be read - 1 and checks the returned Status */
	if (stm32_send_command(len - 1) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Receives the data over UART and checks the returned Status */
	if( stm32_port_serial_read(data, len) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	return STM32_ERR_OK;
}

stm32_err_t stm32_write_memory(uint32_t address, const uint8_t data[], unsigned int len)
{
	/* Local Variables */
	uint8_t cs, buf[256 + 2];
	unsigned int i, aligned_len;
	stm32_err_t s_err;

	/* If len equals to 0, returns Status OK and ends function execution */
	if (!len)
		return STM32_ERR_OK;

	/* If len > 256, prints debug message with the length limit and returns Status Unknown */
	if (len > 256)
	{
		PRINTF("STM32: Error: WRITE length limit at 256 bytes\r\n");
		return STM32_ERR_UNKNOWN;
	}

	/* All write operations must be Word-aligned (32bit aligned) */
	/* Checks if address or len are correctly aligned */
	if (address & 0x3 || len & 0x3)
	{
		PRINTF("STM32: Error: WRITE address and length must be 4 byte aligned\r\n");
		return STM32_ERR_UNKNOWN;
	}

	if (stm32_send_command(WMEM_COMMAND) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Sends the address to be written */
	/* The & 0xFF operation masks the address value with 0xFF - Taking only the least significant 8 bits */

	/* Byte 3: MSB */
	buf[0] = address >> 24;
	/* Byte 4 */
	buf[1] = (address >> 16) & 0xFF;
	/* Byte 5 */
	buf[2] = (address >> 8) & 0xFF;
	/* Byte 6: LSB */
	buf[3] = address & 0xFF;

	/* Performs checksum by performing a bitwise XOR between bytes 3 - 6*/
	buf[4] = buf[0] ^ buf[1] ^ buf[2] ^ buf[3];

	/* Sends the above address over UART and checks the returned Status */
	if (stm32_port_serial_write(buf, 5) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Receives ACK/NACK byte within a given time and checks the returned Status */
	if (stm32_get_ack() != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Calculates the aligned length of the data to write */
	aligned_len = (len + 3) & ~3;

	/* Calculates checksum value */
	cs = aligned_len - 1;

	/* Sets the first byte of the buf array to the checksum value calculated previously */
	buf[0] = aligned_len - 1;

	/* Loop that iterates over the lenght len  */
	for (i = 0; i < len; i++) {

		/* Calculates the checksum for the current data by performing a bitwise XOR operation between the current byte of data and the current value of the checksum */
		cs ^= data[i];
		buf[i + 1] = data[i];
	}

	/* Padding data - It iterates over the remaining bytes of data */
	for (i = len; i < aligned_len; i++) {
		cs ^= 0xFF;
		buf[i + 1] = 0xFF;
	}

	/* Registers checksum value */
	buf[aligned_len + 1] = cs;

	/* Sends the number of aligned bytes to be written and checks the returned Status */
	if (stm32_port_serial_write(buf, aligned_len + 2) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Receives ACK/NACK byte within a given timeout and checks the returned Status */
	s_err = stm32_get_ack();

	/* In case of Status different than OK, it returns Status "Unknown" */
	if (s_err != STM32_ERR_OK) {
		return STM32_ERR_UNKNOWN;
	}

	/* Returns Status OK */
	return STM32_ERR_OK;
}

stm32_err_t stm32_send_init_seq(void)
{
	/* Local Variables */
	stm32_err_t s_err;
	uint8_t cmd = BL_UART_SOF;

	/* Send BL_UART_SOF Command */
	/* Check Returned Status */
	if (stm32_port_serial_write(&cmd, 1) != STM32_ERR_OK)
	{
		/* In case of Status different than "OK", print a debug message */
		PRINTF("STM32: Failed to send init the device\r\n");
		return STM32_ERR_UNKNOWN;
	}

	/* Receives ACK/NACK byte within a given timeout and checks the returned Status */
	s_err = stm32_get_ack();

	/* Check Returned Status */
	if (s_err != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	PRINTF("STM32: Success in init the device\r\n");

	/* Returns Status "OK" */
	return STM32_ERR_OK;
}

stm32_err_t stm32_erase_memory(uint8_t cmd, uint16_t spage, uint16_t pages)
{
	/* Local Variables */
	stm32_err_t s_err;
	stm32_err_t  p_err;

	/* If pages equals to 0, returns Status OK and ends function execution */
	if (!pages)
		return STM32_ERR_OK;

	/* This function sends the Erase Memory Command with a given timeout and checks Status returned */
	if (stm32_send_command(EX_EMEM_COMMAND) != STM32_ERR_OK)
	{
		PRINTF("STM32: Can't initiate chip erase!\r\n");
		return STM32_ERR_UNKNOWN;
	}

	/* Executes this statement in case of cmd = 0x44 */
	if (cmd == EX_EMEM_COMMAND) {
		if (pages == 0xFFFF) {
			uint8_t buf[3];

			/* 0xFFFF - To use Global Mass Erase */
			buf[0] = 0xFF;
			buf[1] = 0xFF;
			/* Checksum byte */
			buf[2] = 0x00;

			/* Sends the above bytes over UART and checks the returned Status */
			if (stm32_port_serial_write(buf, 3) != STM32_ERR_OK)
			{
				PRINTF("STM32: Mass erase error.\r\n");
				return STM32_ERR_UNKNOWN;
			}

			/* Receives ACK/NACK byte within a given timeout and checks the returned Status */
			s_err = stm32_get_ack();

			/* Prints debug message in case of Status different than OK received and returns Status Unknown */
			if (s_err != STM32_ERR_OK)
			{
				PRINTF("STM32: Mass erase failed. Try specifying the number of pages to be erased.\r\n");
				return STM32_ERR_UNKNOWN;
			}

			return STM32_ERR_OK;
		}

		/* Local Variables */
		uint16_t pg_num;
		uint8_t pg_byte;
		uint8_t cs = 0;
		uint8_t *buf;
		int i = 0;

		buf = malloc(2 + 2 * pages + 1);
		if (!buf)
			return STM32_ERR_UNKNOWN;

		/* Number of pages to be erased - 1, on two bytes, with MSB first */
		pg_byte = (pages - 1) >> 8;
		buf[i++] = pg_byte;
		cs ^= pg_byte;
		pg_byte = (pages - 1) & 0xFF;
		buf[i++] = pg_byte;
		cs ^= pg_byte;

		for (pg_num = spage; pg_num < spage + pages; pg_num++) {
			pg_byte = pg_num >> 8;
			cs ^= pg_byte;
			buf[i++] = pg_byte;
			pg_byte = pg_num & 0xFF;
			cs ^= pg_byte;
			buf[i++] = pg_byte;
		}
		buf[i++] = cs;

		/* Sends the buffer buf over UART and checks the returned Status */
		p_err = stm32_port_serial_write(buf, i);
		free(buf);

		/* Prints debug message in case of Status different than OK received and returns Status Unknown */
		if (p_err != STM32_ERR_OK)
		{
			PRINTF("STM32: Page-by-page erase error.\r\n");
			return STM32_ERR_UNKNOWN;
		}

		/* Receives ACK/NACK byte within a given timeout and checks the returned Status */
		s_err = stm32_get_ack();

		/* Prints debug message in case of Status different than OK received and returns Status Unknown */
		if (s_err != STM32_ERR_OK)
		{
			PRINTF("STM32: Page-by-page erase failed. Check the maximum pages your device supports.\r\n");
			return STM32_ERR_UNKNOWN;
		}

		return STM32_ERR_OK;
	}

	/* Regular Erase (0x43 command) */

	if (pages == 0xFFFF) {
		s_err = stm32_send_command(0xFF);
		if (s_err != STM32_ERR_OK) {
			return STM32_ERR_UNKNOWN;
		}
		return STM32_ERR_OK;
	} else {
		uint8_t cs = 0;
		uint8_t pg_num;
		uint8_t *buf;
		int i = 0;

		buf = malloc(1 + pages + 1);
		if (!buf)
			return STM32_ERR_UNKNOWN;

		buf[i++] = pages - 1;
		cs ^= (pages-1);
		for (pg_num = spage; pg_num < (pages + spage); pg_num++) {
			buf[i++] = pg_num;
			cs ^= pg_num;
		}
		buf[i++] = cs;

		/* Sends the buffer buf over UART and checks the returned Status */
		p_err = stm32_port_serial_write(buf, i);

		free(buf);

		/* Prints debug message in case of Status different than OK received and returns Status Unknown */
		if (p_err != STM32_ERR_OK)
		{
			PRINTF("STM32: Erase failed.\r\n");
			return STM32_ERR_UNKNOWN;
		}

		/* Receives ACK/NACK byte within a given timeout and checks the returned Status */
		s_err = stm32_get_ack();

		/* Prints debug message in case of Status different than OK received and returns Status Unknown */
		if (s_err != STM32_ERR_OK)
			return STM32_ERR_UNKNOWN;

		return STM32_ERR_OK;
	}
}

stm32_err_t stm32_go(uint32_t address)
{
	/* Local Variable */
	uint8_t buf[5];

	if (stm32_send_command(GO_COMMAND) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;
	/* Byte 3: MSB */
	buf[0] = address >> 24;
	/* Byte 4 */
	buf[1] = (address >> 16) & 0xFF;
	/* Byte 5 */
	buf[2] = (address >> 8) & 0xFF;
	/* Byte 6: LSB */
	buf[3] = address & 0xFF;

	/* Performs checksum by performing a bitwise XOR between bytes 3 - 6*/
	buf[4] = buf[0] ^ buf[1] ^ buf[2] ^ buf[3];

	/* Sends the above address over UART and checks the returned Status */
	if (stm32_port_serial_write(buf, 5) != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	/* Receives ACK/NACK byte within a given timeout and checks the returned Status */
	if (stm32_get_ack() != STM32_ERR_OK)
		return STM32_ERR_UNKNOWN;

	PRINTF("STM32: Device successfully booted!\r\n\n");

	/* Returns Status OK */
	return STM32_ERR_OK;
}
