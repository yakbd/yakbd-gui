import QtQuick
import QtQuick.Controls

// One key of a touch layout: its cap text, its hint, and marks for its gestures and layer switch.
Item {
    id: cap
    property var keyData: ({})
    property bool selected: false
    signal clicked()
    signal doubleClicked()

    readonly property string kind: keyData.kind || "text"
    readonly property bool gap: kind === "gap"
    readonly property bool dead: kind === "deadKey"
    readonly property bool special: kind === "function" || kind === "layer"
    readonly property bool missing: kind === "missing"
    readonly property real size: Math.min(width, height)

    function describe() {
        const parts = [keyData.id + (keyData.label && keyData.label !== keyData.id ? ": " + keyData.label : "")]
        if (gap)
            parts.push(qsTr("gap"))
        if (missing)
            parts.push(qsTr("not defined"))
        if (keyData.hint)
            parts.push(qsTr("hint %1").arg(keyData.hint))
        if (keyData.layerId && kind !== "layer")
            parts.push(qsTr("switches to %1").arg(keyData.layerId))
        if (keyData.longPress > 0)
            parts.push(qsTr("%n long-press choice(s)", "", keyData.longPress))
        if (keyData.multiTap > 0)
            parts.push(qsTr("%n multi-tap key(s)", "", keyData.multiTap))
        if (keyData.flick)
            parts.push(qsTr("flicks"))
        return parts.join(", ")
    }

    Accessible.role: Accessible.Button
    Accessible.name: describe()

    Rectangle {
        id: edge
        anchors.fill: parent
        anchors.margins: 2
        radius: Math.max(3, cap.size * 0.12)
        color: cap.selected ? Ui.accent : cap.gap ? "transparent" : Ui.capEdge
        border.width: cap.gap || cap.missing ? 1 : 0
        border.color: cap.missing ? Ui.error : Ui.capEdge
    }
    Rectangle {
        anchors.fill: edge
        anchors.bottomMargin: cap.gap ? 0 : cap.selected ? 2 : Math.max(1, cap.size * 0.05)
        anchors.margins: cap.selected ? 2 : 0
        radius: edge.radius
        visible: !cap.gap || cap.selected
        color: cap.gap ? Ui.deck : cap.dead ? Ui.deadKeyFill : cap.special ? Ui.capModifier : Ui.cap
        border.width: cap.dead ? 1 : 0
        border.color: Ui.deadKey

        Text {
            anchors.centerIn: parent
            width: parent.width - 6
            horizontalAlignment: Text.AlignHCenter
            text: cap.keyData.label || ""
            color: cap.dead ? Ui.deadKey : cap.missing ? Ui.error : cap.special ? Ui.subtle : Ui.text
            font.pixelSize: text.length > 2 ? cap.size * 0.26 : cap.size * 0.42
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 7
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
        Text {
            // The hint, small in the top right corner, as phones show it.
            anchors.right: parent.right
            anchors.rightMargin: 3
            y: 1
            visible: text !== "" && cap.size >= 22
            text: cap.keyData.hint || ""
            color: Ui.subtle
            font.pixelSize: Math.max(8, cap.size * 0.22)
            textFormat: Text.PlainText
        }
        Text {
            // Gestures: long press (…), multi-tap (×), flicks (↗); and a layer switch of a key that also types.
            anchors.left: parent.left
            anchors.leftMargin: 3
            anchors.bottom: parent.bottom
            visible: text !== "" && cap.size >= 26
            text: (cap.keyData.longPress > 0 ? "…" : "") + (cap.keyData.multiTap > 0 ? "×" : "") + (cap.keyData.flick ? "↗" : "")
                  + (cap.keyData.layerId && cap.kind !== "layer" ? "→" : "")
            color: Ui.faint
            font.pixelSize: Math.max(8, cap.size * 0.2)
            textFormat: Text.PlainText
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onClicked: cap.clicked()
        onDoubleClicked: cap.doubleClicked()
        ToolTip.visible: containsMouse
        ToolTip.delay: 600
        ToolTip.text: cap.describe()
    }
}
