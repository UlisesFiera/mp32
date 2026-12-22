#include "usb.h"

const char *TAG = "MP32_USB_COMM";
const char *SD_PATH = "/sdcard";
const int MSG_SIZE = 164;

void free_response(t_response *response)
{
	if (!response || !response->data)
		return ;
	for (int i = 0; i < response->data_count; i++)
	{
		if (response->data[i])
			free(response->data[i]);
	}
	free(response->data);
	memset(response, 0, sizeof(t_response));
}

void	build_invalid(t_response *response, int id)
{
	response->id = id;
	strcpy(response->status, "error");
	if (response->message[0] == '\0')
		strcpy(response->message, "Invalid request");
	response->data = NULL;
	response->data_count = 0;
}

void	send_response(t_response *response)
{
	char *json = serialize_response(response);

	if (!json)
		return;
	uart_write_bytes(UART_NUM_0, json, strlen(json));
	uart_write_bytes(UART_NUM_0, "\n", 1);
	cJSON_free(json);
}

void	wait_for_request(char *buffer, size_t size, t_request *request)
{
	size_t		index = 0;
	uint8_t		c;
	int			len = 0;

	while (1)
	{
		len = uart_read_bytes(UART_NUM_0, &c, 1, portMAX_DELAY);
		if (len <= 0)
			continue ;
		if (c == '\n')
		{
			if (index > 0)
				break ;
			continue ;
		}
		if (index < size - 1)
			buffer[index++] = (char)c;
	}
	buffer[index] = '\0';
	if (parse_request(buffer, request) == 0)
	{
		if (strcmp(request->type, "request") != 0)
		{
			strcpy(request->type, "invalid");
			return ;
		}
	}
}

int	listen(void)
{
	char		buffer[500];
	t_request	request = {0};
	t_response	response = {0};
	int			ret = 0;

	wait_for_request(buffer, sizeof(buffer), &request);
	response.id = request.id;
	if (strcmp(request.type, "invalid") == 0)
		ret = 1;
	else if (strcmp(request.type, "request") == 0)
	{
		if (strcmp(request.command, "list") == 0)
			ret = list(&response, &request);
		else if (strcmp(request.command, "put") == 0)
			ret = put(&response, &request);
		else if (strcmp(request.command, "disconnect") == 0)
		{
			ret = -1;
			strcpy(response.message, "Disconnected.");
		}
		else
			ret = 1;
	}
	if (ret == 1)
		build_invalid(&response, request.id);
	send_response(&response);
	free_response(&response);
	return (ret);
}

int	connect(void)
{
	char		buffer[500];
	t_request	request = {0};
	t_response	response = {0};

	wait_for_request(buffer, sizeof(buffer), &request);
	if (strcmp(request.type, "invalid") == 0 || strcmp(request.command, "connect") != 0)
	{
		if (strcmp(request.type, "invalid") != 0)
			strcpy(response.message, "Not connected. Connect first.");
		build_invalid(&response, request.id);
		send_response(&response);
		return (1);
	}
	response.id = request.id;
	strcpy(response.type, "response");
	strcpy(response.status, "ok");
	strcpy(response.message, "Connection accepted. Available commands: list, put, disconnect");
	response.data = NULL;
	response.data_count = 0;
	send_response(&response);
	return (0);
}

void	usb_controller(void)
{
	ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
	log_capacity();
	if (mount_card())
		return ;
	if (test_card())
		return;
	ESP_LOGI(TAG, "SD mounting and USB testing ready.");

	//	Monitor shuts down and 3rd party apps take over the USB communication, 
	//	No LOGS from here onwards. 

	while (1)
	{
		while (connect() == 1)
			continue ;
		while (1)
		{
			if (listen() == -1)
				break ;
		}
	}
}
