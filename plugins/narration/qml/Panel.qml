import QtQml
import IVX.Catalog

// The full presentation: her steps, or the one that was chosen with the rules that concluded it.
Content {
    id: panel
    readonly property Trace trace: Trace { model: panel.model }
    // The step itself: what happened stays as it was, and it is not taken away from whoever reads it.
    property var step: null
    line: qsTr("What Nina did, and the rules for it")
    onStepChanged: contentY = 0

    Button {
        objectName: "narration.back"
        visible: panel.step !== null
        ghost: true
        text: qsTr("All steps")
        onPressed: panel.step = null
    }
    Heading {
        objectName: "narration.what"
        visible: panel.step !== null
        text: panel.step?.what ?? ""
    }
    Note {
        objectName: "narration.end"
        visible: panel.step !== null
        text: panel.step ? [Qt.formatDateTime(new Date(panel.step.at * 1000), "d MMM, HH:mm:ss"), panel.trace.asked(panel.step),
                            panel.trace.ended(panel.step), panel.step.end ? panel.step.reason : ""].filter(Boolean).join(" · ") : ""
    }
    Text {
        objectName: "narration.why"
        visible: panel.step !== null
        text: !panel.step ? "" : panel.step.why.map(w => [w.says, w.rule].filter(Boolean).join("\n")).join("\n\n") || qsTr("No rule of hers is in her log for this.")
    }
    Note {
        objectName: "narration.more"
        visible: panel.step !== null && panel.step.more > 0
        text: panel.step ? qsTr("%1 more rules are in her log.").arg(panel.step.more) : ""
    }
    Note {
        objectName: "narration.row"
        visible: panel.step !== null
        text: panel.step ? qsTr("Row %1 of her log").arg(panel.step.number) : ""
    }

    Empty {
        objectName: "narration.empty"
        visible: panel.step === null && panel.trace.steps.length === 0 && panel.trace.now.steps !== undefined
        text: qsTr("Nothing yet. What Nina does is listed here, with the reason.")
    }
    List {
        objectName: "narration.step"
        visible: panel.step === null
        items: panel.trace.items()
        onChosen: key => panel.step = panel.trace.steps.find(s => String(s.number) === key) ?? null
    }
    Trouble {
        objectName: "narration.trouble"
        visible: text !== "" && panel.step === null
        text: panel.trace.refusal
    }
    Button {
        objectName: "narration.earlier"
        visible: panel.step === null && panel.trace.earlier > 0
        ghost: true
        busy: panel.trace.pending
        text: qsTr("Earlier")
        onPressed: panel.trace.more()
    }
}
