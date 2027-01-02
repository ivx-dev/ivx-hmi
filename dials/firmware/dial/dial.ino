// A dial of the car: an ESP32-S3 with a turning ring that can be pushed and a round screen of 240 by 240 (../README.md).
//
// NOT BUILT, NOT TRIED ON A BOARD (2 January 2027). Everything that does not need the board is in the headers beside this
// file and is tested on a PC (../firmware_test.cc, ../../usb/reader_test.cc); what is here is the pins, the USB and the picture.
#include "Dial.h"
#include "Look.h"

#include <LovyanGFX.hpp>
#include <USB.h>
#include <USBCDC.h>

#if ARDUINO_USB_MODE || ARDUINO_USB_CDC_ON_BOOT
#error "Choose USB Mode: USB-OTG (TinyUSB), and USB CDC On Boot: Disabled (../README.md)"
#endif

using namespace ivx::dial;

namespace {

constexpr char FirmwareVersion[] = "0.2.0";

// The board's wiring.
namespace pin {
constexpr int RingA = 45, RingB = 42, PushDown = 41;
constexpr int ScreenClock = 10, ScreenData = 11, ScreenCommand = 3, ScreenSelect = 9, ScreenReset = 14, ScreenLight = 46;
constexpr int PowerOne = 1, PowerTwo = 2;  // both on, or the screen is dark
constexpr int PowerLamp = 40;              // low: on
}  // namespace pin

constexpr int Size = 240;

class Screen : public lgfx::LGFX_Device {
public:
    Screen() {
        auto wires = bus_.config();
        wires.spi_host = SPI2_HOST;
        wires.freq_write = 80000000;
        wires.spi_3wire = true;
        wires.pin_sclk = pin::ScreenClock;
        wires.pin_mosi = pin::ScreenData;
        wires.pin_miso = -1;
        wires.pin_dc = pin::ScreenCommand;
        bus_.config(wires);
        panel_.setBus(&bus_);
        auto glass = panel_.config();
        glass.pin_cs = pin::ScreenSelect;
        glass.pin_rst = pin::ScreenReset;
        glass.panel_width = glass.memory_width = Size;
        glass.panel_height = glass.memory_height = Size;
        glass.readable = false;
        glass.invert = true;
        glass.bus_shared = false;
        panel_.config(glass);
        setPanel(&panel_);
    }

private:
    lgfx::Bus_SPI bus_;
    lgfx::Panel_GC9A01 panel_;
};

Screen screen;
LGFX_Sprite picture(&screen);
USBCDC line;
std::string name;

// What the interrupt writes and the hand's task reads.
portMUX_TYPE turning = portMUX_INITIALIZER_UNLOCKED;
Ring* ring;
Moves turned;

// What the hand's task writes and the picture reads.
struct Shown {
    Face face;
    bool linked = false;
    bool operator==(const Shown& o) const { return face == o.face && linked == o.linked; }
};
SemaphoreHandle_t showing;
Shown shown;

void ARDUINO_ISR_ATTR ringChanged() {
    portENTER_CRITICAL_ISR(&turning);
    if (const auto notch = ring->edge(digitalRead(pin::RingA), digitalRead(pin::RingB))) turned.put(*notch, millis());
    portEXIT_CRITICAL_ISR(&turning);
}

// The ring, the push and the line, every 2 ms on a core of their own: no picture makes a move late.
void hand(void*) {
    static Dial dial(FirmwareVersion, name);
    Push push;
    for (;;) {
        const uint32_t now = millis();
        for (;;) {
            portENTER_CRITICAL(&turning);
            const auto move = turned.take(now);
            portEXIT_CRITICAL(&turning);
            if (!move) break;
            dial.moved(move->kind, move->ms);
        }
        if (const auto since = push.level(digitalRead(pin::PushDown) == LOW, now)) dial.moved(Kind::Pressed, *since);
        for (int most = 256; most && line.available(); --most) dial.hear(char(line.read()), now);
        while (line && line.availableForWrite() > int(MaxLine)) {
            const auto said = dial.say(millis());
            if (said.empty()) break;
            line.write(reinterpret_cast<const uint8_t*>(said.data()), said.size());
        }
        const Shown is{dial.face(), dial.linked(now)};
        xSemaphoreTake(showing, portMAX_DELAY);
        if (!(shown == is)) shown = is;
        xSemaphoreGive(showing);
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

// A text in the middle of its line, in the largest of the fonts in which it is not wider than the glass is there.
void write(const std::string& what, int y, int width, uint32_t colour, std::initializer_list<const lgfx::IFont*> fonts) {
    for (const auto* font : fonts) {
        picture.setFont(font);
        if (picture.textWidth(what.c_str()) <= width) break;
    }
    picture.setTextDatum(textdatum_t::middle_center);
    picture.setTextColor(colour);  // the library takes 32 bits as red, green and blue of 8
    picture.drawString(what.c_str(), Size / 2, y);
}

void draw(const Shown& is) {
    const auto& face = is.face;
    const auto& c = face.day ? Day : Night;
    picture.fillScreen(c.background);
    if (!is.linked) {
        write(name, Size / 2, 210, c.muted, {&fonts::FreeSans12pt7b, &fonts::FreeSans9pt7b, &fonts::Font2});
    } else {
        const std::string title = !face.title.empty() ? ascii(face.title) : face.side == Side::Left ? "Left" : face.side == Side::Right ? "Right" : "";
        const std::string words = !face.words.empty() ? ascii(face.words) : face.value ? text(face.value->at) : "";
        if (face.value) {
            constexpr int Outer = 116, Inner = 102;
            picture.fillArc(Size / 2, Size / 2, Inner, Outer, ArcFrom, ArcFrom + ArcWhole, c.surface);
            if (const int to = arc(*face.value)) picture.fillArc(Size / 2, Size / 2, Inner, Outer, ArcFrom, ArcFrom + to, face.turns ? c.accent : c.muted);
        }
        if (!words.empty()) {
            write(words, 112, 170, face.turns ? c.text : c.muted, {&fonts::FreeSansBold24pt7b, &fonts::FreeSansBold18pt7b, &fonts::FreeSansBold12pt7b, &fonts::FreeSansBold9pt7b, &fonts::Font2});
            write(title, 166, 150, c.muted, {&fonts::FreeSans12pt7b, &fonts::FreeSans9pt7b, &fonts::Font2});
        } else {
            write(title, Size / 2, 220, face.turns ? c.text : c.muted, {&fonts::FreeSans18pt7b, &fonts::FreeSans12pt7b, &fonts::FreeSans9pt7b, &fonts::Font2});
        }
    }
    picture.pushSprite(0, 0);
}

}  // namespace

void setup() {
    pinMode(pin::PowerLamp, OUTPUT);
    digitalWrite(pin::PowerLamp, LOW);
    for (const int rail : {pin::PowerOne, pin::PowerTwo}) {
        pinMode(rail, OUTPUT);
        digitalWrite(rail, HIGH);
    }
    ledcAttach(pin::ScreenLight, 5000, 8);
    ledcWrite(pin::ScreenLight, 0);  // until there is a picture

    // The chip's own number, all of it: its first half is the maker's, the same on every board.
    const uint64_t mac = ESP.getEfuseMac();
    char whole[24];
    snprintf(whole, sizeof whole, "dial-%02x%02x%02x%02x%02x%02x", int(mac & 0xff), int(mac >> 8 & 0xff), int(mac >> 16 & 0xff), int(mac >> 24 & 0xff), int(mac >> 32 & 0xff), int(mac >> 40 & 0xff));
    name = whole;

    pinMode(pin::RingA, INPUT);
    pinMode(pin::RingB, INPUT);
    pinMode(pin::PushDown, INPUT_PULLUP);
    ring = new Ring(digitalRead(pin::RingA), digitalRead(pin::RingB));
    attachInterrupt(digitalPinToInterrupt(pin::RingA), ringChanged, CHANGE);
    attachInterrupt(digitalPinToInterrupt(pin::RingB), ringChanged, CHANGE);

    // As the board comes from its maker: the udev rule (../../usb/70-ivx-dials.rules) knows it by these two.
    USB.VID(0x303a);
    USB.PID(0x4005);
    USB.productName("IVX dial");
    USB.serialNumber(name.c_str());
    line.setRxBufferSize(1024);
    line.setTxTimeoutMs(0);  // a unit that does not read stops nothing here
    line.begin();
    USB.begin();

    showing = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(hand, "hand", 8192, nullptr, 3, nullptr, 0);

    screen.init();
    picture.setColorDepth(16);
    picture.setPsram(true);
    if (!picture.createSprite(Size, Size)) {  // no PSRAM was chosen: the chip's own memory has room for one
        picture.setPsram(false);
        picture.createSprite(Size, Size);
    }
}

void loop() {
    static std::optional<Shown> drawn;
    xSemaphoreTake(showing, portMAX_DELAY);
    const Shown is = shown;
    xSemaphoreGive(showing);
    if (!drawn || !(*drawn == is)) {
        draw(is);
        drawn = is;
        ledcWrite(pin::ScreenLight, is.linked && is.face.asleep ? 0 : is.linked && is.face.day ? 255 : 110);
    }
    delay(10);
}
