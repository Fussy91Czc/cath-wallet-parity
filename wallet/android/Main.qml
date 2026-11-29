import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 1180
    height: 780
    minimumWidth: 300
    minimumHeight: 420
    visible: true
    color: "#191311"
    title: qsTr("CATH Wallet · Kniha apoštola")

    property bool bookOpened: false
    property bool opening: false
    property bool toolbarExpanded: false
    readonly property bool foldableToolbar: compact || Qt.platform.os === "android"
    readonly property bool toolbarOpen: !bookOpened || !foldableToolbar || toolbarExpanded
    property bool compact: width < 680
    property int page: 0
    readonly property color ink: "#30221b"
    readonly property color subdued: "#655444"
    readonly property color wine: "#68291f"
    readonly property string displaySerif: "Georgia"
    readonly property var chapters: [qsTr("Přehled"), qsTr("Odeslat"), qsTr("Přijmout"), qsTr("Historie"), qsTr("Boží slova"), qsTr("Těžba"), qsTr("Bible"), qsTr("Nastavení"), qsTr("Staking"), qsTr("Zpovědnice"), qsTr("Oltář")]
    readonly property var hints: [
        qsTr("Zůstatek a síť"), qsTr("Platby CATH"), qsTr("Příjem plateb"), qsTr("Pohyb mincí"), qsTr("Obnovovací fráze peněženky"), qsTr("Těžba na CPU"), qsTr("Biblia Catholica"), qsTr("Jazyk a aktualizace"), qsTr("Vklady a výběry CATH"), qsTr("Globální chat CATH"), qsTr("Satirické příspěvky v CATH")
    ]

    function turnTo(index) {
        if (index >= 0 && index < chapters.length) {
            if (page === 1 && index !== 1)
                wallet.stopVoice()
            if (index !== page) nativeWallet.hideWords()
            page = index
            pageScroll.contentY = 0
        }
    }

    function openBook() {
        if (!bookOpened && !opening) {
            opening = true
            openingAnimation.start()
        }
    }

    Component.onCompleted: coverButton.forceActiveFocus()

    onClosing: function(event) {
        if (Qt.platform.os === "android" && bookOpened) {
            event.accepted = false
            closeBook()
        }
    }

    Shortcut {
        sequence: "Back"
        enabled: Qt.platform.os === "android" && window.bookOpened && !Qt.inputMethod.visible
        onActivated: window.closeBook()
    }

    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state !== Qt.ApplicationActive && wallet.recording)
                wallet.stopVoice()
        }
    }

    header: Rectangle {
        height: (window.toolbarOpen ? details.height : 0) + (toolbarToggle.visible ? 44 : 0)
        clip: true
        Behavior on height { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        color: "#1d1512"
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#50392a"
        }
        Item {
            id: details
            width: parent.width
            height: window.compact ? 100 : 66
            y: (window.toolbarOpen ? 0 : -height)
            Behavior on y { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
            visible: y > -height
            enabled: window.toolbarOpen
            RowLayout {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: window.compact ? 50 : details.height
                anchors.leftMargin: window.compact ? 10 : 28
                anchors.rightMargin: anchors.leftMargin
                spacing: 10
                Rectangle {
                    width: 7
                    height: 7
                    color: "#efd3a0"
                    rotation: 45
                    Accessible.ignored: true
                }
                Text {
                    text: "CATH"
                    color: "#efd3a0"
                    font.family: window.displaySerif
                    font.letterSpacing: 2
                    font.bold: true
                    font.pixelSize: window.compact ? 17 : 21
                }
                Text {
                    visible: !window.compact
                    text: qsTr("Peněženka")
                    color: "#bb9f87"
                    font.pixelSize: 14
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: "v" + Qt.application.version
                    color: "#e1be8f"
                    font.pixelSize: 12
                }
                LanguageSwitch { visible: !window.compact; inHeader: true }
                BookButton {
                    objectName: "openSettings"
                    coverAction: true
                    text: qsTr("Nastavení")
                    Accessible.name: qsTr("Nastavení")
                    onClicked: {
                        window.turnTo(7)
                        window.openBook()
                    }
                }
                BookButton {
                    visible: window.compact && window.bookOpened
                    coverAction: true
                    text: qsTr("Zavřít knihu")
                    onClicked: window.closeBook()
                }
            }
            RowLayout {
                visible: window.compact
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                height: 50
                spacing: 10
                Text { text: qsTr("Jazyk"); color: "#efd3a0"; font.pixelSize: 14 }
                LanguageSwitch { inHeader: true }
            }
        }
        BookButton {
            id: toolbarToggle
            objectName: "toolbarToggle"
            visible: window.foldableToolbar && window.bookOpened
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 44
            coverAction: true
            text: window.toolbarExpanded ? qsTr("Skrýt lištu") : qsTr("Zobrazit lištu")
            Accessible.description: qsTr("Kapitoly, nastavení a jazyk")
            onClicked: window.toolbarExpanded = !window.toolbarExpanded
        }
    }

    footer: Item {
        height: window.compact ? 34 : 40
        Text {
            anchors.centerIn: parent
            color: "#ba9c7a"
            text: qsTr("Hashrate s tebou.")
            font.family: window.displaySerif
            font.italic: true
            font.pixelSize: 15
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: "#2d2019" }
            GradientStop { position: 1; color: "#171210" }
        }
    }

    Item {
        id: closedBook
        objectName: "closedBook"
        anchors.fill: parent
        visible: !window.bookOpened
        readonly property real coverWidth: Math.max(182, Math.min(420, width - 56, (height - 40) * 0.8))

        Rectangle {
            anchors.centerIn: cover
            anchors.horizontalCenterOffset: 6
            anchors.verticalCenterOffset: 8
            width: cover.width + 12
            height: cover.height + 10
            radius: 10
            color: "#110d0b"
        }
        Rectangle {
            anchors.top: cover.top
            anchors.topMargin: 6
            anchors.left: cover.left
            anchors.leftMargin: 10
            width: cover.width
            height: cover.height
            radius: 9
            color: "#bda476"
            border.color: "#725034"
        }
        Item {
            id: cover
            anchors.centerIn: parent
            width: closedBook.coverWidth
            height: width * 1.25
            transform: Rotation {
                id: coverRotation
                origin.x: 0
                origin.y: cover.height / 2
                axis.y: 1
                angle: 0
            }

            Image {
                anchors.fill: parent
                source: "assets/bible-cover.jpg"
                fillMode: Image.PreserveAspectFit
                Accessible.ignored: true
            }
            Column {
                width: parent.width - 34
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height * 0.49
                spacing: Math.round(cover.width * 0.035)
                Text {
                    width: parent.width
                    text: qsTr("Kniha\napoštola")
                    horizontalAlignment: Text.AlignHCenter
                    color: "#f5d699"
                    style: Text.Raised
                    styleColor: "#381a13"
                    font.family: window.displaySerif
                    font.pixelSize: cover.width * 0.127
                    lineHeight: 0.9
                }
                BookButton {
                    id: coverButton
                    objectName: "openBook"
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("Otevřít peněženku")
                    coverAction: true
                    onClicked: window.openBook()
                }
            }
        }
        SequentialAnimation {
            id: openingAnimation
            NumberAnimation {
                target: coverRotation
                property: "angle"
                to: -75
                duration: 225
                easing.type: Easing.InCubic
            }
            ScriptAction {
                script: {
                    window.toolbarExpanded = false
                    window.bookOpened = true
                    window.opening = false
                    coverRotation.angle = 0
                    if (window.foldableToolbar) toolbarToggle.forceActiveFocus()
                    else chapterRail.itemAt(0).forceActiveFocus()
                }
            }
        }
    }

    Rectangle {
        id: book
        objectName: "openBookFrame"
        visible: window.bookOpened
        anchors.fill: parent
        anchors.margins: window.compact ? 10 : 26
        radius: 10
        color: "#572921"
        border.color: "#8e6348"

        GridLayout {
            anchors.fill: parent
            anchors.margins: window.compact ? 4 : 8
            columns: window.compact ? 1 : 2
            rowSpacing: 0
            columnSpacing: 0

            Rectangle {
                id: contents
                objectName: "chapterPanel"
                visible: !window.compact || window.toolbarOpen
                Layout.fillWidth: window.compact
                Layout.fillHeight: !window.compact
                Layout.preferredWidth: window.compact ? -1 : 235
                implicitHeight: window.compact ? (window.width < 350 ? 208 : 157) : 320
                gradient: Gradient {
                    GradientStop { position: 0; color: "#f1e6cc" }
                    GradientStop { position: 1; color: "#dfcda8" }
                }

                GridLayout {
                    anchors.fill: parent
                    anchors.margins: window.compact ? 5 : 19
                    rowSpacing: 8
                    columnSpacing: 4
                    columns: window.compact ? (window.width >= 350 ? 4 : 3) : 1
                    Text {
                        visible: !window.compact
                        text: qsTr("Obsah")
                        font.family: window.displaySerif
                        font.pixelSize: 34
                        color: window.wine
                        Layout.topMargin: 10
                        Layout.bottomMargin: 9
                    }
                    Repeater {
                        id: chapterRail
                        model: [0, 1, 2, 3, 4, 5, 6, 8, 9, 10]
                        BookButton {
                            required property int modelData
                            objectName: "chapter" + modelData
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.preferredWidth: window.compact ? 1 : -1
                            leftPadding: window.compact ? 2 : 12
                            rightPadding: leftPadding
                            font.pixelSize: window.compact ? 13 : 15
                            text: window.chapters[modelData]
                            selected: window.page === modelData
                            leftAligned: !window.compact
                            Accessible.description: window.hints[modelData]
                            onClicked: window.turnTo(modelData)
                        }
                    }
                    Item { visible: !window.compact; Layout.fillHeight: true }
                    BookButton {
                        visible: !window.compact
                        text: qsTr("Zavřít knihu")
                        Layout.fillWidth: true
                        onClicked: window.closeBook()
                    }
                }
                Rectangle {
                    visible: !window.compact
                    anchors.right: parent.right
                    height: parent.height
                    width: 1
                    color: "#b49b73"
                }
            }

            Rectangle {
                id: paper
                objectName: "paper"
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#f8efd9"
                clip: true

                Rectangle {
                    anchors.left: parent.left
                    width: 13
                    height: parent.height
                    visible: !window.compact
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#cbb693" }
                        GradientStop { position: 1; color: "#00cbb693" }
                    }
                }
                Flickable {
                    id: pageScroll
                    objectName: "pageScroll"
                    anchors.fill: parent
                    anchors.margins: window.compact ? 12 : 33
                    contentWidth: width
                    contentHeight: pageBody.implicitHeight
                    flickableDirection: Flickable.VerticalFlick
                    onHeightChanged: {
                        if (Qt.platform.os !== "android" || !Qt.inputMethod.visible)
                            return
                        const field = window.activeFocusItem
                        let ancestor = field
                        while (ancestor && ancestor !== pageBody)
                            ancestor = ancestor.parent
                        if (!ancestor)
                            return
                        const bottom = field.mapToItem(pageBody, 0, field.height).y + 12
                        if (bottom > contentY + height)
                            contentY = Math.min(Math.max(0, contentHeight - height), bottom - height)
                    }
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: pageBody
                        objectName: "pageBody"
                        width: pageScroll.width - 8
                        spacing: 11

                        Text {
                            objectName: "pageTitle"
                            Layout.fillWidth: true
                            color: window.wine
                            text: window.chapters[window.page]
                            font.family: window.displaySerif
                            font.pixelSize: window.compact ? 30 : 43
                            wrapMode: Text.Wrap
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: "#cfbc98"
                        }
                        Loader {
                            id: pageLoader
                            objectName: "pageLoader"
                            Layout.fillWidth: true
                            active: window.bookOpened
                            sourceComponent: window.page === 7 ? settingsChapter : window.page === 6 ? bibleChapter
                                : window.page === 5 ? miningChapter : window.page === 9 ? confessionalChapter : window.page === 10 ? altarChapter : nativeChapter
                        }
                    }
                }
            }
        }
    }

    Component {
        id: bibleChapter
        BiblePage { onRequestedTop: { pageScroll.cancelFlick(); pageScroll.contentY = 0 } }
    }
    Component { id: miningChapter; MiningPage {} }
    Component { id: settingsChapter; SettingsPage {} }
    Component { id: confessionalChapter; ConfessionalPage {} }
    Component {
        id: altarChapter
        AltarPage {
            onUnlockRequested: window.turnTo(0)
            onReviewRequested: Qt.callLater(function() { if (window.page === 10) window.turnTo(1) })
        }
    }
    Component {
        id: nativeChapter
        NativePage { page: window.page; onReturnToAltar: window.turnTo(10); onRequestedTop: { pageScroll.cancelFlick(); pageScroll.contentY = 0 } }
    }

    function closeBook() {
        nativeWallet.lock()
        wallet.stopVoice()
        bookOpened = false
        coverButton.forceActiveFocus()
    }

}
