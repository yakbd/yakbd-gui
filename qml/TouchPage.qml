import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Touch layouts (SPEC §9.4): the layer sets (one per device class, orientation and minimum width), their layers, and
// the selected layer drawn as rows of keys, with the selected key's panel on the right.
Item {
    id: page
    objectName: "touchPage"
    property int setIndex: 0
    property int layerIndex: 0
    property int selRow: -1
    property int selIndex: -1
    property string openedKey: ""   // a key opened from a list (long press, multi-tap), not at the selected place
    property bool previewLandscape: false
    readonly property var sets: (doc.revision, doc.touchSets())
    readonly property var setInfo: sets[setIndex] || ({})
    readonly property var layers: (doc.revision, doc.touchLayers(setIndex))
    readonly property var layerInfo: layers[layerIndex] || ({})
    readonly property string setPtr: "/touch/" + setIndex
    readonly property string layerPtr: setPtr + "/layers/" + layerIndex
    readonly property string placeId: (doc.revision, selRow >= 0 && selIndex >= 0 ? (doc.valueAt(layerPtr + "/rows/" + selRow + "/" + selIndex) || "") : "")
    readonly property bool landscape: setInfo.orientation === "landscape" || (setInfo.orientation !== "portrait" && previewLandscape)
    readonly property bool hasHardware: (doc.revision, doc.countAt("/hardware/layers") > 0)

    function selectPlace(r, i) {
        openedKey = ""
        selRow = r
        selIndex = i
    }
    function showSet(i) {
        setIndex = i
        layerIndex = 0
        selectPlace(-1, -1)
    }
    function showLayer(i) {
        layerIndex = i
        selectPlace(-1, -1)
    }
    function reveal(pointer) {
        const t = doc.splitPointer(pointer)
        if (t[0] === "touch" && t.length >= 2) {
            setIndex = Math.min(parseInt(t[1]) || 0, Math.max(0, sets.length - 1))
            layerIndex = t[2] === "layers" && t.length >= 4 ? parseInt(t[3]) || 0 : 0
            if (t[4] === "rows" && t.length >= 6)
                selectPlace(parseInt(t[5]) || 0, t.length >= 7 ? parseInt(t[6]) || 0 : 0)
            else
                selectPlace(-1, -1)
        } else if ((t[0] === "keys" || t[0] === "flicks") && t.length >= 2) {
            selectPlace(-1, -1)
            openedKey = t[0] === "keys" ? t[1] : ""
        }
        touchView.forceActiveFocus()
    }

    Connections {
        target: doc
        function onLoadedChanged() { page.showSet(0) }
        function onFilePathChanged() {
            if (page.setIndex >= page.sets.length)
                page.showSet(0)
            else if (page.layerIndex >= page.layers.length)
                page.showLayer(0)
        }
        function onChanged() {
            if (page.setIndex >= page.sets.length)
                page.setIndex = Math.max(0, page.sets.length - 1)
            if (page.layerIndex >= page.layers.length)
                page.layerIndex = Math.max(0, page.layers.length - 1)
        }
    }

    readonly property bool wide: width >= 560

    // No touch layout yet: derive one from the hardware layers (the yakbd tool's rule), or start one.
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 520)
        visible: page.sets.length === 0
        spacing: Ui.gap * 2
        Label {
            text: qsTr("No touch layout")
            font.pixelSize: Qt.application.font.pixelSize * 1.45
            font.weight: Font.DemiBold
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Ui.subtle
            text: qsTr("On-screen keyboards are built from touch layer sets. Without one, the on-screen targets derive a layout from the hardware layers by their own rule; Derive from Hardware writes that layout into the file so that you can change it.")
        }
        RowLayout {
            spacing: Ui.gap
            Button {
                objectName: "deriveTouch"
                text: qsTr("Derive from Hardware")
                highlighted: true
                enabled: page.hasHardware && cli.deriveTarget !== "" && !cli.busy && !(doc.revision, doc.exists("/touch"))
                onClicked: cli.deriveTouch()
                ToolTip.visible: hovered && !enabled
                ToolTip.text: !page.hasHardware ? qsTr("The layout has no hardware layers")
                                                : qsTr("Needs a yakbd tool with an on-screen target (Android on-screen or iOS)")
            }
            Button {
                objectName: "newTouchSet"
                text: qsTr("New Touch Layout")
                onClicked: doc.addTouchSet()
            }
        }
    }

    GridLayout {
        anchors.fill: parent
        anchors.margins: Ui.pad
        visible: page.sets.length > 0
        columns: page.wide ? 2 : 1
        columnSpacing: Ui.pad
        rowSpacing: Ui.gap

        // The left column scrolls, so that the keyboard stays reachable at the smallest window size.
        ScrollView {
            id: leftScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: page.wide ? 0 : 160
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: leftScroll.availableWidth
                spacing: Ui.gap

                // Sets: one per device class / orientation / width
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    Label {
                        text: qsTr("Set")
                        color: Ui.subtle
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: Ui.gap
                    }
                    Repeater {
                        model: page.sets
                        delegate: Button {
                            required property var modelData
                            objectName: "touchSetTab"
                            text: modelData.label
                            checkable: true
                            checked: modelData.index === page.setIndex
                            flat: !checked
                            onClicked: page.showSet(modelData.index)
                            Accessible.name: qsTr("Layer set %1").arg(modelData.label)
                        }
                    }
                    ToolButton {
                        text: qsTr("Set…")
                        onClicked: setMenu.popup()
                        Accessible.name: qsTr("Layer set actions")
                        Menu {
                            id: setMenu
                            MenuItem {
                                text: qsTr("Add Layer Set")
                                onTriggered: {
                                    doc.addTouchSet()
                                    page.showSet(page.sets.length - 1)
                                }
                            }
                            MenuItem {
                                text: qsTr("Remove This Layer Set")
                                onTriggered: {
                                    // The last set takes the touch member with it (an empty list means nothing).
                                    doc.removeAt(page.sets.length > 1 ? page.setPtr : "/touch", qsTr("Remove touch layer set"))
                                    page.showSet(0)
                                }
                            }
                        }
                    }
                }
                // The set's own choices
                Flow {
                    Layout.fillWidth: true
                    spacing: Ui.gap
                    ComboBox {
                        objectName: "touchDeviceClass"
                        width: 170
                        textRole: "text"
                        valueRole: "value"
                        model: [
                            { value: "", text: page.setInfo.shownClass === "tablet" ? qsTr("Tablet (by width)") : qsTr("Phone (by width)") },
                            { value: "phone", text: qsTr("Phone") },
                            { value: "tablet", text: qsTr("Tablet") }
                        ]
                        currentIndex: Math.max(0, indexOfValue(page.setInfo.deviceClass || ""))
                        onActivated: doc.setValueAt(page.setPtr + "/deviceClass", currentValue === "" ? undefined : currentValue, qsTr("Device class"))
                        Accessible.name: qsTr("Device class")
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("A label for formats that sort layouts by device; which set a device uses depends on its width")
                    }
                    ComboBox {
                        objectName: "touchOrientation"
                        width: 170
                        textRole: "text"
                        valueRole: "value"
                        model: [
                            { value: "", text: qsTr("Both orientations") },
                            { value: "portrait", text: qsTr("Portrait") },
                            { value: "landscape", text: qsTr("Landscape") }
                        ]
                        currentIndex: Math.max(0, indexOfValue(page.setInfo.orientation || ""))
                        onActivated: doc.setValueAt(page.setPtr + "/orientation", currentValue === "" ? undefined : currentValue, qsTr("Orientation"))
                        Accessible.name: qsTr("Orientation")
                    }
                    RowLayout {
                        spacing: 4
                        Label { text: qsTr("From"); color: Ui.subtle }
                        TextField {
                            objectName: "touchMinWidth"
                            implicitWidth: 64
                            text: page.setInfo.minDeviceWidth !== undefined && page.setInfo.minDeviceWidth !== null ? String(page.setInfo.minDeviceWidth) : ""
                            placeholderText: qsTr("any")
                            validator: IntValidator { bottom: 1; top: 999 }
                            onEditingFinished: {
                                const have = page.setInfo.minDeviceWidth !== undefined && page.setInfo.minDeviceWidth !== null ? String(page.setInfo.minDeviceWidth) : ""
                                if (text !== have)
                                    doc.setValueAt(page.setPtr + "/minDeviceWidth", text === "" ? undefined : parseInt(text), qsTr("Minimum width"))
                            }
                            Accessible.name: qsTr("Minimum device width in millimetres")
                        }
                        Label { text: qsTr("mm wide"); color: Ui.subtle }
                    }
                    CheckBox {
                        objectName: "touchSystemRow"
                        text: qsTr("Target adds the bottom row")
                        checked: !!page.setInfo.systemRow
                        onToggled: doc.setValueAt(page.setPtr + "/systemRow", checked ? true : undefined, qsTr("System row"))
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("systemRow: the rows leave out next keyboard, layer switch, space and enter; the target adds its own bottom row")
                    }
                    CheckBox {
                        objectName: "touchPreviewLandscape"
                        visible: !page.setInfo.orientation
                        text: qsTr("Preview landscape")
                        checked: page.previewLandscape
                        onToggled: page.previewLandscape = checked
                    }
                }
                // Layers of the set
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    Label {
                        text: qsTr("Layer")
                        color: Ui.subtle
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: Ui.gap
                    }
                    Repeater {
                        model: page.layers
                        delegate: Button {
                            required property var modelData
                            objectName: "touchLayerTab"
                            text: modelData.label
                            checkable: true
                            checked: modelData.index === page.layerIndex
                            flat: !checked
                            onClicked: page.showLayer(modelData.index)
                            Accessible.name: qsTr("Layer %1").arg(modelData.label)
                        }
                    }
                    ToolButton {
                        text: qsTr("Layer…")
                        onClicked: layerMenu.popup()
                        Accessible.name: qsTr("Layer actions")
                        Menu {
                            id: layerMenu
                            MenuItem {
                                text: qsTr("Add Layer…")
                                onTriggered: addLayerDialog.open()
                            }
                            MenuItem {
                                text: qsTr("Remove This Layer")
                                enabled: page.layers.length > 1
                                onTriggered: {
                                    doc.removeAt(page.layerPtr, qsTr("Remove layer %1").arg(page.layerInfo.id))
                                    page.showLayer(0)
                                }
                            }
                        }
                    }
                    RowLayout {
                        spacing: 4
                        Label { text: qsTr("After a key, back to"); color: Ui.subtle }
                        ComboBox {
                            objectName: "touchReturnLayer"
                            implicitWidth: 130
                            model: [qsTr("(stays)")].concat(page.layers.map(l => l.id).filter(id => id !== page.layerInfo.id))
                            currentIndex: page.layerInfo.returnLayerId ? Math.max(0, model.indexOf(page.layerInfo.returnLayerId)) : 0
                            onActivated: doc.setValueAt(page.layerPtr + "/returnLayerId", currentIndex === 0 ? undefined : currentText, qsTr("Return layer"))
                            Accessible.name: qsTr("Layer to return to after a key (one-shot layer)")
                        }
                    }
                }

                TouchView {
                    id: touchView
                    objectName: "touchView"
                    Layout.fillWidth: true
                    Layout.preferredHeight: implicitHeight
                    setIndex: page.setIndex
                    layerIndex: page.layerIndex
                    selRow: page.selRow
                    selIndex: page.selIndex
                    systemRow: !!page.setInfo.systemRow
                    keyAspect: page.landscape ? 0.75 : page.setInfo.shownClass === "tablet" ? 0.95 : 1.35
                    onSelectRequested: function (r, i) { page.selectPlace(r, i) }
                    onEditRequested: panel.focusFirst()
                    focus: true
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Ui.subtle
                    text: qsTr("…  long press    ×  multi-tap    ↗  flicks    →  switches layer. Widths are key units; the widest row fills the keyboard.")
                }
            }
        }

        TouchKeyPanel {
            id: panel
            objectName: "touchKeyPanel"
            Layout.preferredWidth: page.wide ? Math.max(240, Math.min(360, page.width * 0.32)) : -1
            Layout.fillWidth: !page.wide
            Layout.fillHeight: true
            Layout.minimumHeight: page.wide ? 0 : 220
            setIndex: page.setIndex
            layerIndex: page.layerIndex
            row: page.openedKey !== "" ? -1 : page.selRow
            index: page.openedKey !== "" ? -1 : page.selIndex
            keyId: page.openedKey !== "" ? page.openedKey : page.placeId
            onSelectPlace: function (r, i) { page.selectPlace(r, i) }
            onOpenKey: function (id) {
                if (id === page.placeId)
                    page.openedKey = ""
                else
                    page.openedKey = id
            }
        }
    }

    Dialog {
        id: addLayerDialog
        title: qsTr("Add Layer")
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string problem: ""
        onOpened: {
            layerIdField.text = ""
            problem = ""
            layerIdField.forceActiveFocus()
        }
        onAccepted: {
            const p = doc.addTouchLayer(page.setIndex, layerIdField.text)
            if (p !== "") {
                problem = p
                open()
            } else {
                page.showLayer(page.layers.length - 1)
            }
        }
        ColumnLayout {
            spacing: Ui.gap
            Label { text: qsTr("Layer id (for example shift, symbols)") }
            TextField {
                id: layerIdField
                Layout.preferredWidth: 260
                Accessible.name: qsTr("Layer id")
                onAccepted: addLayerDialog.accept()
            }
            Label {
                visible: addLayerDialog.problem !== ""
                text: addLayerDialog.problem
                color: Ui.error
            }
        }
    }
}
