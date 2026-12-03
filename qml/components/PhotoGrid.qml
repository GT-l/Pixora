import QtQuick 6.2
import QtQuick.Controls 6.2

Rectangle {
    id: root
    color: theme.bg
    property var theme: PixoraTheme {}
    property int cellSize: 160
    signal photoClicked(int row, int modifiers)
    signal photoDoubleClicked(int row)

    GridView {
        id: grid
        anchors.fill: parent
        anchors.margins: 12
        clip: true
        model: App.filtered
        cellWidth: root.cellSize + 12
        cellHeight: root.cellSize + 34
        cacheBuffer: 400
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            width: 10
        }

        delegate: Item {
            width: grid.cellWidth
            height: grid.cellHeight

            Rectangle {
                anchors.fill: parent
                anchors.margins: 4
                radius: root.theme.radius
                color: model.selected ? root.theme.accent : root.theme.surface
                border.width: model.selected ? 2 : 0
                border.color: root.theme.accentHover
            }

            Rectangle {
                id: thumbBg
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.topMargin: 6
                anchors.leftMargin: 8
                width: root.cellSize
                height: root.cellSize
                radius: 5
                color: "#101115"
                clip: true

                Image {
                    id: thumb
                    anchors.fill: parent
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: true
                    source: {
                        const cached = App.thumbnailUrl(model.photoId)
                        return cached !== "" ? cached : App.imageUrl(model.path)
                    }
                    Component.onCompleted: {
                        if (App.thumbnailUrl(model.photoId) === "")
                            App.requestThumbnail(model.photoId, 320)
                    }
                    onStatusChanged: {
                        if (status === Image.Error) {
                            errorText.visible = true
                        }
                    }
                }
                Text {
                    id: errorText
                    anchors.centerIn: parent
                    visible: false
                    text: qsTr("无法解码")
                    color: root.theme.textSub
                    font.pixelSize: 11
                }

                // 颜色标签（左上角）
                Rectangle {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.margins: 6
                    width: 12
                    height: 12
                    radius: 6
                    color: root.theme.labelColors[model.colorLabel]
                    border.width: model.colorLabel === 0 ? 1 : 0
                    border.color: root.theme.textSub
                }

                // 审阅状态角标（右上角）
                Rectangle {
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 6
                    width: 18
                    height: 18
                    radius: 9
                    visible: model.reviewState !== 0
                    color: model.reviewState === 1 ? root.theme.success : root.theme.danger
                    Text {
                        anchors.centerIn: parent
                        text: model.reviewState === 1 ? "✓" : "×"
                        color: "#FFFFFF"
                        font.pixelSize: 12
                        font.bold: true
                    }
                }
            }

            Label {
                anchors.top: thumbBg.bottom
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.right: parent.right
                anchors.rightMargin: 8
                height: 18
                text: model.fileName
                color: root.theme.text
                font.pixelSize: 11
                elide: Text.ElideMiddle
                horizontalAlignment: Text.AlignHCenter
            }
            Row {
                anchors.top: thumbBg.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.topMargin: 18
                spacing: 1
                Repeater {
                    model: 5
                    Text {
                        text: index < outerRating ? "★" : "☆"
                        color: root.theme.star
                        font.pixelSize: 10
                    }
                }
                property int outerRating: model.rating
            }

            MouseArea {
                anchors.fill: parent
                onClicked: root.photoClicked(index, mouse.modifiers)
                onDoubleClicked: root.photoDoubleClicked(index)
            }
        }
    }

}
