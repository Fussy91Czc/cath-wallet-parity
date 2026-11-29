import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: reader
    spacing: 10
    signal requestedTop()
    property var edition: bibleReader.edition(preferences.language)
    readonly property var sections: edition.sections || []
    readonly property point saved: bibleReader.savedPlace()
    property int bookIndex: Math.min(Math.max(saved.x, 0), Math.max(0, sections.length - 1))
    property int chapterIndex: Math.min(Math.max(saved.y, 0), Math.max(0, book.chapters.length - 1))
    readonly property var book: sections[bookIndex] || {title: "", part: "", chapters: []}
    readonly property var chapter: book.chapters[chapterIndex] || {title: "", rows: []}
    readonly property bool hasPrevious: bookIndex > 0 || chapterIndex > 0
    readonly property bool hasNext: bookIndex + 1 < sections.length || chapterIndex + 1 < book.chapters.length
    readonly property color ink: "#30221b"
    readonly property color muted: "#655444"
    readonly property color wine: "#68291f"

    function selectPlace(b, c) {
        if (b < 0 || b >= sections.length || c < 0 || c >= sections[b].chapters.length)
            return
        bookIndex = b
        chapterIndex = c
        bibleReader.remember(b, c)
        requestedTop()
    }

    function step(direction) {
        const next = chapterIndex + direction
        if (next >= 0 && next < book.chapters.length)
            selectPlace(bookIndex, next)
        else if (direction > 0 && hasNext)
            selectPlace(bookIndex + 1, 0)
        else if (direction < 0 && hasPrevious)
            selectPlace(bookIndex - 1, sections[bookIndex - 1].chapters.length - 1)
    }

    function showPicker(books) {
        picker.books = books
        search.clear()
        picker.open()
        const row = books ? bookIndex : chapterIndex
        Qt.callLater(function() { entries.positionViewAtIndex(row, ListView.Center) })
    }

    Text {
        Layout.fillWidth: true
        text: reader.sections.length
            ? reader.edition.title + " · " + reader.edition.version + "\n" + reader.edition.author
            : qsTr("Text knihy se nepodařilo načíst.")
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: reader.muted
        font.pixelSize: 13
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
    BookButton {
        visible: reader.sections.length > 0
        Layout.fillWidth: true
        leftAligned: true
        text: qsTr("Kniha · %1").arg(reader.book.title)
        Accessible.name: text
        onClicked: reader.showPicker(true)
    }
    Text {
        visible: !!reader.book.part
        Layout.fillWidth: true
        text: reader.book.part
        wrapMode: Text.Wrap
        color: reader.muted
        font.pixelSize: 14
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
    RowLayout {
        visible: reader.sections.length > 0
        Layout.fillWidth: true
        spacing: 5
        BookButton {
            Layout.preferredWidth: 48
            leftPadding: 3
            rightPadding: 3
            text: "‹"
            font.pixelSize: 24
            enabled: reader.hasPrevious
            Accessible.name: qsTr("Předchozí kapitola")
            onClicked: reader.step(-1)
        }
        BookButton {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            leftPadding: 6
            rightPadding: 6
            enabled: !!reader.chapter.number
            text: reader.chapter.number ? qsTr("Kapitola %1 · %2").arg(reader.chapter.number).arg(reader.chapter.title) : reader.chapter.title
            Accessible.name: text
            onClicked: reader.showPicker(false)
        }
        BookButton {
            Layout.preferredWidth: 48
            leftPadding: 3
            rightPadding: 3
            text: "›"
            font.pixelSize: 24
            enabled: reader.hasNext
            Accessible.name: qsTr("Další kapitola")
            onClicked: reader.step(1)
        }
    }
    Repeater {
        model: reader.chapter.rows
        Text {
            required property var modelData
            Layout.fillWidth: true
            text: (modelData.term ? modelData.term + "\n" : modelData.number ? modelData.number + ". " : "") + modelData.text
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            lineHeight: 1.22
            font.family: "serif"
            font.pixelSize: 18
            color: reader.ink
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }
    Image {
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: Math.min(480, reader.width)
        Layout.preferredHeight: visible && implicitWidth > 0 ? width * implicitHeight / implicitWidth : 0
        visible: !!reader.chapter.image
        source: reader.chapter.image ? bibleReader.assetBase() + reader.chapter.image : ""
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        Accessible.role: Accessible.Graphic
        Accessible.name: reader.chapter.caption || ""
    }
    BookButton {
        Layout.fillWidth: true
        visible: reader.hasNext
        text: qsTr("Pokračovat ve čtení")
        onClicked: reader.step(1)
    }

    Dialog {
        id: picker
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(525, parent ? parent.width - 24 : 320)
        height: Math.min(620, parent ? parent.height * 0.8 : 440)
        modal: true
        focus: true
        padding: 12
        property bool books: true
        title: books ? qsTr("Vyber knihu") : qsTr("Vyber kapitolu")
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        readonly property var choices: {
            const query = search.text.toLocaleLowerCase().trim()
            const items = books ? reader.sections : reader.book.chapters
            const rows = []
            for (let i = 0; i < items.length; ++i) {
                const item = items[i]
                const title = !books && item.number ? item.number + " · " + item.title : item.title
                if (title.toLocaleLowerCase().includes(query))
                    rows.push({ originalIndex: i, title: title })
            }
            return rows
        }
        contentItem: ColumnLayout {
            spacing: 5
            BookField {
                id: search
                Layout.fillWidth: true
                placeholderText: qsTr("Hledat v seznamu")
                Accessible.name: placeholderText
                onTextChanged: entries.positionViewAtBeginning()
            }
            ListView {
                id: entries
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: picker.choices
                spacing: 3
                ScrollBar.vertical: ScrollBar {}
                delegate: BookButton {
                    required property var modelData
                    width: ListView.view.width - 8
                    leftAligned: true
                    text: modelData.title
                    selected: modelData.originalIndex === (picker.books ? reader.bookIndex : reader.chapterIndex)
                    onClicked: {
                        const idx = modelData.originalIndex
                        reader.selectPlace(picker.books ? idx : reader.bookIndex, picker.books ? 0 : idx)
                        picker.close()
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: entries.count === 0
                    text: qsTr("Žádné výsledky")
                    color: reader.muted
                }
            }
            BookButton {
                Layout.fillWidth: true
                text: qsTr("Zavřít seznam")
                onClicked: picker.close()
            }
        }
    }
}
