# The news (plugin 6, `system.feeds`)

The headlines of a few publishers, to be read aloud and looked at. It only reads: it has no deed, and so no rules.

| Written by hand | What |
|---|---|
| `news/` | what it does: plain C++ with its tests. `Story` reads RSS 1, RSS 2 and Atom; `Fetch` asks a publisher; `News` says when, keeps the stories and picks from them |
| `system/feeds/package.art` | the model. After a change: `plugins/generate plugins/feeds` |
| `apps/FeedsPlugin/impl/` | the process: messages in, messages out |
| `apps/FeedsView/impl/`, `qml/` | the view: `Card` for Home, `Panel` with the stories and the one that is opened |
| `nina/` | Nina's two tools, both reads, and her part of the prompt |
| `tests/node-plugin/own/feeds.cpp`, `feeds_nina.cpp` | its own tests, with publishers of their own (`news/Press.h`) |

```sh
scripts/bazel test --lockfile_mode=error @feeds//... //tests/node-plugin:feeds_test //tests/node-plugin:feeds_own_test
scripts/with-nina feeds
python3 plugins/feeds/news/mutate.py        # each fault put in must be found
```

## What leaves the car

A request for the same page as everybody's, to the four hosts in `plugin.yaml` and no other, also when one of them
sends it elsewhere. A publisher that is switched off is not asked. No cookie, and nothing of the car, the person or what was asked: a search is done here, in what
was read. `news/fetch_test` holds the list in `plugin.yaml` against the one in `news/News.cpp`.

## When it reads

At the start, then every 15 minutes. After a failure 30 s later, doubled each time up to the 15 minutes; after a refusal
(403, 404) in an hour. A question never makes it read, and no answer waits for the network: it is what was read last,
with its age. A story goes when its publisher's feed no longer has it, after two days, and when that feed could not
be read for an hour; all of them go with the process: nothing of a story is written down.

## Which publishers

The list is in the code, `news/News.cpp`, with the hosts in `plugin.yaml`: the demonstration's choice, not settled for
a car that is sold (their terms). The person switches each one on and off in the settings; Nina cannot.

## Not there yet

- In an image: no guest has run it.
- `nina/` tried with her real model.
