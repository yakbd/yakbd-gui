import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The selected touch key: which key sits at this place, the key itself (output, function, layer switch, hint, width,
// long press, multi-tap, flicks) and its row. A key's definition is shared by every place that names its id; the
// panel says so. Text fields commit on Enter or focus loss; each commit is one undo step.
Pane {
    id: panel
    property int setIndex: 0
    property int layerIndex: 0
    property int row: -1
    property int index: -1
    property string keyId: ""          // the key shown (the one at the place, or one opened from a list)
    readonly property bool atPlace: row >= 0 && index >= 0
    readonly property string placeId: (doc.revision, atPlace ? (doc.valueAt("/touch/" + setIndex + "/layers/" + layerIndex + "/rows/" + row + "/" + index) || "") : "")
    readonly property var key: (doc.revision, keyId !== "" ? doc.touchKey(keyId) : ({}))
    readonly property var layerIds: (doc.revision, doc.touchLayers(setIndex).map(l => l.id))
    readonly property var allKeyIds: (doc.revision, doc.touchKeyIds())
    readonly property var flicks: (doc.revision, keyId !== "" ? doc.flickSegments(keyId) : [])
    readonly property int rowCount: (doc.revision, doc.countAt("/touch/" + setIndex + "/layers/" + layerIndex + "/rows"))
    readonly property int rowLength: (doc.revision, atPlace ? doc.countAt("/touch/" + setIndex + "/layers/" + layerIndex + "/rows/" + row) : 0)
    readonly property real rowHeight: (doc.revision, atPlace ? (doc.valueAt("/touch/" + setIndex + "/layers/" + layerIndex + "/rowHeights/" + row) || 1) : 1)
    signal selectPlace(int row, int index)
    signal openKey(string id)
    padding: Ui.pad

    function focusFirst() {
        if (placeField.visible)
            placeField.forceActiveFocus()
        else
            outputField.forceActiveFocus()
    }
    function moved(list, i, d) {
        const out = list.slice()
        const j = i + d
        if (j < 0 || j >= out.length)
            return out
        const t = out[i]
        out[i] = out[j]
        out[j] = t
        return out
    }
    function without(list, i) {
        const out = list.slice()
        out.splice(i, 1)
        return out
    }
    function validId(s) {
        return /^[^\s,]{1,64}$/.test(s)
    }
    function labelOf(id) {
        const k = doc.touchKey(id)
        return k.label && k.label !== id ? id + "  " + k.label : id
    }

    background: Rectangle {
        color: Ui.surface
        radius: 8
        border.color: Ui.capEdge
        border.width: 1
    }

    Label {
        anchors.centerIn: parent
        visible: panel.keyId === ""
        width: parent.width - 2 * Ui.pad
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        color: Ui.subtle
        text: qsTr("Select a key to see and change it.\nArrow keys move between keys; Enter edits.")
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        visible: panel.keyId !== ""
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: Ui.gap

            Label {
                text: qsTr("Key %1").arg(panel.keyId)
                font.pixelSize: Qt.application.font.pixelSize * 1.45
                font.weight: Font.DemiBold
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                wrapMode: Text.WordWrap
                color: panel.key.exists === false ? Ui.warning : Ui.subtle
                text: panel.key.exists === false ? qsTr("No key has this id. Give it an output below to define it.")
                    : panel.key.implied ? qsTr("Implied by its id (SPEC §8); the first change writes its definition.")
                    : panel.key.uses > 1 ? qsTr("Used in %1 places: a change here changes all of them.").arg(panel.key.uses)
                    : ""
                visible: text !== ""
            }
            Button {
                visible: !panel.atPlace || panel.placeId !== panel.keyId
                text: panel.atPlace ? qsTr("Back to the key at the selected place") : qsTr("Show in JSON")
                onClicked: panel.atPlace ? panel.openKey(panel.placeId) : doc.navigate("/json-view" + panel.key.pointer)
            }

            // ---------------------------------------------------------------------------------------------------
            SectionHeader {
                visible: panel.atPlace
                text: qsTr("At row %1, place %2").arg(panel.row + 1).arg(panel.index + 1)
            }
            Label { visible: panel.atPlace; text: qsTr("Key id at this place"); color: Ui.subtle }
            ComboBox {
                id: placeField
                objectName: "touchPlaceKey"
                visible: panel.atPlace
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                editable: true
                model: panel.allKeyIds
                currentIndex: model.indexOf(panel.placeId)
                onActivated: doc.placeTouchKey(panel.setIndex, panel.layerIndex, panel.row, panel.index, currentText)
                onAccepted: {
                    if (panel.validId(editText))
                        doc.placeTouchKey(panel.setIndex, panel.layerIndex, panel.row, panel.index, editText)
                }
                Accessible.name: qsTr("Key id at this place")
            }
            GridLayout {
                visible: panel.atPlace
                columns: 2
                columnSpacing: Ui.gap
                rowSpacing: 4
                Layout.fillWidth: true
                Button {
                    objectName: "touchMoveLeft"
                    text: qsTr("◀ Move Left")
                    enabled: panel.index > 0
                    Layout.fillWidth: true
                    onClicked: if (doc.moveTouchKey(panel.setIndex, panel.layerIndex, panel.row, panel.index, panel.row, panel.index - 1)) panel.selectPlace(panel.row, panel.index - 1)
                }
                Button {
                    objectName: "touchMoveRight"
                    text: qsTr("Move Right ▶")
                    enabled: panel.index < panel.rowLength - 1
                    Layout.fillWidth: true
                    onClicked: if (doc.moveTouchKey(panel.setIndex, panel.layerIndex, panel.row, panel.index, panel.row, panel.index + 1)) panel.selectPlace(panel.row, panel.index + 1)
                }
                Button {
                    text: qsTr("▲ To Row Above")
                    enabled: panel.row > 0
                    Layout.fillWidth: true
                    onClicked: {
                        const to = Math.min(panel.index, doc.countAt("/touch/" + panel.setIndex + "/layers/" + panel.layerIndex + "/rows/" + (panel.row - 1)))
                        if (doc.moveTouchKey(panel.setIndex, panel.layerIndex, panel.row, panel.index, panel.row - 1, to))
                            panel.selectPlace(panel.row - 1, to)
                    }
                }
                Button {
                    text: qsTr("▼ To Row Below")
                    enabled: panel.row < panel.rowCount - 1
                    Layout.fillWidth: true
                    onClicked: {
                        const to = Math.min(panel.index, doc.countAt("/touch/" + panel.setIndex + "/layers/" + panel.layerIndex + "/rows/" + (panel.row + 1)))
                        if (doc.moveTouchKey(panel.setIndex, panel.layerIndex, panel.row, panel.index, panel.row + 1, to))
                            panel.selectPlace(panel.row + 1, to)
                    }
                }
            }
            RowLayout {
                visible: panel.atPlace
                Layout.fillWidth: true
                spacing: Ui.gap
                TextField {
                    id: newKeyField
                    objectName: "touchNewKey"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    placeholderText: qsTr("Key id or character")
                    Accessible.name: qsTr("Key id to add")
                }
                Button {
                    objectName: "touchAddKey"
                    text: qsTr("Add After")
                    enabled: panel.validId(newKeyField.text)
                    onClicked: {
                        doc.insertTouchKey(panel.setIndex, panel.layerIndex, panel.row, panel.index + 1, newKeyField.text)
                        newKeyField.text = ""
                        panel.selectPlace(panel.row, panel.index + 1)
                    }
                }
            }
            Button {
                objectName: "touchRemoveKey"
                visible: panel.atPlace
                text: qsTr("Remove from Row")
                enabled: panel.rowLength > 1
                onClicked: {
                    doc.removeTouchKey(panel.setIndex, panel.layerIndex, panel.row, panel.index)
                    panel.selectPlace(panel.row, Math.min(panel.index, panel.rowLength - 1))
                }
            }

            // ---------------------------------------------------------------------------------------------------
            SectionHeader { text: qsTr("What the key does") }
            GridLayout {
                columns: 2
                columnSpacing: Ui.gap
                rowSpacing: Ui.gap
                Layout.fillWidth: true
                Layout.minimumWidth: 0

                Label { text: qsTr("Output"); color: Ui.subtle }
                TextField {
                    id: outputField
                    objectName: "touchOutput"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    enabled: panel.key.outputEditable !== false && !panel.key.gap
                    text: panel.key.output || ""
                    placeholderText: panel.key.deadKey ? qsTr("dead key %1").arg(panel.key.deadKey) : qsTr("text it types")
                    font.pixelSize: Qt.application.font.pixelSize * 1.2
                    onEditingFinished: if (text !== (panel.key.output || "")) doc.setTouchKeyValue(panel.keyId, "output", text)
                    Accessible.name: qsTr("Output")
                }
                Label { text: qsTr("Dead key"); color: Ui.subtle }
                ComboBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    enabled: !panel.key.gap
                    model: [qsTr("(none)")].concat((doc.revision, doc.deadKeyIds()))
                    currentIndex: panel.key.deadKey ? Math.max(0, model.indexOf(panel.key.deadKey)) : 0
                    onActivated: doc.setTouchKeyValue(panel.keyId, "deadKey", currentIndex === 0 ? "" : currentText)
                    Accessible.name: qsTr("Dead key")
                }
                Label { text: qsTr("Special key"); color: Ui.subtle }
                ComboBox {
                    objectName: "touchFunction"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    enabled: !panel.key.gap
                    textRole: "text"
                    valueRole: "value"
                    model: [
                        { value: "", text: qsTr("(none)") },
                        { value: "backspace", text: qsTr("Backspace") },
                        { value: "enter", text: qsTr("Enter") },
                        { value: "tab", text: qsTr("Tab") },
                        { value: "escape", text: qsTr("Escape") },
                        { value: "shift", text: qsTr("Shift") },
                        { value: "capsLock", text: qsTr("Caps Lock") },
                        { value: "space", text: qsTr("Space") },
                        { value: "nextKeyboard", text: qsTr("Next keyboard (globe)") }
                    ]
                    currentIndex: Math.max(0, indexOfValue(panel.key.function || ""))
                    onActivated: doc.setTouchKeyValue(panel.keyId, "function", currentValue)
                    Accessible.name: qsTr("Special key kind")
                }
                Label { text: qsTr("Switches to layer"); color: Ui.subtle }
                ComboBox {
                    objectName: "touchLayerSwitch"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    enabled: !panel.key.gap
                    // The layers of this set; a key that switches to a layer of another set shows its id as an entry.
                    model: [qsTr("(none)")].concat(panel.layerIds).concat(panel.key.layerId && panel.layerIds.indexOf(panel.key.layerId) < 0 ? [panel.key.layerId] : [])
                    currentIndex: panel.key.layerId ? Math.max(0, model.indexOf(panel.key.layerId)) : 0
                    onActivated: doc.setTouchKeyValue(panel.keyId, "layerId", currentIndex === 0 ? "" : currentText)
                    Accessible.name: qsTr("Layer the key switches to")
                }
                Label { text: qsTr("Hint"); color: Ui.subtle }
                TextField {
                    objectName: "touchHint"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    enabled: !panel.key.gap
                    text: panel.key.hint || ""
                    placeholderText: qsTr("small label, e.g. the long-press default")
                    onEditingFinished: if (text !== (panel.key.hint || "")) doc.setTouchKeyValue(panel.keyId, "hint", text)
                    Accessible.name: qsTr("Hint")
                }
                Label { text: qsTr("Width"); color: Ui.subtle }
                TextField {
                    objectName: "touchWidth"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: panel.key.hasWidth ? String(panel.key.width) : ""
                    placeholderText: qsTr("1 key unit")
                    validator: DoubleValidator { bottom: 0.01; top: 100; notation: DoubleValidator.StandardNotation; locale: "C" }
                    onEditingFinished: {
                        const have = panel.key.hasWidth ? String(panel.key.width) : ""
                        if (text === have)
                            return
                        if (text === "")
                            doc.setTouchKeyValue(panel.keyId, "width", "")
                        else
                            doc.setTouchKeyValue(panel.keyId, "width", Number(text))
                    }
                    Accessible.name: qsTr("Width in key units")
                }
            }
            CheckBox {
                text: qsTr("Stretches to fill its row")
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                clip: true
                enabled: !panel.key.gap
                checked: !!panel.key.stretch
                onToggled: doc.setTouchKeyValue(panel.keyId, "stretch", checked)
            }
            CheckBox {
                text: qsTr("Gap (empty space)")
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                clip: true
                checked: !!panel.key.gap
                onToggled: doc.setTouchKeyValue(panel.keyId, "gap", checked)
            }

            // ---------------------------------------------------------------------------------------------------
            // Long press and multi-tap: ordered lists of key ids. A new entry that names no key defines one with
            // the entry as its output.
            Repeater {
                model: [
                    { member: "longPressKeyIds", title: qsTr("Long press"), list: panel.key.longPress || [], withDefault: true,
                      empty: qsTr("No long-press choices.") },
                    { member: "multiTapKeyIds", title: qsTr("Multi-tap"), list: panel.key.multiTap || [], withDefault: false,
                      empty: qsTr("No multi-tap keys. The first entry is typed on the second quick tap.") }
                ]
                delegate: ColumnLayout {
                    id: listSection
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 4
                    SectionHeader { text: listSection.modelData.title }
                    Label {
                        visible: listSection.modelData.list.length === 0
                        text: listSection.modelData.empty
                        color: Ui.subtle
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Repeater {
                        model: listSection.modelData.list
                        delegate: RowLayout {
                            id: entry
                            required property string modelData
                            required property int index
                            Layout.fillWidth: true
                            spacing: 2
                            RadioButton {
                                visible: listSection.modelData.withDefault
                                checked: panel.key.longPressDefault === entry.modelData
                                onClicked: doc.setTouchKeyValue(panel.keyId, "longPressDefaultKeyId", entry.modelData)
                                Accessible.name: qsTr("Default choice %1").arg(entry.modelData)
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("The choice preselected when the popup opens")
                            }
                            Label {
                                text: (doc.revision, panel.labelOf(entry.modelData))
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                elide: Text.ElideRight
                                font.pixelSize: Qt.application.font.pixelSize * 1.1
                            }
                            ToolButton {
                                text: "▲"
                                enabled: entry.index > 0
                                onClicked: doc.setTouchKeyList(panel.keyId, listSection.modelData.member, panel.moved(listSection.modelData.list, entry.index, -1))
                                Accessible.name: qsTr("Move %1 up").arg(entry.modelData)
                            }
                            ToolButton {
                                text: "▼"
                                enabled: entry.index < listSection.modelData.list.length - 1
                                onClicked: doc.setTouchKeyList(panel.keyId, listSection.modelData.member, panel.moved(listSection.modelData.list, entry.index, 1))
                                Accessible.name: qsTr("Move %1 down").arg(entry.modelData)
                            }
                            ToolButton {
                                text: "✎"
                                onClicked: panel.openKey(entry.modelData)
                                Accessible.name: qsTr("Edit key %1").arg(entry.modelData)
                            }
                            ToolButton {
                                text: "✕"
                                onClicked: doc.setTouchKeyList(panel.keyId, listSection.modelData.member, panel.without(listSection.modelData.list, entry.index))
                                Accessible.name: qsTr("Remove %1").arg(entry.modelData)
                            }
                        }
                    }
                    Button {
                        visible: listSection.modelData.withDefault && !!panel.key.longPressDefault
                        text: qsTr("No Default Choice")
                        flat: true
                        onClicked: doc.setTouchKeyValue(panel.keyId, "longPressDefaultKeyId", "")
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Ui.gap
                        TextField {
                            id: addField
                            objectName: listSection.modelData.member + "Add"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            placeholderText: qsTr("Key id or character")
                            onAccepted: addButton.clicked()
                            Accessible.name: qsTr("Add to %1").arg(listSection.modelData.title)
                        }
                        Button {
                            id: addButton
                            text: qsTr("Add")
                            enabled: panel.validId(addField.text) && addField.text !== panel.keyId
                            onClicked: {
                                if (!enabled)
                                    return
                                doc.setTouchKeyList(panel.keyId, listSection.modelData.member, listSection.modelData.list.concat([addField.text]))
                                addField.text = ""
                            }
                        }
                    }
                }
            }

            // ---------------------------------------------------------------------------------------------------
            SectionHeader { text: qsTr("Flicks") }
            Label {
                visible: panel.flicks.length === 0
                text: qsTr("No flicks. A flick is a path of directions (n, ne, e, se, s, sw, w, nw) and the key it types.")
                color: Ui.subtle
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Repeater {
                model: panel.flicks
                delegate: RowLayout {
                    id: seg
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: 2
                    Label {
                        text: seg.modelData.directions + "  →  " + seg.modelData.keyId
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        elide: Text.ElideRight
                    }
                    ToolButton {
                        text: "✕"
                        onClicked: doc.setFlickSegments(panel.keyId, panel.without(panel.flicks, seg.index))
                        Accessible.name: qsTr("Remove the flick %1").arg(seg.modelData.directions)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Ui.gap
                TextField {
                    id: flickDirs
                    Layout.preferredWidth: 70
                    placeholderText: qsTr("ne")
                    validator: RegularExpressionValidator { regularExpression: /^((n|e|s|w|ne|nw|se|sw)( |$))*$/ }
                    Accessible.name: qsTr("Flick directions")
                }
                TextField {
                    id: flickKey
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    placeholderText: qsTr("key id")
                    Accessible.name: qsTr("Key the flick types")
                }
                Button {
                    text: qsTr("Add")
                    enabled: flickDirs.text.trim() !== "" && panel.validId(flickKey.text)
                    onClicked: {
                        doc.setFlickSegments(panel.keyId, panel.flicks.concat([{ directions: flickDirs.text, keyId: flickKey.text }]))
                        flickDirs.text = ""
                        flickKey.text = ""
                    }
                }
            }

            // ---------------------------------------------------------------------------------------------------
            SectionHeader {
                visible: panel.atPlace
                text: qsTr("Row %1").arg(panel.row + 1)
            }
            GridLayout {
                visible: panel.atPlace
                columns: 2
                columnSpacing: Ui.gap
                rowSpacing: 4
                Layout.fillWidth: true
                Label { text: qsTr("Height"); color: Ui.subtle }
                TextField {
                    objectName: "touchRowHeight"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: String(panel.rowHeight)
                    validator: DoubleValidator { bottom: 0.01; top: 100; notation: DoubleValidator.StandardNotation; locale: "C" }
                    onEditingFinished: if (Number(text) !== panel.rowHeight) doc.setTouchRowHeight(panel.setIndex, panel.layerIndex, panel.row, Number(text))
                    Accessible.name: qsTr("Row height, relative to the other rows")
                }
                Button {
                    text: qsTr("Add Row Above")
                    Layout.fillWidth: true
                    onClicked: {
                        doc.insertTouchRow(panel.setIndex, panel.layerIndex, panel.row)
                        panel.selectPlace(panel.row, 0)
                    }
                }
                Button {
                    objectName: "touchAddRowBelow"
                    text: qsTr("Add Row Below")
                    Layout.fillWidth: true
                    onClicked: {
                        doc.insertTouchRow(panel.setIndex, panel.layerIndex, panel.row + 1)
                        panel.selectPlace(panel.row + 1, 0)
                    }
                }
                Button {
                    text: qsTr("Move Row Up")
                    enabled: panel.row > 0
                    Layout.fillWidth: true
                    onClicked: {
                        doc.moveTouchRow(panel.setIndex, panel.layerIndex, panel.row, panel.row - 1)
                        panel.selectPlace(panel.row - 1, panel.index)
                    }
                }
                Button {
                    text: qsTr("Move Row Down")
                    enabled: panel.row < panel.rowCount - 1
                    Layout.fillWidth: true
                    onClicked: {
                        doc.moveTouchRow(panel.setIndex, panel.layerIndex, panel.row, panel.row + 1)
                        panel.selectPlace(panel.row + 1, panel.index)
                    }
                }
                Button {
                    text: qsTr("Remove Row")
                    enabled: panel.rowCount > 1
                    Layout.fillWidth: true
                    onClicked: {
                        doc.removeTouchRow(panel.setIndex, panel.layerIndex, panel.row)
                        panel.selectPlace(Math.min(panel.row, panel.rowCount - 1), 0)
                    }
                }
            }
        }
    }
}
