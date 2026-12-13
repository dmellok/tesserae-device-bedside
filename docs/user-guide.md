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
- **When an alarm rings:** the orange key, or a press of the knob, stops it. A grey key, or a turn of the knob, snoozes.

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

### 2. Give the panel an access token

With a token the panel reads and switches Home Assistant's entities itself, and you pick them from a list. This needs the firmware after 0.11.0.

1. In Home Assistant, open your profile (bottom left) › Security › Long-lived access tokens › **Create token**. Copy it: it is shown once.
2. In the web app, open **Home Assistant** (on a phone: Device › Home Assistant). Enter Home Assistant's address as a number, such as `http://192.168.1.10:8123`, paste the token, and press **Save and connect**. The card says *connected*.

### 3. Choose your lights and A/C

On the same card, under **Lights and A/C**:

1. Press **Choose lights** and tick one or more (six at most). Lights are dimmed from the panel; a switch or anything else in the list is turned on and off with them.
2. Press **Choose the A/C** and pick your climate entity. Tick the fan speed box only if your A/C's fan modes are auto, low, medium and high.

**Try it.** Press **Switch the lights**: your lights follow within a second or two. Switch one in Home Assistant: the panel follows within about ten seconds.

Things to know:

- When the dawn chorus starts before an alarm, the panel turns its Lights on at 30 %, so your lights come up with the birds.
- The panel's A/C modes are cool, heat, fan and dry. If the A/C is put into another mode in Home Assistant (auto, for example), the panel keeps showing the last mode it knows until you change it from the panel.
- If you would sooner not give the panel a token, the card's **Without a token** section writes two automations that do the same over MQTT. Use one way or the other, not both.

### 4. Choose what the Live page shows

Open **Live dashboard** (next to the Home Assistant card) and press a row to pick its entity:

- **Outside:** a weather entity. It gives the temperature and conditions, and from its forecast today's high and low and the chance of rain by the hour.
- **Bedroom:** a temperature and a humidity sensor. The tile's title can be changed if the panel lives in another room.
- **Home:** up to four things to keep an eye on, each with your own name: a lock, a door or window sensor, a garage door, a washing machine. For each, choose whether it needs you unless it is locked, closed or off, needs you when it reads done or finished, or is only shown. The tile turns black and names the first one that needs you. Rows left empty are not shown.
- **Reminders:** on the left any value with your own name for it (bin night, for example), and on the right a calendar's next event.

The value each row has now is shown beside it, so you can see at once that the right entity is picked.

### 5. Your own automations

The panel's device page in Home Assistant has an **Events** entity. It reports when the wake-up window starts (`prewake`), when the alarm rings, is snoozed or is stopped, when thunder rolls, and when mains power drops or returns. Use it as a trigger for anything else you want the house to do.

## The dashboard

Your Tesserae server draws the dashboard, and the panel fetches it. Nothing on the panel needs changing when you edit it.

- **Edit it** in Tesserae, in the browser. Keep the page at 1872 × 1404. When you save, the panel picks the new version up on its next check.
- **More than one:** bind as many dashboards to the panel as you like in Tesserae. **Menu › Dashboard** on the panel lists them, beside **Live**, the page the panel draws itself.
- **The panel's own strip** of controls sits over the dashboard. Where it sits and what it shows are under **Settings › Home screen**. *Full bleed* gives the dashboard the whole screen, with only a small black pill in one corner: the time, the next alarm, and an icon while the sleep sound plays. Press a key and the pill grows for three seconds to say what the key did, with the four keys' names beside it. **Pill corner** picks the corner; top right puts the names under the keys themselves. Keep that corner of the dashboard clear, about 620 × 140 pixels.
- **The look of the menus** is under **Settings › Display › Theme**.

## The keys

**Settings › Keys and knob** on the panel, or the **Buttons** page in the web app.

- Each grey key has a press action and a hold action: sleep sound, radio, lights, A/C, night mode, next or previous dashboard, skip the next alarm, open a menu page, and more.
- **Knob hold** can be set as well.
- **Hold hints** chooses how the top bar shows what holding a key does, next to what a press does: *Slash*, *Corner*, *Corner tab*, *Split key*, *Two rows*, or *Off*. A key with no hold action looks as it always has.
- **Reverse knob** (under **Menus** on the panel) makes turning the knob go the other way, if it feels backwards to you.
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
