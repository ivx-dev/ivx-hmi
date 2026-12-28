// Her orb in her top bar (TopBar, the desktop's): it pulses while her hearing is open and none of its words has come
// (the user, 2026-12-27: as Live's microphone does), at the same moment as the chat's dots, and stops when her words
// come or the hearing ends. CONTROLS: asleep, a hearing does not make it pulse; a tentative one (not yet a voice) neither.
import QtQuick
import QtTest
import Nina

TestCase {
    id: tc
    name: "Orb"
    when: windowShown
    visible: true
    width: 450; height: 60

    Component { id: barC; TopBar { width: 450 } }

    // Her microphone's button: Return held is one press, its autorepeat is none (her log, 27 December 2026: Return held on
    // it flipped her microphone 60 times in 2 s and left it off). CONTROL: a press is a click.
    SignalSpy { id: clicks; signalName: "clicked" }
    function test_0_aKeyHeldOnHerMicrophoneIsOnePress() {
        const bar = createTemporaryObject(barC, tc), mic = findChild(bar, "face-mic");
        clicks.target = mic; clicks.clear();
        mic.forceActiveFocus();
        keyClick(Qt.Key_Return);
        compare(clicks.count, 1, "CONTROL: Return pressed is one click");
        for (let i = 0; i < 20; i++) mic.key({ isAutoRepeat: true });
        compare(clicks.count, 1, "its autorepeat: none");
        mic.key({ isAutoRepeat: false });
        compare(clicks.count, 2, "a second press: a second click");
        clicks.target = null;
    }

    function test_1_itPulsesWhileAHearingIsOpen() {
        fake.push({ status: { awake: true, hearing: true } });
        const bar = createTemporaryObject(barC, tc), orb = findChild(bar, "orb");
        verify(!orb.pulsing, "nothing heard yet: still");
        fake.push({ vadStart: { seq: 41 } });
        tryVerify(() => orb.pulsing, 1000, "a hearing open: it pulses");
        tryVerify(() => findChild(bar, "orb-pulse").opacity > 0.3, 1000, "and its colour changes");
        fake.push({ heard: { seq: 41, heard: "what time is it" } });
        tryVerify(() => !orb.pulsing, 1000, "her words came: still");
        compare(findChild(bar, "orb-pulse").opacity, 0);
    }

    function test_2_itStopsWhenTheHearingEnds() {
        fake.push({ status: { awake: true, hearing: true } });
        const bar = createTemporaryObject(barC, tc), orb = findChild(bar, "orb");
        fake.push({ vadStart: { seq: 42 } });
        tryVerify(() => orb.pulsing, 1000);
        fake.push({ vadEnd: { seq: 42 } });
        tryVerify(() => !orb.pulsing, 4000, "a hearing that ended with no words: still after Live's 2.5 s");
    }

    function test_3_controlsAsleepOrTentative() {
        fake.push({ status: { awake: false } });
        const bar = createTemporaryObject(barC, tc), orb = findChild(bar, "orb");
        fake.push({ vadStart: { seq: 43 } });
        wait(300);
        verify(!orb.pulsing, "asleep: a voice is only a voice");
        fake.push({ heard: { seq: 43, heard: "x" } });
        fake.push({ status: { awake: true, hearing: true } });
        fake.push({ vadStart: { seq: 44, tentative: true } });
        wait(300);
        verify(!orb.pulsing, "tentative: not yet a voice");
    }

    // A tap on her microphone wakes her (the owner, 28 December 2026): off, it is switched on and she wakes; on while she is
    // asleep, she wakes and it stays on; on while she is awake, it is switched off and nothing wakes. The car's bar calls the
    // same Presenter.tapMic. CONTROL: the old button, which only switched the setting, fails the first two.
    function test_4_aTapOnHerMicrophoneWakesHer() {
        const bar = createTemporaryObject(barC, tc), mic = findChild(bar, "face-mic");
        const was = !!Presenter.prefs.mic;
        const woke = () => fake.calls().filter(c => c.call === "Do" && c.action === "wake").length;
        const asked = on => fake.calls().filter(c => c.call === "SetPrefs" && c.mic === on).length;
        fake.push({ status: { awake: false } });
        tryCompare(Presenter.status, "awake", false);
        if (was) { Presenter.setPrefs({ mic: false }); tryCompare(Presenter.prefs, "mic", false); }
        fake.clearCalls();
        mouseClick(mic);                                            // off, asleep
        tryCompare(Presenter.prefs, "mic", true, 5000, "off: switched on");
        tryVerify(() => woke() === 1, 5000, "and she is woken: " + JSON.stringify(fake.calls()));
        fake.clearCalls();
        mouseClick(mic);                                            // on, asleep
        tryVerify(() => woke() === 1, 5000, "on and asleep: she is woken");
        compare(asked(false), 0, "and her microphone stays on");
        compare(!!Presenter.prefs.mic, true);
        fake.clearCalls();
        fake.push({ status: { awake: true } });
        tryCompare(Presenter.status, "awake", true);
        mouseClick(mic);                                            // on, awake
        tryCompare(Presenter.prefs, "mic", false, 5000, "on and awake: switched off");
        compare(woke(), 0, "and nothing wakes");
        fake.push({ status: { awake: false } });
        if (was) { Presenter.setPrefs({ mic: true }); tryCompare(Presenter.prefs, "mic", true); }   // as it was, for the next tests
    }
}
