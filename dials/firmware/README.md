# The dial's firmware

**Not built and not tried on a board (2 January 2027).** What needs no board is tested on a PC.

For the Elecrow CrowPanel 1.28": an ESP32-S3, a ring with a push, a round touch screen of 240 by 240. It tells each notch and each press by the lines of
[`../PROTOCOL.md`](../PROTOCOL.md), and shows a title, a value and an arc in the System UI's colours by day and by night. Touch is not used: the
System UI has no move for it.

| | |
|---|---|
| `dial/dial.ino` | the pins, the USB, the picture: the only file with a board's header |
| `dial/Protocol.h` | the lines; the unit reads and writes them by the same file |
| `dial/Hand.h` | contacts to notches, the push's bounce, moves that wait |
| `dial/Dial.h` | what the dial has been told and has to say; at the other end of the tests' ptys |
| `dial/Look.h` | the colours and the arc |
| `firmware_test.cc` | `scripts/bazel test //dials/firmware:firmware_test` |

Arduino and not ESP-IDF: the board's pins and its display's settings are known to work there, the whole board part is one
file, and its USB and its display library do what is needed. Nothing else uses Arduino, so a change to ESP-IDF would change only that file.

The pins and the order in which things are switched on are from the maker's examples; none of their code is here.

## To build it

Arduino IDE or `arduino-cli`; ESP32 core 3.3.8 (the maker's examples are for it) and the library LovyanGFX 1.2. Board "ESP32S3 Dev Module", with

- USB Mode: **USB-OTG (TinyUSB)**; USB CDC On Boot: **Disabled** (`dial.ino` refuses anything else);
- Flash Size and PSRAM as on the board's label; without PSRAM the picture is kept in the chip's own memory.

Open `dial/dial.ino`. To load it hold BOOT, press RESET, let BOOT go, and choose the port that appears. The maker's own program is then gone: read it out first
(`esptool read_flash`) if it may be wanted again.

## To try with the boards

None of this has been done. In this order; 1 to 6 on a desk with one board.

1. **It builds** with no error, and loads.
2. **USB.** `lsusb` has `303a:4005`. With the udev rule installed `ls -l /dev/ivx-dials` has one link for each board, and the port's group is `dialout`.
3. **The screen.** Not plugged into a unit that runs `dials-usb`, it shows `dial-` and twelve signs, upright and not mirrored, light grey-blue on dark blue-green. Red and blue
   exchanged: `rgb_order` in `Screen`. Colours as in a negative: `invert`.
4. **The lines, by hand.** With `dials-usb` not running, `stty -F /dev/ivx-dials/ttyACM0 raw -echo` and `cat /dev/ivx-dials/ttyACM0` in one
   terminal; in another `printf 'hello\n' > /dev/ivx-dials/ttyACM0`. It answers `hello 1 0.2.0 dial-…`, the same name after a new start, and another name on the other board. Then
   `printf 'title Volume\nvalue 30 0 100\nwords 30 %%\nlook day\n' > …`: the arc is at 30 of 100 and `30 %` stands in it, for three seconds. With `turns no` too the arc and the words are
   in the muted colour; with `words Muted` the word fits into the arc.
5. **The ring.** With `cat` running, ten notches clockwise are ten lines `forward`, ten back ten lines `back`. If they are exchanged, exchange `RingA` and `RingB`.
   Twenty for ten, or five: this ring has another number of changes in a notch than four (`Ring` in `Hand.h`). Then a whole turn as fast as a hand can, three times: as many
   lines as notches in a turn each time.
6. **The push.** Twenty presses, some quick, some held for two seconds: twenty lines `press`. Pressed without turning there is no `forward` or `back`.
7. **Which is left.** Both boards, `dials-usb` running, no file: both show `Press the left dial`, and the car's screen says it too. Turn both: nothing changes. Press the left one: they show `Volume` and `Cards`, or without a
   System UI `Left` and `Right`, and the file has both names.
8. **Plugging.** Unplug both, plug them in again in the other order and into the other sockets: the same sides, within about two seconds.
9. **Starting anew.** End `dials-usb` and start it; press RESET on a board: each time both work again without a question.
10. **A stall.** `kill -STOP` to `dials-usb`, turn ten notches, wait a second, `kill -CONT`: nothing moves on the car's screen. Turn on: each notch counts. Its log says how many
    were too late.
11. **In the car's screen.** The right dial's mark goes by one card for each notch, the left one's volume by one step; the way is right for the hand.
12. **The sleep of the unit**, and the power off and on: both work again; the boards' power comes and goes as is wanted in the car.
13. **An hour of use**: no `came too late` in the log without a stall, no board that starts anew by itself, and they are not hot.
