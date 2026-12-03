import QtQuick 6.2
import QtQuick.Controls 6.2

Rectangle {
    id: root
    color: "transparent"
    property var theme: PixoraTheme {}
    property int cellSize: 168
    signal photoClicked(int row, int modifiers)
    signal photoDoubleClicked(int row)

    GridView {
        id: grid
        anchors.fill: parent
        anchors.margins: 18
        clip: true
        model: App.filtered
        cellWidth: root.cellSize + 20
        cellHeight: root.cellSize + 62
        cacheBuffer: 600
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            width: 10
        }

        delegate: Item {
            id: cell
            width: grid.cellWidth
            height: grid.cellHeight

            property bool hovering: hoverArea.containsMouse
            property string photoId: model.photoId

            onPhotoIdChanged: if (photoId !== "") Qt.callLater(App.requestThumbnail, photoId, 420)
            Component.onCompleted: if (photoId !== "") Qt.callLater(App.requestThumbnail, photoId, 420)

            Rectangle {
                id: card
                anchors.fill: parent
                anchors.margins: 5
                radius: root.theme.radiusLg
                color: cell.hovering ? root.theme.cardHover : root.theme.card
                border.width: model.selected ? 2 : 1
                border.color: model.selected ? root.theme.accent : root.theme.border
                scale: cell.hovering ? 1.012 : 1.0

                Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: 120 } }

                Rectangle {
                    id: thumbBg
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.topMargin: 9
                    anchors.leftMargin: 9
                    width: root.cellSize
                    height: root.cellSize
                    radius: root.theme.radius
                    color: root.theme.bgDeep
                    clip: true

                    Image {
                        id: thumb
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        cache: true
                        sourceSize.width: root.cellSize * 2
                        sourceSize.height: root.cellSize * 2
                        source: {
                            // 依赖缩略图版本号：异步生成完成后自动切换为缓存缩略图
                            const version = App.thumbnailVersion
                            if (version >= 0) {
                                const cached = App.thumbnailUrl(cell.photoId)
                                if (cached !== "") return cached
                            }
                            return App.imageUrl(model.path)
                        }
                        onStatusChanged: errorText.visible = (status === Image.Error)
                    }

                    Rectangle {
                        anchors.fill: parent
                        visible: thumb.status === Image.Loading
                        color: root.theme.surfaceLight
                        Text {
                            anchors.centerIn: parent
                            text: qsTr("载入中")
                            color: root.theme.textMuted
                            font.pixelSize: 11
                        }
                    }

                    Text {
                        id: errorText
                        anchors.centerIn: parent
                        visible: false
                        text: qsTr("无法解码")
                        color: root.theme.textMuted
                        font.pixelSize: 11
                    }

                    // 颜色标签
                    Rectangle {
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.margins: 8
                        width: 12
                        height: 12
                        radius: 6
                        color: root.theme.labelColors[model.colorLabel]
                        border.width: model.colorLabel === 0 ? 1 : 0
                        border.color: root.theme.textMuted
                    }

                    // 审阅状态
                    Rectangle {
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 8
                        width: 20
                        height: 20
                        radius: 10
                        visible: model.reviewState !== 0
                        color: model.reviewState === 1 ? root.theme.success : root.theme.danger
                        PixoraIcon {
                            anchors.centerIn: parent
                            name: model.reviewState === 1 ? "check-white" : "close-white"
                            size: 12
                        }
                    }

                    // 选中标记
                    Rectangle {
                        anchors.bottom: parent.bottom
                        anchors.right: parent.right
                        anchors.margins: 8
                        width: 20
                        height: 20
                        radius: 10
                        visible: model.selected
                        color: root.theme.accent
                        PixoraIcon {
                            anchors.centerIn: parent
                            name: "check-white"
                            size: 11
                        }
                    }
                }

                Label {
                    anchors.top: thumbBg.bottom
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.topMargin: 8
                    text: model.fileName
                    color: root.theme.text
                    font.pixelSize: 11
                    elide: Text.ElideMiddle
                    horizontalAlignment: Text.AlignHCenter
                }

                Row {
                    anchors.top: thumbBg.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.topMargin: 28
                    spacing: 1
                    Repeater {
                        model: 5
                        PixoraIcon {
                            name: index < model.rating ? "star-filled" : "star-outline"
                            size: 10
                        }
                    }
                }
            }

            MouseArea {
                id: hoverArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: root.photoClicked(index, mouse.modifiers)
                onDoubleClicked: root.photoDoubleClicked(index)
            }
        }
    }
}
