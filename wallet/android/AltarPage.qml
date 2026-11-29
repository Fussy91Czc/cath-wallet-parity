import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: altar
    signal unlockRequested()
    signal reviewRequested()
    spacing: 10

    readonly property var offerings: [
        {key: "blessing", title: qsTr("Požehnání"), description: qsTr("Ať ti pool odpoví dřív než modlitba vyprchá."), reward: qsTr("Požehnání odesláno. Ať jsou tvé podíly platné.")},
        {key: "sermon", title: qsTr("Kázání"), description: qsTr("Krátké slovo z digitální kazatelny."), reward: qsTr("Kázání dne: Kdo slíbil jistý výnos, ať jako první ukáže účet.")},
        {key: "cleansing", title: qsTr("Očista"), description: qsTr("Smýt prach z neplatných podílů."), reward: qsTr("Očista dokončena. Historie těžaře si své hříchy pamatuje.")},
        {key: "redemption", title: qsTr("Vykoupení"), description: qsTr("Slavnostní návrat z říše odmítnutých podílů."), reward: qsTr("Vykoupení přijato. Síťový poplatek zůstává smrtelný.")},
        {key: "candle", title: qsTr("Digitální svíčka"), description: qsTr("Zapálit malý plamen v knize."), reward: qsTr("Digitální svíčka hoří. Ať se data cestou neztratí.")},
    ]

    function offeringFor(key) {
        return offerings.find(item => item.key === key)
    }

    component Note: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: "#4c3b2d"
        font.pixelSize: 14
    }

    Note { text: qsTr("Dobrovolné satirické příspěvky autorovi CATH. Síťový poplatek uvidíš před potvrzením.") }

    BookButton {
        Layout.fillWidth: true
        visible: !nativeWallet.open
        text: qsTr("Odemknout peněženku")
        onClicked: altar.unlockRequested()
    }

    Note {
        objectName: "altarReceipt"
        visible: Boolean(nativeWallet.altarReceipt)
        text: altar.offeringFor(nativeWallet.altarReceipt)?.reward || ""
        font.bold: true
    }

    Note {
        visible: nativeWallet.busy || (!nativeWallet.review.altarOffering && nativeWallet.status.length > 0 && nativeWallet.open)
        text: nativeWallet.status
    }

    BookButton {
        Layout.fillWidth: true
        visible: Boolean(nativeWallet.review.id)
        text: qsTr("Zobrazit připravenou platbu")
        onClicked: altar.reviewRequested()
    }

    Repeater {
        model: altar.offerings
        delegate: Rectangle {
            required property var modelData
            objectName: "altar-" + modelData.key
            Layout.fillWidth: true
            implicitHeight: card.implicitHeight + 20
            color: "#fff8e9"
            border.color: "#cbb894"
            radius: 6

            ColumnLayout {
                id: card
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                spacing: 6
                RowLayout {
                    spacing: 10
                    Layout.fillWidth: true
                    Rectangle {
                        Layout.preferredWidth: 47
                        Layout.preferredHeight: 47
                        radius: 4
                        color: "white"
                        border.color: "#d3c9b7"
                        AltarSymbol { anchors.centerIn: parent; kind: modelData.key }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Note { text: modelData.title; font.pixelSize: 16; font.bold: true }
                        Note { text: modelData.description }
                    }
                }
                BookButton {
                    Layout.fillWidth: true
                    text: qsTr("Přispět %1 CATH").arg(nativeWallet.altarPrice(modelData.key))
                    Accessible.name: modelData.title + " · " + text
                    enabled: nativeWallet.altarAvailable && nativeWallet.open && !nativeWallet.busy && !nativeWallet.review.id
                    onClicked: {
                        nativeWallet.prepareAltar(modelData.key)
                    }
                }
            }
        }
    }
    Connections {
        target: nativeWallet
        function onChanged() {
            if (nativeWallet.review.altarOffering && !nativeWallet.review.committed)
                altar.reviewRequested()
        }
    }
}
