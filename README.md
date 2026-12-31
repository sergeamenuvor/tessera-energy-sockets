# Energy sockets for Tessera

The sockets of your Home Assistant Energy dashboard on a wall display: the day as a ring of 24 hours, what each socket used, and
what they take now.

![A whole page](preview/page.png)

- Each bar is an hour, noon at the top and midnight at the foot, in the colours Home Assistant gives your sockets.
- The list says whose colour is whose, what each socket takes now and what it used.
- A tap on a socket or on an hour shows that one alone. The arrows go to other days.
- After a minute and a half without a tap it goes back to today by itself.

It needs no settings. The sockets, their names and which one hangs behind which come from the Energy dashboard.

## Set up

1. In Home Assistant, add your sockets to the Energy dashboard as individual devices, if they are not there yet. For the watts of this
   moment, give each device its power sensor in the same place.
2. In Tessera open **Plugins**, **Add with a link**, and paste `https://github.com/sergeamenuvor/tessera-energy-sockets`.
   Add the plugin to your screen and let Tessera build it.
3. Put the tile **Energy sockets** on a page. As a whole page it shows everything; a smaller tile opens that page with a tap.

Without GitHub: copy this folder into Tessera's folder `tessera-plugins` and call it `energy_sockets`.

| Setting | What |
|---|---|
| Price of a kWh | Shows what the day cost. Empty: no costs. |
| Currency | A sign such as € goes before the amount, a word such as kr after it. |

## Good to know

- Made for Waveshare's 7-inch screens (ESP32-S3-Touch-LCD-7 and 7B, ESP32-P4 7 and 7B), lying down or standing up. It was drawn and
  tapped through on Tessera's test bench for these four, not yet on a real screen.
- It needs Tessera 0.4.114 or newer (plugin API 0.32).
- It reads up to 16 sockets. The watts are read every 20 seconds while the tile is on the glass, and what was used every five minutes.
- The hours come from Home Assistant's statistics, so the hour that runs can be a few minutes behind.
- A socket with others behind it (a power strip) counts without them, as in Home Assistant, and says "rest" behind its name.

## Tests

`tests/day_test.cpp` tries the sums and the ring on a computer (its first line says how), and `tests/make_preview.py` writes the
sample data in `preview.yaml`.

## What it may do

It only asks Home Assistant: for the devices of the Energy dashboard (`energy/get_prefs`), for what they used
(`recorder/statistics_during_period`) and for what their power sensors say (`history/history_during_period`). It switches nothing, and
nothing goes to the internet.
