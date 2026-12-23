# The weather (plugin 5, `system.weather`)

In work (s-c79583d8). There is no process, view or `nina/` yet: this is what they will call.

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
