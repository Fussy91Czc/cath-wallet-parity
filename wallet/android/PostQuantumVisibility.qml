import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property string walletAddress
    required property var preferenceStore
    property string savedChoice: ""
    property bool saveFailed: false
    spacing: 6

    function reload() {
        savedChoice = preferenceStore && walletAddress
                      ? preferenceStore.readAmountVisibility(walletAddress) : ""
    }
    function choose(value) {
        saveFailed = !preferenceStore.writeAmountVisibility(walletAddress, value)
        reload()
    }
    onWalletAddressChanged: { saveFailed = false; reload() }
    Component.onCompleted: reload()
    Connections {
        target: panel.preferenceStore
        function onAmountVisibilityChanged() { panel.reload() }
    }
    component Explanation: Text {
        Layout.fillWidth: true
        color: "#49392f"
        wrapMode: Text.Wrap
    }
    Explanation {
        text: qsTr("Viditelnost částky při postkvantovém převodu")
        font.bold: true
        Accessible.role: Accessible.Heading
    }
    Explanation {
        text: qsTr("Tato volba platí pro budoucí převody z této peněženky. Jejím uložením se nic neodesílá ani nezveřejňuje.")
    }
    ButtonGroup { id: choices }
    RadioButton {
        objectName: "pqVisibilityPrivate"
        ButtonGroup.group: choices
        enabled: panel.walletAddress.length > 0
        text: qsTr("Zachovat částku soukromou")
        Accessible.description: privateInfo.text
        checked: panel.savedChoice === "private"
        onClicked: panel.choose("private")
    }
    Explanation {
        id: privateInfo
        text: qsTr("Hodí se pro osobní úspory nebo výplaty. Ostatní částku na řetězci neuvidí. Dokud síť nepodporuje soukromý postkvantový převod, mince zůstanou pod dosavadní ochranou.")
    }
    RadioButton {
        objectName: "pqVisibilityPublic"
        ButtonGroup.group: choices
        enabled: panel.walletAddress.length > 0
        text: qsTr("Povolit veřejnou částku")
        Accessible.description: publicInfo.text
        checked: panel.savedChoice === "public"
        onClicked: panel.choose("public")
    }
    Explanation {
        id: publicInfo
        text: qsTr("Hodí se pro sbírku nebo veřejný rozpočet. Každý si může ověřit částku a sledovat další pohyb těchto mincí. Před převodem částku ještě potvrdíš. Po zveřejnění ji už nelze skrýt.")
    }
    BookButton {
        objectName: "pqVisibilityClear"
        visible: panel.savedChoice !== ""
        text: qsTr("Odložit rozhodnutí")
        Accessible.name: text
        onClicked: panel.choose("")
    }
    Explanation {
        visible: !panel.walletAddress
        text: qsTr("Pro změnu volby odemkni peněženku.")
    }
    Explanation {
        visible: panel.saveFailed
        text: qsTr("Volbu se nepodařilo uložit.")
        color: "#7e1822"
    }
}
