# The live dashboard: feeding it from Home Assistant

The panel's first dashboard, **Live**, is drawn on the device as an asymmetric bento: a large clock tile, a dark Tonight tile, a tall Outside tile with the rain forecast, and three smaller tiles that start out as Bedroom, Home and Reminders. The alarm, sleep timer and sunrise come from the panel itself. The other values come from Home Assistant.

## The quick way: an access token

Give the panel Home Assistant's address and a long-lived access token (web app: **Home Assistant**; on a phone, Device › Home Assistant). Then **Live dashboard** has a picker for every row, listing your entities by name with the value each has now. Nothing has to be written in Home Assistant. `src/hapi.c` reads the chosen entities with one `POST /api/template` every 10 seconds.

| Tile | Rows | Notes |
|---|---|---|
| Outside | a weather entity | Temperature and conditions from its state; today's high and low and the hourly chance of rain from `weather.get_forecasts`, every 15 minutes. An integration with no hourly `precipitation_probability` leaves the chart empty. |
| Bedroom (title can be changed) | temperature, humidity | The A/C line is the panel's own A/C. |
| Home (title can be changed) | four rows, each with your own name | Per row: *needs you unless locked, closed or off*; *needs you when done or finished*; or *only shown*. The tile turns black and names the first row that needs you. Empty rows are skipped. |
| Reminders (title can be changed) | a value with your own name and a second line; a calendar | The calendar's next event when it starts within 36 hours. |

The names and rules are kept on the panel (`live_name`, `live_kind` and `live_title` commands; flash blob slot 8).

The page has four layouts (**Settings → Home screen → Live layout**, or the web app's Home screen card): the **Bento** above; a **Big clock** with the alarm, the sound and the weather in a line each; **Weather**, with the outside and the bedroom beside a tall hourly rain chart; and **Tonight**, the night as a line from now through the sound stopping, the chorus and sunrise to the alarm. **Live colours** inverts any of them to white on black, always or only at night. A key can be bound to *Next Live layout* to step through them.

To evaluate the layouts with populated tiles, turn on **Settings → Home screen → Demo data** on the panel or **Home screen → Demo data** in the web app. The option persists and substitutes realistic sample values; turn it off to return to live values.

## Without a token: MQTT

Every value is also a **source** of its own, listed under *Other sources* in the Live dashboard card. A source filled in there wins over the weather entity and the calendar. A source can be:

- **An entity id,** such as `sensor.bedroom_temperature`. The panel reads it through MQTT Statestream at `homeassistant_states/sensor/bedroom_temperature/state`. The Statestream base topic is set in the same card.
- **Any MQTT topic,** written with a `/`.
- **Empty,** in which case the panel listens on `bedside/live/<tile>`. An automation can publish there. The hourly rain chart and the next calendar event have to arrive this way, because they aren't single entity states.

| Tile | Key | Expects |
|---|---|---|
| Outside | `outside_temp`, `outside_cond`, `outside_high`, `outside_low` | numbers, and a condition such as `rainy` or `partlycloudy` |
| Chance of rain | `rain_hourly` | up to 8 numbers, `70,60,45,30,20,10,5,5` (now, +1 h, ...) |
| Bedroom | `bedroom_temp`, `bedroom_humidity` | numbers; humidity appears beside the A/C state |
| Washing | `washer` | any text; `done`, `finished` or `complete` turn the tile black |
| Security | `front_door`, `back_door`, `garage` | `locked`, `closed`, `off` or `shut` count as shut; anything else turns the tile black |
| Bins | `bins`, `bins_when` | text, such as `Recycling` and `Out tonight` |
| Next event | `next_event` | `HH:MM Title`, such as `09:00 Dentist` |

## Statestream (single entities)

```yaml
mqtt_statestream:
  base_topic: homeassistant_states
  include:
    entities:
      - sensor.bedroom_temperature
      - sensor.bedroom_humidity
      - lock.front_door
      - lock.back_door
      - cover.garage_door
      - sensor.washing_machine_status
```

Then put those entity ids in the matching tiles' sources.

## Automations (forecast and calendar)

```yaml
automation:
  - alias: Bedside panel, forecast
    triggers:
      - trigger: time_pattern
        minutes: "/15"
    actions:
      - action: weather.get_forecasts
        target: { entity_id: weather.home }
        data: { type: hourly }
        response_variable: hourly
      - action: weather.get_forecasts
        target: { entity_id: weather.home }
        data: { type: daily }
        response_variable: daily
      - action: mqtt.publish
        data:
          topic: bedside/live/rain_hourly
          retain: true
          payload: "{{ hourly['weather.home'].forecast[:8] | map(attribute='precipitation_probability') | join(',') }}"
      - action: mqtt.publish
        data: { topic: bedside/live/outside_high, retain: true, payload: "{{ daily['weather.home'].forecast[0].temperature | round(0) }}" }
      - action: mqtt.publish
        data: { topic: bedside/live/outside_low, retain: true, payload: "{{ daily['weather.home'].forecast[0].templow | round(0) }}" }
      - action: mqtt.publish
        data: { topic: bedside/live/outside_temp, retain: true, payload: "{{ state_attr('weather.home', 'temperature') }}" }
      - action: mqtt.publish
        data: { topic: bedside/live/outside_cond, retain: true, payload: "{{ states('weather.home') }}" }

  - alias: Bedside panel, next event
    triggers:
      - trigger: time_pattern
        minutes: "/10"
    actions:
      - action: calendar.get_events
        target: { entity_id: calendar.home }
        data: { duration: { hours: 36 } }
        response_variable: ev
      - action: mqtt.publish
        data:
          topic: bedside/live/next_event
          retain: true
          payload: >-
            {% set e = ev['calendar.home'].events | first %}
            {{ (as_datetime(e.start) | as_local).strftime('%H:%M') ~ ' ' ~ e.summary if e else '' }}
```

Use `retain: true` so the panel has the values as soon as it connects.
