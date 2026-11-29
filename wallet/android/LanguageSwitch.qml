import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

RowLayout {
    id: selector
    property bool inHeader: false
    spacing: inHeader ? 3 : 6
    Repeater {
        model: [{code: "cs", name: "Čeština"}, {code: "en", name: "English"}, {code: "de", name: "Deutsch"}]
        BookButton {
            required property var modelData
            objectName: (selector.inHeader ? "headerLanguage_" : "settingsLanguage_") + modelData.code
            text: selector.inHeader ? modelData.code.toUpperCase() : modelData.name
            selected: preferences !== null && preferences.language === modelData.code
            coverAction: selector.inHeader && !selected
            Layout.fillWidth: !selector.inHeader
            Layout.preferredWidth: selector.inHeader ? 47 : 1
            Layout.minimumWidth: selector.inHeader ? 44 : 0
            leftPadding: 4
            rightPadding: 4
            Accessible.name: selector.inHeader ? modelData.name + " (" + text + ")" : modelData.name
            Accessible.checkable: true
            Accessible.checked: selected
            onClicked: preferences.language = modelData.code
        }
    }
}
