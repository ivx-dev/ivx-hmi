# test-air

A plugin for the tests alone, id 65002; no image has it. A stand-in for a car's air: three zones (driver, passenger, rear)
with a temperature and a fan each. It is the first plugin with things (`things:` and `thing:` in `nina/tools.yaml`): each
deed of Nina is about one zone and is settled against that zone's part of the state. The deeds on a real car's air are to
be written against it (s-9421bfa0, step 6).

What became of the last request on a setting is kept by the process, in six words: none, asked, confirmed, refused, not
seen, overtaken. It is `asked` before the request is answered. Then the car, which is played here too, answers after
300 ms; when it is silent, the request is `not seen` after 1.5 s.

| `call` of the view, for a test | What |
|---|---|
| `car {takes: confirmed, refused or notSeen}` | how the car takes every request from now on |
| `hand {zone, celsius}` | somebody turns the knob: what was asked before is overtaken. A tap on a zone is one degree more |
| `set {zone, celsius}`, `fan {zone, percent}`, `off {zone}` | the deeds, without Nina |

`nina/` is that of nina-car's `core/carcore/port/testthings/test-air`, whose tests judge its deeds with the stand-in
`warden`. `hand` and `car` are not in it. After a change of its rules: `plugins/build-rules test_air`.

```sh
scripts/bazel test --lockfile_mode=error //tests/node-plugin:test_air_test //tests/node-plugin:test_air_own_test
scripts/with-nina test_air
```
