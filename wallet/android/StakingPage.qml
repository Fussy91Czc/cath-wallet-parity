import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: staking
    required property bool hasStakingReview
    readonly property real blocksLeft: nativeWallet.networkBlocks < 1 ? -1
        : Math.max(0, nativeWallet.stakingHeight - (nativeWallet.networkBlocks - 1))
    readonly property bool atTip: blocksLeft === 0 && nativeWallet.scannedBlocks >= nativeWallet.networkBlocks
    readonly property bool canPrepare: nativeWallet.stakingReady && atTip && !nativeWallet.busy && !nativeWallet.review.id &&
        (pqStake === null || (!pqStake.view.busy && !pqStake.view.pending && !pqStake.view.reviewing))

    component Note: Text {
        Layout.fillWidth: true
        color: "#564538"
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }

    Note {
        objectName: "stakingActivation"
        text: qsTr("Aktivace stakingu od bloku %1").arg(nativeWallet.stakingHeight)
    }
    Note {
        text: {
            if (staking.blocksLeft < 0)
                return qsTr("Výška hlavní sítě zatím není dostupná.")
            if (staking.blocksLeft > 0)
                return qsTr("Do aktivace zbývá bloků %1.").arg(staking.blocksLeft)
            if (!staking.atTip)
                return qsTr("Počkej na dosynchronizování peněženky.")
            return nativeWallet.stakingReady ? qsTr("Staking je aktivní.")
                : qsTr("Načti vklady a ověř dostupnost stakingu.")
        }
    }
    BookButton {
        objectName: "stakingLoad"
        Layout.fillWidth: true
        text: qsTr("Načíst moje vklady")
        enabled: staking.atTip && !nativeWallet.busy
        onClicked: nativeWallet.loadStakes()
    }
    Note {
        visible: !!nativeWallet.review.id && !staking.hasStakingReview
        text: qsTr("Nejprve dokonči rozpracovanou platbu v kapitole Odeslat.")
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: nativeWallet.stakingReady && !nativeWallet.review.id
        Note { text: qsTr("Nový vklad"); font.bold: true }
        BookField {
            id: amount
            Layout.fillWidth: true
            placeholderText: qsTr("Částka v CATH")
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            Accessible.name: placeholderText
        }
        ComboBox {
            id: term
            Layout.fillWidth: true
            Accessible.name: qsTr("Doba vkladu")
            model: [10, 30, 90, 180, 365].map(days => qsTr("Doba vkladu · %1 dní").arg(days))
            currentIndex: 1
        }
        BookButton {
            Layout.fillWidth: true
            text: qsTr("Zkontrolovat vklad")
            enabled: staking.canPrepare
            onClicked: nativeWallet.prepareStake(amount.text, [10, 30, 90, 180, 365][term.currentIndex])
        }
        Note { text: qsTr("Moje vklady"); font.bold: true }
        Note { visible: nativeWallet.stakes.length === 0; text: qsTr("Zatím nemáš žádný vklad.") }
        Repeater {
            model: nativeWallet.stakes
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                Note { text: qsTr("%1 CATH · %2 dní").arg(modelData.amount).arg(modelData.days) }
                Note { text: modelData.id; wrapMode: Text.WrapAnywhere; font.pixelSize: 12 }
                Note { visible: !!modelData.withdrawal; text: qsTr("Vybráno") }
                BookButton {
                    Layout.fillWidth: true
                    visible: !modelData.withdrawal
                    text: qsTr("Zkontrolovat výběr")
                    enabled: staking.canPrepare
                    onClicked: nativeWallet.prepareWithdrawal(modelData.id, modelData.output)
                }
            }
        }
    }
    Loader {
        Layout.fillWidth: true
        active: pqStake !== null
        visible: active && nativeWallet.open && !staking.hasStakingReview
        sourceComponent: Component { PostQuantumStake { controller: pqStake } }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: staking.hasStakingReview
        Note {
            text: nativeWallet.review.kind === "stake"
                ? qsTr("Vklad · %1 CATH na %2 dní").arg(nativeWallet.review.amount || "").arg(nativeWallet.review.days || 0)
                : qsTr("Výběr vkladu · jistina %1 CATH").arg(nativeWallet.review.amount || "")
        }
        Note { text: qsTr("Síťový poplatek · %1 CATH").arg(nativeWallet.review.fee || "") }
        Note {
            visible: nativeWallet.review.kind === "unstake"
            text: qsTr("Při výběru před koncem sjednané doby se odměna nevyplatí.")
        }
        BookButton {
            Layout.fillWidth: true
            text: nativeWallet.review.committed ? qsTr("Zopakovat předání transakce") : qsTr("Potvrdit a odeslat")
            enabled: !nativeWallet.busy && (staking.atTip || Boolean(nativeWallet.review.committed))
            onClicked: nativeWallet.send()
        }
        BookButton {
            Layout.fillWidth: true
            text: qsTr("Zrušit")
            enabled: !nativeWallet.busy && !nativeWallet.review.committed
            onClicked: nativeWallet.cancelReview()
        }
    }
}
