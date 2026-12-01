#include <stdio.h>
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"

void	app_main(void)
{
	uint8_t	buffer[128];
	int		len = 0;

	ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
	while (1)
	{
		len = uart_read_bytes(UART_NUM_0, buffer, sizeof(buffer) - 1, pdMS_TO_TICKS(1000));
		if (len > 0)
		{
			buffer[len] = '\0';
			printf("Received %d bytes: ", len);
			for (int i = 0; i < len; i++)
				printf("%02X ", buffer[i]);
			printf("\n");
        }
	}
}
