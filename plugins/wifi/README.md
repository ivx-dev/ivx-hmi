# wifi

The Wi-Fi the car is on (plugin 31, `system.wifi`): the networks, strongest first, a switch, and joining one with its password, also one that
hides its name. It comes with the car (`preinstalled`, not `removable`), has no button in the top bar and is reached by Settings, System,
Wi-Fi. Nina has nothing of it: no `nina/`, no tool, nothing read.

| Written by hand | What |
|---|---|
| `system/wifi/package.art` | the model |
| `apps/WifiPlugin/impl/Wifi.*` | what is done with connman 2.0 (`net.connman`, system bus), and its agent; `Bus.*` is the phone plugin's D-Bus thread |
| `apps/WifiView/impl/` | how a state becomes what the QML reads, and a press becomes a call |
| `qml/Panel.qml` | what the person sees |
| `third_party/sdbus.bzl` | sd-bus for Bazel's build, as the phone plugin pins it; an image's build takes the SDK's libsystemd |

connman keeps what worked (its own files); this plugin keeps nothing.

## The password

From the page to the process in `WifiConnect` or `WifiJoin`, and from there to connman in the answer to its agent's `RequestInput`, for the
network that is being joined and for no other, once. It is in no state, answer, event, log or error text; the copies of ours are wiped when the
message is answered, the agent has answered or the attempt has ended (the page's own strings are Qt's and are freed, not wiped, and so are the
runtime's receive buffers). Theia's tracing records the bytes of a node's messages when somebody switches it on, so both nodes send no trace
records (`set_reporting(false)`). The field is a secret one, shown or not: the keyboard has no voice key there and nobody hears meanwhile.

The agent answers the owner of `net.connman` alone.

## On the image

The process is the supervisor's child as the user `ivx-wifi`, which alone is let to send to `net.connman` (a D-Bus policy file, meta-ivx);
connman's own configuration is as it was.

## Tests

```sh
scripts/bazel test --lockfile_mode=error //tests/node-plugin:wifi_test //tests/node-plugin:wifi_connman_test
```

The second has a stand-in connman on a bus of its own (`tests/node-plugin/wifi_standin.py`, python3-gi) and takes the pictures.
