"""Which operations of a model only read, and what is refused."""
import unittest

from operations import services

MODEL = """package system.my_radio
interface clientServer MyRadioControl {
    // operation Old(in request: Gone) returns Gone     // reads
    operation Now(in request: RadioNow) returns RadioState          // reads: what is
    operation Play(in request: RadioPlay) returns RadioAnswer       // it reads nothing
    operation Stop(in request: RadioStop) returns RadioAnswer
}
interface senderReceiver RadioEvents { data RadioState radio_state }
"""


class Services(unittest.TestCase):
    def test_reads_and_deeds(self):
        text = services(MODEL, "my_radio")
        self.assertIn("package system_my_radio;", text)
        self.assertIn('import "system/my_radio/my_radio.proto";', text)
        self.assertIn("rpc Now(RadioNow) returns (RadioState) { option idempotency_level = NO_SIDE_EFFECTS; }\n", text)
        self.assertIn("rpc Play(RadioPlay) returns (RadioAnswer);\n", text)
        self.assertIn("rpc Stop(RadioStop) returns (RadioAnswer);\n", text)
        self.assertEqual((text.count("service "), text.count("NO_SIDE_EFFECTS;")), (1, 1))
        self.assertNotIn("Old", text)

    def test_refused(self):
        with self.assertRaisesRegex(ValueError, "MyRadioControl: an operation is"):
            services(MODEL.replace("(in request: RadioStop) returns RadioAnswer", "(in request: RadioStop)"), "my_radio")


unittest.main()
