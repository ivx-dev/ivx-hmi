# Buttons that ask Nina: a plugin's intents

An **intent** is an **action** on a **subject**: "read aloud" this story, "explain" this fault. A plugin declares both in its
`plugin.yaml`. A press on its card belongs to the plugin: its process, the presenter, knows what the press means and sends Nina the
intent. She never hears of a press, and IVI Core has no part in it. She does what is meant as if the person had said it, with all
that she can do: read, look further, ask back, begin something in another plugin. The same list serves the voice: with the story open, "read it
to me" is the same action, by the same rules, with the same line in her log.

```yaml
intents:
  page: news                      # what the page is about while it shows nothing finer
  subjects:
    news:  {class: feed, words: "the news of the car's publishers"}
    story: {class: statement, words: "a news story", read: feeds_news, by: story}
  actions:
    - {id: read_story, of: [story], label: "Read aloud", deed: tell, say: "Read this story to me."}
    - {id: more, of: [story], label: "Tell me more", deed: tell, say: "Tell me more about this story.", may: [web_search]}
```

**A subject** is what is before the person. `class` is what her rules know it as (a way is a `journey`, the news a `feed`, a story or
a fault a `statement`). `read` and `by`: the plugin's own reading tool that gives one of them by its id, and the field for the id; she
always asks it again, so what a page shows never reaches her by itself. Without them there is one, the plugin's own. `address`: the
field of that answer by which another plugin's deed names it. `typed: 120`: it is what the person typed in your field.

**An action** has its button's `label`, its `deed` (`tell`, `begin`, `end`: it must fit the class, or by voice she asks what is meant),
and `say`, the sentence she is given as the person's. `may`: the tools this press is the person's word for. Anything else that
changes something she asks about first. `needs`: tools of other plugins without which the button is not there.

**In the plugin's process.** [`Intents.h`](../plugins/common/Intents.h), on its own thread, so that the plugin never waits for her:
- `send("read_story", "story", key)`: the intent. Of what she does already it is her stop;
- `showing("story", key)` when a story is opened, `showing("news")` when the page is, `left()` when it is no more before the person. So
  "read it to me" by voice is about this story;
- `now()`: whether she can be asked, what she does for an intent of this plugin, and why the last one was not taken, for a few
  seconds. `now().offers("more")` is whether its button is there. Put what your view needs of it into your state, and count each
  change in the state's revision: a view drops a state that is not newer.

The model says `receiver intents requires IntentsEvents` of `system.nina_intents` (`import system.nina_intents.*`); the node joins that
group, says `joined()`, and gives each `IntentsState` to `told()`. Nina does not read these messages out of the plugin, so
`nina_intents.proto` is not among the `protos` of its `plugin_folder` (Bazel), and `nina_intents` stands under `USES`, not `IMPORTS`
(CMake, the build for the car). Otherwise she refuses the plugin; both builds stop on it.

**In QML.** A button calls the plugin like any other: `model.call("ask", {wish: "read_story", story: key})`, and the page says what is
open with `model.call("look", …)`. News is the example, whole: [`Ask.qml`](../plugins/feeds/qml/Ask.qml),
[`Panel.qml`](../plugins/feeds/qml/Panel.qml), and `FeedsAsk`, `FeedsLook` and `FeedsNina` in
[`package.art`](../plugins/feeds/system/feeds/package.art).

Do:
- one button on a card, at most three on a page, each with her sign (`icon: "nina"`) and two or three words;
- give every subject an id that stays the same after a restart, and let `read` answer `PLUGIN_NO_SUCH` when it is no more;
- say in `nina/prompt.md` what she does for each action, and what when a tool is not there;
- leave the button out while `offers()` says no: she is not there, or cannot be reached.

Do not:
- send an intent that no person asked for: not from a timer, not at a start. It is a person's wish, and she takes it for one;
- put words of your content into `say`, `label` or an id. An id is letters, digits and `. _ : / -`, 64 at most;
- make a button for what your page does itself: play, stop, a switch. It is there at once, and works without her;
- list in `may` what the label does not say. "Read aloud" that may also call somebody is a trap.

**Older cars.** `intents` stands at the top of `plugin.yaml`, where an IVI Core or a Nina that does not know it lets it be: the plugin
installs and runs, her node does not answer, and there is no button. A fault in it costs the buttons and not the plugin; the schema
finds it before. The interface's number does not change.

**An intent gives no right.** She takes one only of a plugin that is attached and switched on, of the version she has read, and only what
its signed `plugin.yaml` declares.

**How it goes:** view → the plugin's process → Nina's node `intents` (ivx `manifests/nina_intents.art`; nina-car,
`core/carcore/intents.go`) → her attention (the subject is before both of you) → her voice, her rules, her tools.

**To test it** without her: `intents = True` in `node_plugin` gives the plugin's own check a stand-in for that node, and `rig.nina("able\n")`
and `rig.asked()` ([`standin.cc`](../tests/node-plugin/nina/standin.cc)). With her: `scripts/with-nina feeds`, NF-06.
