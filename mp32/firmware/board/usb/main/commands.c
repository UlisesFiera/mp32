#include "usb.h"

int	put(t_response *response, t_request *request)
{
	char	*fname;
	char	dest[256];
	char	**list;
	size_t	size = 0;

	if (strlen(request->data) < 1)
	{
		strcpy(response->message, "Missing path to file");
		return (1);
	}
	fname = get_filename(request->data, response->message);
	if (!fname)
		return (1);
	snprintf(dest, sizeof(dest), "%s/%s", SD_PATH, fname);
	if (wait_for_file_size(&size))
	{
		strcpy(response->message, "Invalid file size");
		return (1);
	}
	if (receive_file(dest, size, response->message))
		return (1);
	list = list_files(response->message);
	if (!list)
		return (1);
	size = 0;
	while (list[size++])
		response->data_count++;
	response->data = list;
	strcpy(response->type, "response");
	strcpy(response->status, "ok");
	return (0);
}

int	list(t_response *response, t_request *request)
{
	char	**list;
	int		i;
	
	list = list_files(response->message);
	if (!list)
		return (1);
	strcpy(response->type, "response");
	strcpy(response->status, "ok");
	response->data = list;
	i = 0;
	while (list[i++])
		response->data_count++;
	return (0);
}
