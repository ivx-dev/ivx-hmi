# What a plugin may rely on

A plugin of the car can live in a repository of its own. This is all that it and the car know of each other: its `plugin.yaml`, the
messages on the ports, the view's library, and what a page or a view's QML finds there. What is not named here may change with any commit.

| | Where | Held by |
|---|---|---|
| `plugin.yaml` | [`plugin.schema.json`](plugin.schema.json) | `//tests/protocol:schema_test`: the same verdict as IVI Core's reader |
| the messages | [`plugins/common/proto/system`](../plugins/common/proto/system), made from the models below | the interface's number |
| the view's library | [`ViewLink.h`](../plugins/common/ViewLink.h) | the interface's number |
| a panel's elements | [`ivi-core/catalog`](../ivi-core/catalog/README.md), as `import IVX.Catalog` | the interface's number |
| a panel's `model` | [`HostModel.h`](../ivi-core/HostModel.h) (its properties and `askView`), [`NodeModel.h`](../ivi-core/NodeModel.h) | review alone |
| a button that asks Nina | [INTENTS.md](INTENTS.md): `plugin.yaml`'s `intents`, and [`Intents.h`](../plugins/common/Intents.h) in the plugin's process | the schema; review alone |
| a page's `ivx` | the top of [`ivx.js`](../ivi-core/web/ivx.js), as `/-/ivx.js` | the interface's number: its names |
| a page's way to Nina's panel | [`nina.js`](../ivi-core/web/nina.js), as `/-/nina.js` | review alone |

The interface's number is [`plugins/INTERFACE`](../plugins/INTERFACE): a package asks the car for it, and another number means that every plugin is
built again (`scripts/plugin-interface`). It does not cover the rows held otherwise. `plugins/common` has the libraries that speak all this for
a plugin, and its [README](../plugins/common/README.md) the rules; a new plugin is `plugins/generate`'s.

In Bazel, by `bazel_dep(name = "ivx_hmi")` and a `git_override` at a tag: `@ivx_hmi//protocol:plugin.schema.json`, `@ivx_hmi//protocol:interface`
(the messages and `ViewLink.h`), and `@ivx_hmi//plugins/common`'s targets.

## plugin.yaml

The schema is JSON Schema 2020-12. An editor takes it by a first line in the file:

```yaml
# yaml-language-server: $schema=https://raw.githubusercontent.com/ivx-dev/ivx-hmi/main/protocol/plugin.schema.json
```

It refuses what IVI Core refuses, and takes what it takes. A key at the top that it does not name is not the car's to read, and is let be:
most are Nina's (`skill`, `brings`). In `system`, `view` and what is below them, a key that it does not name is refused.

**What it cannot say, and IVI Core refuses:**

- `name` is the folder's, and a persona's is `persona-` and its `provides.persona`;
- no two `presentations`, menu nodes, `settings` or `services` have one id, key or name, `default_view` is one of `views`, and `configure` a node of `menu`;
- `system.units` names the plugin's own units, and `menu_of` another plugin;
- the files are there: `view/MACHINE/VERSION/LIBRARY`, `web/index.html`, `page` and `before`, and no link leads out of the folder;
- the YAML itself: one document of at most 64 KiB and 32 levels, no key twice, no anchor, alias or tag; `yes`, `no`, `on` and `off` are text.

`avatar: avatar.webp` is the plugin's small picture, in Settings and, from what the ground station says of it, in the marketplace before it is installed. It is a file at
the top of the folder: a still WebP of 128 x 128 pixels, square to its edges, of at most 16 KiB, one for day and night. It is optional; the car leaves out one that is
missing, too large or of another measure, and takes the plugin all the same. An IVI Core from before the line lets it be.

**Where it asks more than IVI Core**, which takes these and loses what they say: `avatar` is that name and no other; `version`, `description`, `category` and `menu_of.under` are
text (`version: 0.10` is a number to YAML: write three, `0.10.0`); the name of a plugin that is no persona has at most 31 characters, for `PluginAttach.name` holds no more and its process
would never be known.

So it is with `intents` ([INTENTS.md](INTENTS.md)): a fault there costs the plugin its buttons to Nina, and nothing else. There the schema does not say that `page` and
`of` name subjects of the plugin, `page` one without an id, and that no two actions have one id.

**Lines that the build reads without a reader of YAML** (`plugins/plugin.cmake`, `plugins/tree.cmake`), so in this form alone:
`id`, `version` and `memory_mb` each on a line of its own, digits and dots without quotes; `  folders: [run, state]`; `  address_families: [netlink]`; `  restart: true`; and

```yaml
  units:
    ivx-my-radio-obex.service:
      address_families: [bluetooth]
```

Refused only on the car, by what it offers: a need or a part that is not there, another audio role than the part's, the role Assistant, an
`id` that another plugin has.

## The messages

The models are ivx's, [`manifests/*.art`](https://github.com/ivx-dev/ivx/tree/main/manifests), and say in full what each field means; the `.proto` and
`.options` here are made from them by `plugins/generate plugins/common`. A text's `max_size` is with its closing zero.

| Package | Between | For |
|---|---|---|
| `ivx_plugin` | plugin, IVI Core, Nina | `Attach`: "I am here"; `PluginStamp`, first in every state; `PluginChanged`; the reasons and links |
| `ivi_core` | who shows the car's plugins, IVI Core | the list of plugins, restart, configure, and the marketplace. Not for a plugin that only does its own |
| `nina_page` | a card that Nina serves, Nina | a page's calls and events, as JSON that IVI Core does not read |
| `profile` | who follows the active profile, `plugins/profile` | whose settings are in use. Behind `IVX_PROFILES`, in no image yet |

| Node | TIPC type | Instance |
|---|---|---|
| a plugin's process | `0xd0495301` | its `id` |
| IVI Core | `0xd0495302` | 0 |
| a plugin's view, in IVI Core's process | `0xd0495302` | its `id` |
| Nina | `0xd0495305` | 0 |

1. The process calls `Attach` at IVI Core's node, and at Nina's if she has something of it, each time one of them appears: `plugin` is its `id`,
   `name` and `version` its `plugin.yaml`'s, `start` a new word for each start of the process, `model` the hash of its messages. IVI Core answers
   `PLUGIN_OK`, or `PLUGIN_NO_SUCH` when no plugin of that `id` and `name` is installed, or `start` is empty. It reads neither `version` nor `model`.
2. The process tells its whole state as an event at each change, with `PluginStamp stamp` first, and answers whoever asks for it. Nothing of a `start`
   that has not attached is shown.
3. The view's node hands the state to IVI Core as a map (`ViewLink::told`), with `active` and `link` of the stamp put to it, and makes the person's calls.

A view's library says for whom it is and for what (`IVX_VIEW_NODE`): the plugin's name, `org.ivx.hmi.View/2` and Qt's version. IVI Core loads no other,
and none of another Theia runtime. In `needs`, that is `ivx-view/2`.
