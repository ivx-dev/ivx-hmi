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

**Collapsed, on Home,** it is as the radio's card: its sign, the film's name and one button (IVI Core's: `ivx.look({act})`). While a
film is on, the player is over that line, 356 x 200 (YouTube's least is 200 x 200). The button puts it on and away; put away it is
paused and goes on where it was. It plays only while all of the player is on the screen: whoever comes Home finds it whole in view;
scrolled away or cut off by a scroll, or behind an opened card, it is paused, Home stays where the hand left it, and the film goes on
when it is whole again. Its button says "play" then: pressed, the film comes into view and goes on.

**In the left pane** (`kind: pane`) and opened it is the same page, from edge to edge: the film as large as its shape allows, its
buttons in one row under it, or beside it where the place is wide, and the cross never on it. YouTube allows nothing in front of its
player, and no sound of a film that is not shown. So a film that nobody sees is paused, and goes on when it is seen again, wherever that
is: opened and then left for Home, it goes on in its card. The moment between two places of the page (0.4 s) does not pause it. While it
waits it keeps its turn of the sound, so whoever takes that meanwhile, the radio, has it: the film is told, stays paused, and is put
away on Home.
