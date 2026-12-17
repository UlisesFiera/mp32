#include "usb.h"

char	*serialize_response(t_response *response)
{
	cJSON 	*root;
	cJSON 	*data;
	char 	*output;

	root = cJSON_CreateObject();
	cJSON_AddStringToObject(root, "type", "response");
	cJSON_AddNumberToObject(root, "id", response->id);
	cJSON_AddStringToObject(root, "status", response->status);
	if (response->message[0])
		cJSON_AddStringToObject(root, "message", response->message);
	if (response->data_count > 0)
	{
		data = cJSON_AddArrayToObject(root, "data");
		for (int i = 0; i < response->data_count; i++)
			cJSON_AddItemToArray(data,
				cJSON_CreateString(response->data[i]));
	}
	output = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	return (output);
}

int parse_request(const char *buffer, t_request *request)
{
	cJSON	*root;
	cJSON	*item;

	memset(request, 0, sizeof(t_request));
	root = cJSON_Parse(buffer);
	if (!root)
		return (-1);
	item = cJSON_GetObjectItemCaseSensitive(root, "id");
	if (!cJSON_IsNumber(item))
	{
		cJSON_Delete(root);
		return (-1);
	}
	request->id = item->valueint;
	item = cJSON_GetObjectItemCaseSensitive(root, "type");
	if (!cJSON_IsString(item) || strlen(item->valuestring) >= sizeof(request->type))
	{
		cJSON_Delete(root);
		return (-1);
	}
	strcpy(request->type, item->valuestring);
	item = cJSON_GetObjectItemCaseSensitive(root, "command");
	if (!cJSON_IsString(item) || strlen(item->valuestring) >= sizeof(request->command))
	{
		cJSON_Delete(root);
		return (-1);
	}
	strcpy(request->command, item->valuestring);
	item = cJSON_GetObjectItemCaseSensitive(root, "data");
	if (!cJSON_IsString(item) || strlen(item->valuestring) >= sizeof(request->data))
	{
		cJSON_Delete(root);
		return (-1);
	}
	strcpy(request->data, item->valuestring);
	cJSON_Delete(root);
	return (0);
}
