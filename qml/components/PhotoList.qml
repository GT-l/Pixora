import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

Rectangle {
    id: root
    color: "transparent"
    property var theme: PixoraTheme {}
    signal photoClicked(int row, int modifiers)
    signal photoDoubleClicked(int row)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            spacing: 0
            Item { Layout.preferredWidth: 54 }
            Label { Layout.preferredWidth: 240; text: qsTr("文件名"); color: root.theme.textMuted; font.pixelSize: 10; font.bold: true; leftPadding: 6 }
            Label { Layout.preferredWidth: 70; text: qsTr("格式"); color: root.theme.textMuted; font.pixelSize: 10; font.bold: true }
            Label { Layout.preferredWidth: 92; text: qsTr("尺寸"); color: root.theme.textMuted; font.pixelSize: 10; font.bold: true }
            Label { Layout.preferredWidth: 84; text: qsTr("大小"); color: root.theme.textMuted; font.pixelSize: 10; font.bold: true }
            Label { Layout.preferredWidth: 138; text: qsTr("修改时间"); color: root.theme.textMuted; font.pixelSize: 10; font.bold: true }
            Label { Layout.preferredWidth: 66; text: qsTr("审阅"); color: root.theme.textMuted; font.pixelSize: 10; font.bold: true }
            Label { Layout.fillWidth: true; text: qsTr("星级 / 标签"); color: root.theme.textMuted; font.pixelSize: 10; font.bold: true }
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
            spacing: 1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Item {
                id: rowItem
                // 星级快照：Repeater 的 model:5 会遮蔽外层 model.rating，必须先取到 delegate 作用域
                property int rowRating: model.rating || 0
                width: list.width
                height: 48
                property string photoId: model.photoId

                function requestCellImage() {
                    if (photoId) App.requestThumbnail(photoId, 96)
                }
                // 同一委托只安排一次请求，不合并其他照片的请求。
                onPhotoIdChanged: Qt.callLater(requestCellImage)
                Component.onCompleted: Qt.callLater(requestCellImage)

                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: 2
                    anchors.rightMargin: 2
                    radius: root.theme.radiusSm
                    color: {
                        if (model.selected) return root.theme.accentSoft
                        if (rowMouse.containsMouse) return root.theme.surfaceLight
                        return index % 2 === 0 ? "transparent" : "#12151D"
                    }
                    border.width: model.selected ? 1 : 0
                    border.color: root.theme.accent
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 10
                    spacing: 0

                    Rectangle {
                        Layout.preferredWidth: 38
                        Layout.preferredHeight: 38
                        radius: 6
                        color: root.theme.bgDeep
                        clip: true
                        Image {
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            cache: true
                            sourceSize.width: 96
                            sourceSize.height: 96
                            source: {
                                const version = App.thumbnailVersion
                                if (version >= 0) {
                                    const cached = App.thumbnailUrl(rowItem.photoId)
                                    if (cached !== "") return cached
                                }
                                // v1.4.9：绝不直读原文件（绕过 qlmanage 兜底会导致
                                // 非常规 JPEG/PNG 误报无法解析）。留空等 requestThumbnail。
                                return ""
                            }
                        }
                    }

                    Label {
                        Layout.preferredWidth: 240
                        Layout.leftMargin: 12
                        text: model.fileName
                        color: root.theme.text
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }
                    Label {
                        Layout.preferredWidth: 70
                        text: model.format
                        color: {
                            const f = String(model.format || "").toUpperCase()
                            const raws = ["DNG","CR2","CR3","NEF","ARW","RAF","ORF","RW2","CRW","NRW","PEF","SRW"]
                            return raws.indexOf(f) >= 0 ? root.theme.accent : root.theme.textSub
                        }
                        font.pixelSize: 11
                        font.bold: {
                            const f = String(model.format || "").toUpperCase()
                            const raws = ["DNG","CR2","CR3","NEF","ARW","RAF","ORF","RW2","CRW","NRW","PEF","SRW"]
                            return raws.indexOf(f) >= 0
                        }
                    }
                    Label { Layout.preferredWidth: 92; text: model.width + " × " + model.height; color: root.theme.textSub; font.pixelSize: 11 }
                    Label { Layout.preferredWidth: 84; text: formatBytes(model.fileSize); color: root.theme.textSub; font.pixelSize: 11 }
                    Label { Layout.preferredWidth: 138; text: model.modified; color: root.theme.textSub; font.pixelSize: 11 }

                    Item {
                        Layout.preferredWidth: 66
                        Rectangle {
                            anchors.centerIn: parent
                            width: 52; height: 20; radius: 10
                            color: model.reviewState === 1 ? "#173A31"
                                 : model.reviewState === 2 ? "#3A1C22" : root.theme.surfaceLight
                            Text {
                                anchors.centerIn: parent
                                text: model.reviewState === 1 ? qsTr("已保留")
                                    : model.reviewState === 2 ? qsTr("已剔除") : qsTr("待审阅")
                                color: model.reviewState === 1 ? root.theme.success
                                     : model.reviewState === 2 ? root.theme.danger : root.theme.textMuted
                                font.pixelSize: 9
                            }
                        }
                    }

                    Row {
                        Layout.fillWidth: true
                        spacing: 8
                        Row {
                            spacing: 1
                            anchors.verticalCenter: parent.verticalCenter
                            Repeater {
                                model: 5
                                PixoraIcon {
                                    // rowRating 为外层 delegate 快照；model 在此被 Repeater 整数模型遮蔽
                                    name: index < rowItem.rowRating ? "star-filled" : "star-outline"
                                    size: 11
                                }
                            }
                        }
                        Rectangle {
                            width: 10; height: 10; radius: 5
                            visible: model.colorLabel !== 0
                            color: root.theme.labelColors[model.colorLabel]
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }

                MouseArea {
                    id: rowMouse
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
