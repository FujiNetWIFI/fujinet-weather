#include <string.h>
#include <stdio.h>

#include "fujinet-network.h"
#include "weatherdefs.h"
#include "ipapi.h"
#include "gfx.h"
#include "strutil.h"

extern int err;

char ip_url[] = "N:http://ip-api.com/json/?fields=status,city,regionName,countryCode,lon,lat";

void get_location(LOCATION *loc)
{
	char buf[LINE_LEN];
	char message[LINE_LEN];
	int t;

	for (t = 0; t < 3; t++)
	{
		err = network_open(ip_url, OPEN_MODE_READ, OPEN_TRANS_NONE);
		if (err == 0)
		{
			err = network_json_parse(ip_url);
			if (err == 0)
				break;
			network_close(ip_url);
			if (t == 2)
				handle_err("ip-api parse");
		}
		else
		{
			network_close(ip_url);
			if (t == 2)
				handle_err("ip-api open");
		}
	}

	memset(buf, 0, LINE_LEN);

	network_json_query(ip_url, "/status", buf);
	if (strcmp(buf, "success") != 0)
	{
		memset(buf, 0, LINE_LEN);
		network_json_query(ip_url, "/message", buf);
		network_close(ip_url);
		sprintf(message, "ip-api(%s)", buf);
		err = 0xff;
		handle_err(message);
	}

	network_json_query(ip_url, "/city", loc->city);
	network_json_query(ip_url, "/countryCode", loc->countryCode);
	network_json_query(ip_url, "/lon", loc->lon);
	network_json_query(ip_url, "/regionName", loc->state);
	network_json_query(ip_url, "/lat", loc->lat);

	network_close(ip_url);
}
