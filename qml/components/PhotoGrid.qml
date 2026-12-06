import QtQuick 6.2
import QtQuick.Controls 6.2

Rectangle {
    id: root
    color: "transparent"
    property var theme: PixoraTheme {}
    property int cellSize: 168
    signal photoClicked(int row, int modifiers)
    signal photoDoubleClicked(int row)

    function isRaw(format) {
        const f = String(format || "").toUpperCase()
        return ["DNG","CR2","CR3","NEF","ARW","RAF","ORF","RW2","CRW","NRW","PEF","SRW"].indexOf(f) >= 0
    }
    function hasCompanion(fmt) { return String(fmt || "") !== "" }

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
            // 星级快照：Repeater 的 model:5 会遮蔽外层 model.rating，必须先取到 delegate 作用域
            property int cardRating: model.rating || 0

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
                            // v1.4.9：绝不直读原文件。file:// 直读会绕过 ImageDecodeTask 的
                            // qlmanage 兜底，14/16 位 JPEG、非常规色彩空间的 PNG/JPEG 必然失败
                            // 并误报「无法解析」。留空等待 requestThumbnail 解码完成（L43-44
                            // 已触发），imageReady → thumbnailVersion++ 会自动重取。
                            return ""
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
                        text: qsTr("无法解析")
                        color: root.theme.textMuted
                        font.pixelSize: 11
                    }

                    // RAW 缩略图尚未生成：明确告知「在生成」，而不是空白或报错
                    Text {
                        anchors.centerIn: parent
                        visible: thumb.source === "" && root.isRaw(model.format)
                        text: qsTr("RAW 预览生成中…")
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
                        visible: model.colorLabel !== 0
                        color: root.theme.labelColors[model.colorLabel]
                    }

                    // RAW 角标（右上角）
                    Rectangle {
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 8
                        width: 36
                        height: 16
                        radius: 4
                        visible: root.isRaw(model.format)
                        color: root.theme.accent
                        opacity: 0.92
                        Text {
                            anchors.centerIn: parent
                            text: "RAW"
                            color: "#FFFFFF"
                            font.pixelSize: 9
                            font.bold: true
                            font.letterSpacing: 0.8
                        }
                    }

                    // 审阅状态（左上角，与颜色标签并排）
                    Rectangle {
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.leftMargin: 24
                        anchors.margins: 4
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
                    text: root.hasCompanion(model.companionFormat)
                          ? model.fileName + "  +" + model.companionFormat
                          : model.fileName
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
                            // 用 cell.cardRating（外层 delegate 快照），不能写 model.rating：
                            // 此处 model 已被 Repeater 的整数模型遮蔽，rating 恒为 undefined。
                            name: index < cell.cardRating ? "star-filled" : "star-outline"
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
