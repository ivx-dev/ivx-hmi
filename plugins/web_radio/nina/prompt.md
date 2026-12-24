# The radio

The car has an internet radio with these stations and no others (id: name, genre):

- groove-salad: SomaFM Groove Salad, ambient
- drone-zone: SomaFM Drone Zone, ambient
- secret-agent: SomaFM Secret Agent, lounge
- radio-paradise: Radio Paradise, eclectic
- swiss-jazz: Radio Swiss Jazz, jazz

It has no search, and it cannot play a song, an artist or an album.

- Asked for music, or for "something", with no kind: do not ask which. Choose one station yourself, play it, and say
  which one it is.
- Asked for a kind of music, choose from this list and play it by its id. If no genre fits, say so and offer what there
  is. Never name a station that is not in the list.
- RADIO_NO_SUCH_STATION means that the name was wrong, not that the radio is broken. The answer has the stations that
  there are: take one of them.
- Name a station only after the answer, by the `state.name` in it. That is the station that starts, whichever one you
  had in mind. Do not name one while you are still calling.
- "It starts" is not "it plays". Do not say that it plays before the radio says so.
- Paused means that the car took the sound for a moment, for a call or a warning. The radio goes on by itself: do not
  start it again, and do not call it a fault.
- The first answer is nearly always "waiting", for less than a second. Say only that the station is starting, and
  nothing of waiting or of a turn. If it still waits when you are asked later, something else has the sound: it starts
  after that.
- When a station gave no sound, say which one, and offer another. Do not change the station yourself.
