# FM radio (plugin 21, `system.fm_radio`)

IVX-INF 4.2's radio, the service alone: one owner of one tuner. `Band` is describeBand(): plan `eu-fm`, 87.5 to
108.0 MHz in 100 kHz, 50 us de-emphasis, and whether stereo and the station's name (RDS) are known at all. `Tune`,
`Seek`, `CancelSeek`, `SavePreset` and `RecallPreset` act on one tuner session; bounds and the grid are checked here and
the tuner never hears of a frequency off them. A request with an id is done once; the same id with other arguments is a
conflict, and one made at a `tuning` revision that is gone is stale. A tune is pending until the tuner says what is there:
never tuned before. Retuning shuts the gate and drops what was heard of the station before. Level, stereo and name are
each valid on their own and expire after 3 s without a reading. It is audible only with its turn of the audio service,
the gate open and sound heard since: never from a tune's answer alone. Presets are a profile's and its band plan's
(plugins/common/ProfileSettings.h), of the active profile that plugins/profile holds: read before each request that
touches them (`Now`, `SavePreset`, `RecallPreset`) and told at each switch; followed only to a newer epoch, and a switch
makes every request made before it stale. Without that node (`IVX_PROFILES` off) they are the account's, `default`, as
before. `Profile` is refused, always: a request that names a profile is no credential (SEC-T02).

It asks the audio service for its turn as the web radio does (service `fm-tuner`, role Music), and nothing of Nina:
with her core not running it tunes, plays and is heard. It opens no network.

NOT IN AN IMAGE, AND NOTHING DRAWS IT. There is no receiver: the tuner is a stand-in in this process (`fm/StandIn.h`),
seven invented stations with their strengths: one too weak to be a station, one a carrier and silence, one without a
name, one at the top of the band. `IVX_FM_TUNER=rtl-sdr` takes the receiver's port (`fm/RtlSdr.h`), which is open and
BLOCKED: always unavailable until there is a dongle to write it against. A view, Nina's part and the receiver are the
owner's choices (ivx s-fd30baf8).

| Written by hand | What |
|---|---|
| `system/fm_radio/package.art` | the model. After a change: `plugins/generate plugins/fm_radio` |
| `fm/` | what the radio does, without Theia; its test on a test clock: INF-T02, INF-T03, INF-T04, INF-T07 (the stand-in's half), HMI-T10, FM-01, FM-02 |
| `apps/FmRadioPlugin/impl/` | the process: the audio service's calls, the presets' file |
| `../../tests/fm_radio/` | the process with the audio service's fixture, the active profile's node and no Nina: HMI-T02 and AUD-T27 (the service's half), FM-03..05, INF-T14, SEC-T02 (its half) |

It has no view, so the general check of `tests/node-plugin` (which loads a view) is not for it.
