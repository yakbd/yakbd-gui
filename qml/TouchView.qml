import QtQuick
import QtQuick.Controls

// One touch layer drawn as SPEC §9.4 lays it out: the widest row fills the width, shorter rows give their room to
// stretch keys or are centred, rows share the height by rowHeights. Arrow keys move the selection, Enter edits.
FocusScope {
    id: view
    property int setIndex: 0
    property int layerIndex: 0
    property int selRow: -1
    property int selIndex: -1
    property bool systemRow: false
    // Width-to-height of one key unit: portrait phones have tall keys, landscape and tablets flatter ones.
    property real keyAspect: 1.35
    readonly property var layout: (doc.revision, doc.touchLayout(setIndex, layerIndex))
    readonly property var rows: layout.rows || []
    readonly property real unitsWide: layout.units || 1
    readonly property real unit: Math.max(14, Math.min(64, (width - 2 * Ui.pad) / unitsWide))
    readonly property real rowUnit: unit * keyAspect
    signal editRequested()
    signal selectRequested(int row, int index)

    implicitHeight: (layout.heightUnits || 1) * rowUnit + (systemRow ? rowUnit + Ui.gap : 0) + 2 * Ui.pad
    activeFocusOnTab: true
    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Touch layout")

    function select(r, i) {
        selectRequested(r, i)
    }
    function keyAt(r, i) {
        return r >= 0 && r < rows.length && i >= 0 && i < rows[r].keys.length ? rows[r].keys[i] : null
    }
    function move(dr, dc) {
        if (rows.length === 0)
            return
        if (!keyAt(selRow, selIndex)) {
            for (let r = 0; r < rows.length; ++r)
                if (rows[r].keys.length > 0) {
                    select(r, 0)
                    return
                }
            return
        }
        if (dc !== 0) {
            select(selRow, Math.max(0, Math.min(rows[selRow].keys.length - 1, selIndex + dc)))
            return
        }
        let r = selRow + dr
        while (r >= 0 && r < rows.length && rows[r].keys.length === 0)
            r += dr
        if (r < 0 || r >= rows.length)
            return
        const k = rows[selRow].keys[selIndex]
        const x = k.x + k.w / 2
        let best = 0, bestD = 1e9
        for (let i = 0; i < rows[r].keys.length; ++i) {
            const c = rows[r].keys[i]
            const d = Math.abs(c.x + c.w / 2 - x)
            if (d < bestD) {
                bestD = d
                best = i
            }
        }
        select(r, best)
    }

    Keys.onLeftPressed: move(0, -1)
    Keys.onRightPressed: move(0, 1)
    Keys.onUpPressed: move(-1, 0)
    Keys.onDownPressed: move(1, 0)
    Keys.onReturnPressed: editRequested()
    Keys.onEnterPressed: editRequested()

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: Ui.deck
        border.color: view.activeFocus ? Ui.accent : "transparent"
        border.width: view.activeFocus ? 2 : 0
    }

    Item {
        id: board
        x: Ui.pad + Math.max(0, (view.width - 2 * Ui.pad - view.unitsWide * view.unit) / 2)
        y: Ui.pad
        width: view.unitsWide * view.unit
        height: (view.layout.heightUnits || 1) * view.rowUnit
        Repeater {
            model: view.rows
            delegate: Item {
                id: rowItem
                required property var modelData
                y: modelData.y * view.rowUnit
                width: board.width
                height: modelData.height * view.rowUnit
                Repeater {
                    model: rowItem.modelData.keys
                    delegate: TouchKeyCap {
                        required property var modelData
                        objectName: "touchKey_" + rowItem.modelData.index + "_" + modelData.index
                        x: modelData.x * view.unit
                        width: modelData.w * view.unit
                        height: rowItem.height
                        keyData: modelData
                        selected: rowItem.modelData.index === view.selRow && modelData.index === view.selIndex
                        onClicked: {
                            view.select(rowItem.modelData.index, modelData.index)
                            view.forceActiveFocus()
                        }
                        onDoubleClicked: {
                            view.select(rowItem.modelData.index, modelData.index)
                            view.editRequested()
                        }
                    }
                }
            }
        }
    }
    // With systemRow the target adds its own bottom row (next keyboard, layer switch, space, enter): what it holds is
    // the target's, so the editor only marks its place.
    Rectangle {
        visible: view.systemRow
        x: board.x + 2
        y: board.y + board.height + Ui.gap
        width: board.width - 4
        height: view.rowUnit - 4
        radius: 6
        color: "transparent"
        border.color: Ui.capEdge
        border.width: 1
        Label {
            anchors.centerIn: parent
            width: parent.width - 8
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: qsTr("The target's own bottom row")
            color: Ui.faint
        }
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("The target's own bottom row (system row)")
    }
}
