# The weather (plugin 5, `system.weather`)

The forecast of the car's area from MET Norway, after a person has allowed it in the settings. The answer is kept: it is
the car's, whoever sits in it. Without it nothing goes out, and the process does not even ask where the car is.
In work (s-c79583d8): not in an image yet.

| Written by hand | What |
|---|---|
| `forecast/` | what the weather does: plain C++ |
| `system/weather/package.art` | the model. After a change: `plugins/generate plugins/weather` |
| `apps/WeatherPlugin/impl/` | the process |
| `apps/WeatherView/impl/` | the view's node: the plugin's messages as the state |
| `web/` | the panels, a page (ivi-core/README.md): Nina Live's weather card as it is (`live/`, NOTICE), the person's yes, and Live's one line for Home |
| `qml/` | the native panels from before; nothing shows them any more, and they go when the page is seen in a guest |
| `tests/node-plugin/own/weather.cpp` | its own test, beside the check that every plugin has |

Not there yet, and what each waits for:

- the car's own place: the Vehicle Observer (s-e069938d) is a design; `//vehicle` has its stand-in, and `stand_in` in the
  state says so to the screen and to Nina
- an image: `add_subdirectory(plugins/weather)` in the top `CMakeLists.txt` comes with its package. It needs libcurl,
  nlohmann-json, the certificates, and in the emulator `-DIVX_VEHICLE_STANDIN=ON` with an entry for `vehicle-standin`

Nina reads the weather with two tools (`nina/`, by nina-controller) and has no deed in it, so there are no rules.
`scripts/with-nina weather` tries it with her.

`forecast/` is plain C++ with its tests and a mutation check (`forecast/mutate.py`):

- `Forecast`: Met.no's answer read, all or nothing; the words, the step that holds now, the days, the next rain.
- `Source`: when a forecast is asked for, for where, and what becomes of the answer. It has no network of its own.

## Whom it asks

| In the process's environment | |
|---|---|
| `IVX_WEATHER_CONTACT` | an address or a page at which MET Norway reaches whoever runs this; its terms ask for it, and it goes out in the User-Agent. The image's setting. **Without it the service is not asked** |
| `IVX_WEATHER_FROM` | a stand-in, `http://127.0.0.1:18005`: `weather-standin` (CMake `-DIVX_WEATHER_STANDIN=ON`), for the emulator and never for a car. Its weather is invented, and the state (`invented`), the screen and Nina say so |

## What leaves the car

- Nothing, until the person has said yes for this plugin. A no forgets the place and the forecast at once.
- Then the place in whole tenths of a degree (about 11 km north to south), to one service: `api.met.no`. Nina Live asks
  Open-Meteo as well, for the chance of rain; the car does not, so that one company less learns where it is.
- A car that crosses into the next tenth keeps its forecast until it is due; two tenths on, it asks anew.
- Not before the answer's `Expires`, at least 30 minutes; after failures 1, 2, 4 up to 30 minutes.

The data are the Norwegian Meteorological Institute's, CC BY 4.0: the panel must name it.
