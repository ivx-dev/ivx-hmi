# The weather (plugin 5, `system.weather`)

In work (s-c79583d8). The process runs, attaches to IVI Core and shows its state; it asks for no forecast yet.

| Written by hand | What |
|---|---|
| `forecast/` | what the weather does: plain C++ |
| `system/weather/package.art` | the model. After a change: `plugins/generate plugins/weather` |
| `apps/WeatherPlugin/impl/` | the process |
| `apps/WeatherView/impl/`, `qml/` | the view |
| `tests/node-plugin/own/weather.cpp` | its own test, beside the check that every plugin has |

Not there yet, and what each waits for:

- the car's own place: the Vehicle Observer (s-e069938d) is a design; `//vehicle` has its stand-in, and `stand_in` in the
  state says so to the screen and to Nina
- the request itself: `plugins/common/net`
- the person's yes kept over a restart: the settings that all plugins share. Until then every start begins with a no
- a card for Home and the days: the common frame and controls

Nina reads the weather with two tools (`nina/`, by nina-controller) and has no deed in it, so there are no rules.
`scripts/with-nina weather` tries it with her.

`forecast/` is plain C++ with its tests and a mutation check (`forecast/mutate.py`):

- `Forecast`: Met.no's answer read, all or nothing; the words, the step that holds now, the days, the next rain.
- `Source`: when a forecast is asked for, for where, and what becomes of the answer. It has no network of its own.

## What leaves the car

- Nothing, until the person has said yes for this plugin. A no forgets the place and the forecast at once.
- Then the place in whole tenths of a degree (about 11 km north to south), to one service: `api.met.no`. Nina Live asks
  Open-Meteo as well, for the chance of rain; the car does not, so that one company less learns where it is.
- A car that crosses into the next tenth keeps its forecast until it is due; two tenths on, it asks anew.
- Not before the answer's `Expires`, at least 30 minutes; after failures 1, 2, 4 up to 30 minutes.

The data are the Norwegian Meteorological Institute's, CC BY 4.0: the panel must name it.
