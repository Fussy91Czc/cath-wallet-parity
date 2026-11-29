import QtQuick
import QtQuick.Controls.Basic

Button {
    id: control
    property bool primary: false
    property bool selected: false
    property bool leftAligned: false
    property bool coverAction: false
    font.pixelSize: 14
    font.weight: primary || selected ? Font.DemiBold : Font.Medium
    implicitHeight: Math.max(44, contentItem.implicitHeight + 10)
    leftPadding: 14
    rightPadding: 14
    hoverEnabled: true

    contentItem: Text {
        text: control.text
        font: control.font
        color: !control.enabled ? "#6d5d52"
             : (control.primary || control.coverAction) ? "#fff5dc" : "#471e1b"
        horizontalAlignment: control.leftAligned ? Text.AlignLeft : Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
    }

    background: Rectangle {
        radius: 4
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? "#955619"
                    : control.coverAction ? "#b19358" : "#cdbb97"
        color: !control.enabled ? "#e8ddc5"
             : control.primary ? (control.down ? "#4b1c17" : control.hovered ? "#743026" : "#62251e")
             : control.coverAction ? (control.hovered ? "#6a2d1d" : "#401a14")
             : control.selected ? "#decca5"
             : control.hovered ? "#eddfbf" : "#f8efd9"
    }
}
