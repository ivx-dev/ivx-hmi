"""What a model's Settings may be, and what is refused with its name."""
import unittest

from settings_table import table

GOOD = """package system.my_radio
enum MyUnit { MY_UNIT_UNKNOWN = 0  MY_KM = 1  MY_MILES = 2 }    // } not the end
message MyRadioSettings {
    uint32 step = 5 [min:1 max:100]     // a word
    float gain = 0.5 [min:0 max:1.5 step:0.1]
    int32 low
    bool loud = true
    MyUnit unit = "MY_MILES"
    string place = "Bern, Mitte" [max_size:48]
    string feed [max_size:200 kind:url]
}
message MyRadioSettingsGet { }
"""


class Table(unittest.TestCase):
    def test_every_kind(self):
        text = table(GOOD, "my_radio", "MyRadio")
        for line in ("// keys: step gain low loud unit place feed", "Number{5, 1, 100, 0}", "Number{0.5, 0, 1.5, 0.1}",
                     "Number{0, -2147483648, 2147483647, 0}", "Toggle{true}", "Choice{2, MyRadio_unit, 2}",
                     '{{1, "MY_KM"}, {2, "MY_MILES"}}', 'Text{"Bern, Mitte", false}', 'Text{"", true}'):
            self.assertIn(line, text)

    def test_no_settings(self):
        self.assertIsNone(table("message MyRadioSettingsGet { }", "my_radio", "MyRadio"))

    def test_refused(self):
        for old, new, why in (("= 5 [min:1", "= 0 [min:1", "step: the default is outside"), ("bool loud", "repeated bool loud", "cannot be a setting: repeated"),
                              ('"MY_MILES"', '"MY_UNIT_UNKNOWN"', "unit: a choice"), ("MyUnit unit", "Other unit", "unit: a choice"),
                              ("max_size:48", "max_size:11", "place: the default is longer")):
            self.assertEqual(GOOD.count(old), 1, old)
            with self.assertRaisesRegex(ValueError, why):
                table(GOOD.replace(old, new), "my_radio", "MyRadio")


unittest.main()
