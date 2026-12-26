# ivx-plugin

Installs plugins from a listing on a **development image** (IVX-HMI §19.1). A product
image gets its plugins from the platform's update service, not from this tool, and
does not carry it: it is a CMake project of its own, not part of the top-level build.
What it installs is files: a persona, and what a plugin brings for Nina. A plugin with a
view is a node, with a process and a place in Theia's tree, and comes with its package:
this tool refuses it (since 26 December 2026, when the old form, a module served by a
plugin host, went).

```
ivx-plugin list                     the image's, the installed, the listed; why one does not fit
ivx-plugin install NAME[@VERSION]   with what it brings
ivx-plugin remove NAME              the plugin, its settings and what else it kept (an update keeps them)
ivx-plugin verify                   every installed file against its record; no network
ivx-plugin check TREE               the plugins of an image that is being built, TREE its root; no network
```

Exit 0: done. 1: refused, with the reason on stderr, or `verify` or `check` found something.
2: usage. As root, since the plugins' folder is root's.

## What decides

`/etc/ivx/platform.yaml` (`ivi-core/README.md`) says whether installing is allowed,
and names the listing by repository and commit. `--commit` takes another commit; a
branch is refused. `--base URL` takes the listing's folder from another address, a
`file:///` one too, and then no commit vouches for it.

The listing is `marketplace.json`, schema 1, and the files are at
`packages/NAME/VERSION/PATH` beside it. The strict check of a listing is its
repository's; this tool refuses what would harm the device and ignores keys it does
not know.

| Refused before a file is fetched | Refused by the bytes |
|---|---|
| the image does not allow installing | a file missing, short, long, or with another SHA-256; a redirect |
| the listing has its sources only (`source`, and no files): it comes with the image | |
| it is installed from another listing, or nobody knows from which: remove it first | |
| the image has a plugin of that name | a manifest IVI Core would refuse (its own code reads it) |
| | a `nina/` that lacks a part (one that only reads has no rules), or whose `prompt.md` has more than 2048 bytes |
| | a persona (`kind: persona`) with a file that no persona has, without one that each has, with a face that lacks `neutral.webp`, or of more than 8 MiB |
| not for `ivx`; withdrawn; not in the listing | another version than listed; targets without `ivx` |
| a facility or a system part is missing | a facility or a system part missing that the listing did not name |
| no view for this machine with exactly this Qt | a view: a node's, which comes with its package; an `id` that another plugin has, also one that comes with it |
| a circle in what plugins bring; a path that is not plain names | rules for Nina (`skill`): not in this version |
| | `preinstalled` or `removable` otherwise in the listing than in `plugin.yaml` |

A plugin whose `plugin.yaml` says `removable: false` is updated and never removed.

`check` is for an image's build, which has no installer at work: every manifest as IVI Core reads it, no `id` and no QML module
twice, `nina/` and a persona whole. The image may be another machine's; whether a view's library is that plugin's is not looked at.
A plugin that the image has no part for (a page where there is no web engine) is named and is no fault.

## Where it writes

Everything goes to `/var/lib/ivx/plugins/.new` first, is flushed to the disk, and then
one rename puts a plugin in place, or exchanges it with the old version. A kill or a
power cut leaves the old plugin, the new one or none; the next run removes what was
left in `.new`, which IVI Core does not read. What a plugin brings is put in place
before it, so a cut between two never leaves a plugin without what it needs. One
ivx-plugin at a time, by a lock.

`installed.json` in the plugin's folder is the record: the version, the files with
their hashes, and where they came from. `verify` compares with it, so it finds an
accident, not somebody who also changes the record.

## Who acts on it

Nobody at once. IVI Core and ivx-audiod read the folders when they start; the
plugin's host is the supervisor's to start and stop (IVX-HMI §19.2), from the
installed folders. This tool starts and stops nothing and says what to restart.

`python3 plugin-tool/mutate.py` takes each rule away in turn; the test must notice.
