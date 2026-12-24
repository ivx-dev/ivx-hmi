# videos

Films of YouTube's, id 17, in Nina Live's video card: the player is YouTube's own, embedded. What is shown is in `web/films.json`, a
playlist or one film by YouTube's id: Nina's own playlist, as Nina Live shows it. Choosing by voice or by search is not here.

- **Only while the car is known to be parked** is there a film on the screen. When it moves the film is gone from the screen at once
  and paused; parked again, it goes on where it was, if it was playing. A player that does not pause within two seconds is ended.
- **The network:** the page and the player's frame in it reach the `hosts` of `plugin.yaml`, by https, and nothing else; no other
  plugin's page reaches them (`ivi-core/README.md`).
- **YouTube's player refuses to play when it is not told who shows it.** `IVX_PAGES_ADDRESS` of the System UI's service says it.
  Which address that is, is the product owner's to say, and it is not said yet. Without it YouTube is asked nothing and the panel says
  "No film is set up in this car".
- **The sound** is the audio service's part `page` (`plugins/common/PageSound.h`): the radio ends for a film, and a film for the radio.

| Written by hand | What |
|---|---|
| `system/videos/package.art` | the model |
| `apps/VideosPlugin/impl/` | the process: the turn at the loudspeakers |
| `apps/VideosView/impl/` | how a state becomes what the page reads |
| `web/` | the page; `web/live/` is Live's, unchanged (NOTICE) |
| `plugin.yaml` | what IVI Core and the image must know of it |

The rest is generated: `plugins/generate plugins/videos`. The tests have a stand-in for YouTube
(`tests/node-plugin/own/videos_page.cpp`) and ask nothing of the real one; `own/videos_real.cpp` plays the real one's film,
by hand: it needs the network.

**In the left pane** (`kind: pane`) and opened it is the same page, from edge to edge: the film as large as its shape allows, its
buttons in one row under it, or beside it where the place is wide, and the cross never on it. In the
small pane, 356 wide, the player is 356 x 200 at the top and plays on: it is shown (YouTube's least is 200 x 200). YouTube allows nothing in front of its
player, and no sound of a film that is not shown. So a film that is hidden is paused; when a fold paused it, it goes on as the pane comes
back.
