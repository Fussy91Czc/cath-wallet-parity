import QtQuick
import QtQuick.Layouts
Rectangle {
    id: badge
    objectName: "pqProtectionBadge"
    readonly property var controller: typeof pqStatusBadge === "undefined" ? null : pqStatusBadge
    readonly property bool confirmed: controller !== null && controller.confirmed
    readonly property bool balanceVerified: controller !== null && controller.balanceVerified === true
    readonly property string lastKnownAmount: controller !== null && typeof controller.lastKnownAmount === "string" ? controller.lastKnownAmount : ""
    readonly property int backupState: typeof pqSetup === "undefined" || pqSetup === null ? -1 : pqSetup.backupState
    Layout.fillWidth: true
    implicitHeight: content.implicitHeight + 20
    radius: 8
    color: confirmed ? "#e1eee7" : "#ededed"
    border.color: confirmed ? "#368263" : "#8a8a8a"
    Accessible.role: Accessible.StaticText
    Accessible.name: label.text + ". " + (backupStatus.visible ? backupStatus.text + ". " : "") + detail.text
    RowLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 10
        spacing: 10
        Image {
            objectName: "pqProtectionShield"
            Layout.preferredWidth: 48
            Layout.preferredHeight: 48
            source: badge.confirmed ? "qrc:/pq-brand/pq-shield-confirmed.png" : "qrc:/pq-brand/pq-shield-inactive.png"
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: false // Android emulator GLES rejects mipmap generation for this texture.
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Text {
                id: label
                Layout.fillWidth: true
                color: badge.confirmed ? "#173f30" : "#282828"
                font.bold: true
                wrapMode: Text.Wrap
                text: badge.confirmed ? qsTr("PQ prostředky potvrzeny")
                    : badge.balanceVerified ? qsTr("PQ zůstatek ověřen")
                    : badge.lastKnownAmount.length > 0 ? qsTr("Ověřuji aktuální stav PQ prostředků")
                    : qsTr("Postkvantová ochrana neaktivní nebo neověřená")
            }
            Text {
                id: backupStatus
                objectName: "pqBackupStatus"
                Layout.fillWidth: true
                visible: badge.backupState >= 0
                color: badge.confirmed ? "#173f30" : "#282828"
                font.bold: true
                font.pixelSize: 13
                wrapMode: Text.Wrap
                text: badge.backupState === 2 ? qsTr("Záloha ověřena")
                    : badge.backupState === 1 ? qsTr("Záloha uložena · čeká na ověření")
                    : badge.backupState === 3 ? qsTr("Stav zálohy nelze ověřit")
                    : qsTr("Záloha zatím neověřena")
            }
            Text {
                id: detail
                Layout.fillWidth: true
                color: badge.confirmed ? "#27583f" : "#484848"
                wrapMode: Text.Wrap
                font.pixelSize: 12
                text: badge.confirmed ? qsTr("Vlastním uzlem ověřeno: %1 CATH v PQ výstupech. Nejde o potvrzení ochrany celého zůstatku.").arg(badge.controller ? badge.controller.amount : '')
                    : badge.balanceVerified ? qsTr("Na tomto PQ klíči nejsou potvrzené prostředky.")
                    : badge.lastKnownAmount.length > 0 ? qsTr("Naposledy ověřeno: %1 CATH. Aktualizuji stav podle uzlu; šedý štít během ověřování neznamená ztrátu prostředků.").arg(badge.lastKnownAmount)
                    : qsTr("Barevný štít se objeví až po ověření potvrzených prostředků na postkvantovém klíči.")
            }
        }
    }
}
