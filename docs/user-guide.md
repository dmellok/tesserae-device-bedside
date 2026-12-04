# Bedside Dashboard: your guide

*For Jorgo, with the finished panel. 3 December 2026. Goes with the [proposal](#file-proposal-md) and the [settings map](#file-settings-map-md) in this gist.*

This covers setting the panel up in your home, linking it to Home Assistant, and the four things you are most likely to change later: the dashboard, what the keys do, the sounds, and the firmware. Every setting is listed in the settings map, so this guide only names the ones you need.

**Contents** · [In the box](#in-the-box) · [Power and battery](#power-and-battery) · [First setup](#first-setup) · [Getting around](#getting-around) · [Home Assistant](#home-assistant) · [The dashboard](#the-dashboard) · [The keys](#the-keys) · [Sounds](#sounds) · [Alarms](#alarms) · [Updates](#updates) · [If something is wrong](#if-something-is-wrong) · [Keycaps, spares and repairs](#keycaps-spares-and-repairs)

---

## In the box

- The panel, assembled.
- A spares box with a sliding lid, holding spare key switches and keycaps: the dot and bar caps, and caps with icons if you would rather have pictures.

It runs from any USB-C phone charger. None is included.

## Power and battery

- **Power in** is the USB-C socket on the back of the plinth. The **power switch** is beside it. Off switches the whole unit off; the battery still charges while the charger is plugged in.
- **On battery** the panel carries on as normal: the sound keeps playing, the alarm still rings, and the screen shows an "on battery" badge. A full charge lasts about two days.
- The second USB-C port, behind the small cover on the back, is the controller's own. It is only for loading firmware by cable, which you should never need.

## First setup

You need your Wi-Fi password and the address of your Tesserae server.

1. **Plug it in and switch it on.** With no Wi-Fi saved, the panel opens its own network, **Bedside-setup-xxxx**, and the screen says how to join it.
2. **Join that network on your phone.** The setup page opens by itself (if it doesn't, go to `http://192.168.4.1`). Pick your Wi-Fi, enter its password and the Tesserae server's address, and save. The panel restarts onto your network.
3. **Follow the setup steps.** The panel now shows a short setup, and its first screen gives the panel's address, such as `http://192.168.1.60`. Open that on your phone: the phone shows the same step, and either one moves both on. The steps are:
   - **Tesserae.** In Tesserae open Settings → Devices → Discovered and press Register beside the panel. Then bind a 1872 × 1404 dashboard to it and press Send.
   - **Time and place.** Time zone, 12 or 24 hours, and the location for sunrise and the weather.
   - **Night.** When night mode comes on by itself.
   - **Alarm.** A first alarm, if you want one.
   - **Home Assistant.** Covered [below](#home-assistant). You can skip it and come back.

Setup can be run again at any time: **Settings › Device › Run setup again** on the panel, or **Device › Wi-Fi › Run setup again** in the web app.

**The web app.** The panel's address in a browser, on a phone or a computer, is its web app: every control and setting, a live copy of the screen, and the files. Bookmark it, or add it to your phone's home screen. Give the panel a fixed address in your router so the bookmark keeps working.

## Getting around

- **Orange key:** MENU. Press for the menu, or to go back. Hold it to go home.
- **Knob:** turn to move, press to choose, hold to go back. On the dashboard, turning it changes the volume.
- **Grey keys:** on the dashboard they do what you have set them to (sleep sound, lights and A/C to start with). In a menu they are Up, Down and Select. The label on the screen under each key says what it will do right now.
- **When an alarm rings:** press the knob to stop it. Any key, or a turn of the knob, snoozes.

The keys can be told apart in the dark by the marks sunk into the caps: one, two and three dots on the grey keys, and a bar on the orange one.

## Home Assistant

This part is optional. With it, the keys and the menu switch your lights and A/C, the panel shows what the room is doing, and the panel appears in Home Assistant as one device with its sounds, alarms and settings.

It needs firmware 0.11.0 or later. The setup's Home Assistant step walks through everything below, and the same controls are in the web app afterwards, under **Device › Home Assistant**.

### 1. Connect the panel to Home Assistant

The panel talks to Home Assistant through an MQTT broker. If you don't have one yet:

1. In Home Assistant, go to Settings › Add-ons › Add-on store, install **Mosquitto broker** and start it.
2. Go to Settings › People › Users › Add user and make a user for the panel, such as `bedside`.
3. Go to Settings › Devices & services. MQTT shows as discovered: press Add, then Submit.

Then, in the panel's setup step (or Device › Home Assistant), enter:

- **MQTT broker:** Home Assistant's IP address (Settings › System › Network). Use the number, not a name ending in `.local`, which the panel can't look up.
- **Port:** 1883.
- **Username and password:** the user you just made.

Press **Save and connect**. When it says *connected*, the panel is listed in Home Assistant under Settings › Devices & services › MQTT.

### 2. Link your lights and A/C

Lights and A/C on the panel are the panel's own controls. One automation in Home Assistant links each of them to yours, in both directions. The panel writes the automations for you:

1. Under **Link your lights and A/C**, type the entity id of your light, such as `light.bedroom`. For several lights, make a group in Home Assistant first (Settings › Devices & services › Helpers › Create helper › Group) and use the group's id.
2. Choose what the lights can do: dim, dim and change from warm to night, or only switch on and off.
3. Press **Copy the lights automation**.
4. In Home Assistant go to Settings › Automations & scenes › Create automation › Create new automation. Open the three dots at the top right and choose **Edit in YAML**. Select everything there, paste, and Save.
5. Do the same for the A/C with its entity id, such as `climate.bedroom`. Tick the fan speed box only if your A/C's fan modes are auto, low, medium and high.

Entity ids are listed in Home Assistant under Settings › Devices & services › Entities.

**Try it.** Press **Switch the lights** on the same page: your light should follow within a second or two. Then switch the light in Home Assistant: the line on the page, and the panel, follow about three seconds later.

Things to know:

- The entity ids you type are kept in that browser only. If you come back on another device, type them again to get the automations.
- If you change the light or the A/C for a different one, make a new automation the same way and delete the old one in Home Assistant.
- When the dawn chorus starts before an alarm, the panel turns its Lights on at 30 %, so your lights come up with the birds.
- The panel's A/C modes are cool, heat, fan and dry. If the A/C is put into another mode in Home Assistant (auto, for example), the panel keeps showing the last mode it knows until you change it from the panel.

### 3. Values for the Live page

The Live page's tiles (bedroom temperature and humidity, doors, washing, bins) read your Home Assistant entities.

1. In the web app, open **Device › Live dashboard** and type an entity id beside each tile you want, such as `sensor.bedroom_temperature`.
2. Under the list the page shows a block for `configuration.yaml`. Copy it into that file in Home Assistant and restart Home Assistant.

The rain chart and the next calendar event need a small automation each. They are written out in [live-dashboard.md](https://github.com/dmellok/tesserae-device-bedside/blob/main/docs/live-dashboard.md).

### 4. Your own automations

The panel's device page in Home Assistant has an **Events** entity. It reports when the wake-up window starts (`prewake`), when the alarm rings, is snoozed or is stopped, when thunder rolls, and when mains power drops or returns. Use it as a trigger for anything else you want the house to do.

## The dashboard

Your Tesserae server draws the dashboard, and the panel fetches it. Nothing on the panel needs changing when you edit it.

- **Edit it** in Tesserae, in the browser. Keep the page at 1872 × 1404. When you save, the panel picks the new version up on its next check.
- **More than one:** bind as many dashboards to the panel as you like in Tesserae. **Menu › Dashboard** on the panel lists them, beside **Live**, the page the panel draws itself.
- **The panel's own strip** of controls sits over the dashboard. Where it sits and what it shows are under **Settings › Home screen**. *Full bleed* gives the dashboard the whole screen, with only a small black pill in one corner: the time, the next alarm, and an icon while the sleep sound plays. Press a key and the pill grows for three seconds to say what the key did, with the four keys' names beside it. **Pill corner** picks the corner; top right puts the names under the keys themselves. Keep that corner of the dashboard clear, about 620 × 140 pixels.
- **The look of the menus** is under **Settings › Display › Theme**.

## The keys

**Settings › Keys and knob** on the panel, or the **Buttons** page in the web app.

- Each grey key has a press action and a hold action: sleep sound, lights, A/C, night mode, next or previous dashboard, skip the next alarm, open a menu page, and more.
- **Knob hold** can be set as well.
- **Key lights:** their brightness, their colour, and what they do at night are in the same place.

The orange key is always MENU.

## Sounds

- **Sleep sound:** **Menu › Sound**. Rain, ocean, noise, wind, your own recording or internet radio, with thunder and a sleep timer.
- **Your own recording:** in the web app, open **Device › Files** and drop in an MP3 or WAV. It is turned into a loop with no audible join. Then choose **Recording** as the sound. There is room for roughly 25 to 30 minutes in total.
- **Radio:** **Menu › Radio** has every SomaFM channel and seven stations of your own. The seven are edited on the web app's Radio page: a name and a stream address each.
- **Tone:** **Settings › Speaker** has presets, a five-band equaliser and a test sound.
- **Volume:** the knob, on the dashboard.

## Alarms

**Menu › Alarms.** Up to four, each with its own days.

- **Wake up early** is how long before the alarm the dawn chorus starts.
- **Dawn chorus** chooses which birds sing, or switches the chorus off.
- **Alarm sound** is what rings once the chorus has built. *Singing bowl*, *Glow*, *Lullaby* and *Soft chime* are the gentle ones; *Beep* and *Digital* are the hardest to sleep through.
- **Skip next alarm** skips one morning without switching the alarm off.

Alarms run on the panel itself. They ring with the Wi-Fi down, with Home Assistant down, and on battery.

## Updates

**Settings › Device › Software** on the panel, or **Device › Software** in the web app.

- **Check for updates** lists the releases, with notes on what each one changes. Choose one and press twice to install it. It takes a few minutes; leave the panel alone until it restarts.
- If an update fails to start, the panel goes back to the version it had by itself.
- **Auto-update overnight** installs new releases at 03:10, and never close to an alarm. It is off to start with.

Your settings, alarms and recordings are kept through an update.

## If something is wrong

| What you see | What to do |
|---|---|
| The screen looks faded or shows a ghost of the last page | Settings › Display › Refresh now. |
| The dashboard is out of date | Check the Tesserae server is running. Settings › Device › Status shows the connection. |
| You have changed your Wi-Fi | Settings › Device › Wi-Fi setup. The panel opens its own network again, as in first setup. It also does this by itself if it can't join the saved network. |
| The lights or A/C don't follow the panel | In the web app, Device › Home Assistant should say *connected*. In Home Assistant, check the two "Bedside panel" automations are there and switched on. |
| You can't find the panel's address | Look in your router's list of devices, or in Home Assistant on the panel's device page (the Visit link). |
| It has stopped responding | Settings › Device › Restart, or switch it off and on at the back. |
| An error screen with a code | Press any key. Note the code and send it to Kayden. |
| You want to start again | Settings › Device › Reset everything. This erases every setting, alarm and pairing, and first setup runs again. |

## Keycaps, spares and repairs

- **Keycaps** pull straight up and push straight on. Each cap is longer on one side of its post than the other: fit it the same way round as its neighbours. Push gently and squarely; the posts are printed and will break if forced at an angle.
- **Switches** are standard Cherry MX type, and so are the spares.
- **The case** is held together with screws threaded into the plastic, so it can be opened and closed again. Don't overtighten them. The project's 3D viewer has a step-by-step assembly guide; taking it apart is the same steps in reverse.
- **Every printed part** can be printed again. The files, and which way up each one prints, are in the project's [`cad/print` folder](https://github.com/dmellok/tesserae-device-bedside/tree/main/cad/print).

**Where everything is**

- Code, releases, print files and wiring: [github.com/dmellok/tesserae-device-bedside](https://github.com/dmellok/tesserae-device-bedside)
- Every setting and its options: the [settings map](#file-settings-map-md)
- How it was built, and the parts list: the [proposal](#file-proposal-md)
