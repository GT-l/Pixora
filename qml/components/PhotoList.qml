import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

Rectangle {
    id: root
    color: theme.bg
    property var theme: PixoraTheme {}
    signal photoClicked(int row, int modifiers)
    signal photoDoubleClicked(int row)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            Rectangle { Layout.fillWidth: true; Layout.preferredWidth: 40; color: "transparent" }
            Label { Layout.preferredWidth: 220; text: qsTr("文件名"); color: root.theme.textSub; font.pixelSize: 11; font.bold: true }
            Label { Layout.preferredWidth: 80; text: qsTr("格式"); color: root.theme.textSub; font.pixelSize: 11; font.bold: true }
            Label { Layout.preferredWidth: 90; text: qsTr("尺寸"); color: root.theme.textSub; font.pixelSize: 11; font.bold: true }
            Label { Layout.preferredWidth: 90; text: qsTr("大小"); color: root.theme.textSub; font.pixelSize: 11; font.bold: true }
            Label { Layout.preferredWidth: 150; text: qsTr("修改时间"); color: root.theme.textSub; font.pixelSize: 11; font.bold: true }
            Label { Layout.fillWidth: true; text: qsTr("星级 / 标签"); color: root.theme.textSub; font.pixelSize: 11; font.bold: true }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: root.theme.border
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: App.filtered
            currentIndex: -1
            delegate: Item {
                width: list.width
                height: 36

                Rectangle {
                    anchors.fill: parent
                    color: model.selected ? root.theme.accent : (mouseArea.containsMouse ? root.theme.surfaceLight : (index % 2 === 0 ? root.theme.surface : "transparent"))
                    opacity: model.selected ? 0.35 : 1.0
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    spacing: 0
                    Image {
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        source: {
                            const cached = App.thumbnailUrl(model.photoId)
                            return cached !== "" ? cached : App.imageUrl(model.path)
                        }
                        Component.onCompleted: {
                            if (App.thumbnailUrl(model.photoId) === "")
                                App.requestThumbnail(model.photoId, 64)
                        }
                    }
                    Label {
                        Layout.preferredWidth: 220
                        text: model.fileName
                        color: root.theme.text
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }
                    Label { Layout.preferredWidth: 80; text: model.format; color: root.theme.textSub; font.pixelSize: 11 }
                    Label { Layout.preferredWidth: 90; text: model.width + "×" + model.height; color: root.theme.textSub; font.pixelSize: 11 }
                    Label { Layout.preferredWidth: 90; text: formatBytes(model.fileSize); color: root.theme.textSub; font.pixelSize: 11 }
                    Label { Layout.preferredWidth: 150; text: model.modified; color: root.theme.textSub; font.pixelSize: 11 }
                    Row {
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            text: {
                                let s = ""
                                for (let i = 0; i < 5; ++i) s += (i < model.rating ? "★" : "☆")
                                return s
                            }
                            color: root.theme.star
                            font.pixelSize: 11
                        }
                        Rectangle {
                            width: 10; height: 10; radius: 5
                            color: root.theme.labelColors[model.colorLabel]
                            border.width: model.colorLabel === 0 ? 1 : 0
                            border.color: root.theme.textSub
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }

                MouseArea {
                    id: mouseArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.photoClicked(index, mouse.modifiers)
                    onDoubleClicked: root.photoDoubleClicked(index)
                }
            }
        }
    }

    function formatBytes(bytes) {
        if (bytes < 1024) return bytes + " B"
        if (bytes < 1048576) return (bytes / 1024).toFixed(1) + " KB"
        if (bytes < 1073741824) return (bytes / 1048576).toFixed(1) + " MB"
        return (bytes / 1073741824).toFixed(2) + " GB"
    }
}
