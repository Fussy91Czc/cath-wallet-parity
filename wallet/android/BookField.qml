import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: control
    implicitHeight: 46
    leftPadding: 12
    rightPadding: 12
    font.pixelSize: 15
    color: "#30221b"
    placeholderTextColor: "#6b5a4b"
    selectionColor: "#6d3327"
    selectedTextColor: "#fff5df"
    selectByMouse: true
    background: Rectangle {
        color: "#fffaee"
        radius: 4
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? "#965728" : "#cabb9d"
    }
}
