/*
 * hapi.h: Home Assistant by its own API, with a long-lived access token.
 *
 * MQTT (ha.h) makes the panel a device in Home Assistant. This is the other
 * direction: the panel reading and switching Home Assistant's entities itself,
 * so nothing has to be written in Home Assistant for it.
 *
 *   - The Live page's tiles: a slot whose source is an entity id is read here
 *     (no MQTT Statestream needed). A weather entity fills the Outside tile,
 *     with its forecast for the high, the low and the hourly chance of rain;
 *     a calendar fills the next event.
 *   - The panel's Lights switch one or more entities (lights are dimmed, and
 *     anything else is switched on and off), and its A/C a climate entity.
 *     Both ways: a change made in the room shows on the panel at the next poll.
 *   - The web app's entity picker: the entities of some domains, as text.
 *
 * Everything is a request through net_rest.c, from the main loop, one at a
 * time. States are polled with one POST /api/template every 10 s.
 *
 * Settings come from the web app as command "hapi", "<field>|<value>":
 *   url|http://192.168.1.10:8123     token|<long-lived access token>
 *   lights|light.a,light.b           ac|climate.bedroom
 *   weather|weather.home             cal|calendar.home
 *   ct|0/1 (lights: warm and night as colour temperature)
 *   fan|0/1 (the A/C's fan speed too)
 * An empty value clears a field. They live in flash blob slot 7.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

void   hapi_init(void);
void   hapi_poll(void);                 /* main loop */
bool   hapi_configure(const char *v);   /* "<field>|<value>" */
bool   hapi_on(void);                   /* an address and a token are set */
/* {"url":..,"has_token":..,"state":..,"error":..,"lights":[..],"ac":..,...} */
size_t hapi_json(char *b, size_t cap);

/* The entities of these domains ("light,switch"), one a line:
 * entity id, name, state and unit, tab-separated. Returns an HTTP status for
 * the web server to pass on (200; 503 when the client is busy, try again;
 * 502, 401, 400), with *out and *len the body (valid until the next call). */
int    hapi_entities(const char *domains, const char **out, size_t *len);
