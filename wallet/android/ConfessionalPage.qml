import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    spacing: 10
    Component.onCompleted: confessional.setVisible(true)
    Component.onDestruction: if (confessional) confessional.setVisible(false)
    Connections {
        target: confessional
        function onSent() { message.clear() }
    }
    ComboBox {
        id: roomPicker
        objectName: "confessionalRooms"
        Layout.fillWidth: true
        Accessible.name: qsTr("Místnost")
        textRole: "name"
        valueRole: "code"
        model: confessional.rooms
        enabled: !confessional.busy
    }
    RowLayout {
        Layout.fillWidth: true
        BookButton {
            Layout.fillWidth: true
            text: qsTr("Vstoupit")
            enabled: !confessional.busy && roomPicker.currentIndex >= 0
            onClicked: confessional.join(roomPicker.currentValue)
        }
        BookButton {
            Layout.fillWidth: true
            visible: confessional.joined
            text: qsTr("Odejít")
            enabled: !confessional.busy
            onClicked: confessional.leave()
        }
    }
    Text {
        Layout.fillWidth: true
        visible: confessional.joined
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: "#44362c"
        text: qsTr("%1 · Online %2").arg(confessional.nickname).arg(confessional.online)
    }
    ListView {
        id: history
        Layout.fillWidth: true
        Layout.preferredHeight: 295
        visible: confessional.joined
        clip: true
        spacing: 5
        model: confessional.messages
        onCountChanged: positionViewAtEnd()
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            required property var modelData
            width: ListView.view.width
            height: entry.implicitHeight + 16
            color: modelData.mine ? "#e2d3b9" : "#f3e8d3"
            radius: 6
            ColumnLayout {
                id: entry
                x: 8
                y: 8
                width: parent.width - 16
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.bold: true
                    text: modelData.nick
                    color: "#44362c"
                }
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    text: modelData.body
                    color: "#30221b"
                }
                ToolButton {
                    visible: !modelData.mine
                    enabled: !confessional.busy
                    text: qsTr("Nahlásit")
                    onClicked: confessional.report(modelData.id)
                }
            }
        }
    }
    BookField {
        id: message
        Layout.fillWidth: true
        visible: confessional.joined
        enabled: !confessional.busy
        maximumLength: 500
        placeholderText: qsTr("Veřejná zpráva")
        onAccepted: confessional.send(text)
    }
    BookButton {
        Layout.fillWidth: true
        visible: confessional.joined
        enabled: !confessional.busy && message.text.trim().length
        text: qsTr("Odeslat zprávu")
        onClicked: confessional.send(message.text)
    }
    Text {
        Layout.fillWidth: true
        visible: confessional.error.length > 0
        text: confessional.error
        color: "#682f23"
        wrapMode: Text.Wrap
    }
}
