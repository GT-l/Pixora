import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// Adobe Bridge 风格环绕式审阅模式。
// 核心原则：当前照片最大、两侧逐渐缩小、深色背景、平滑空间位移动画、
// 只创建当前附近的有限视觉对象（5 个 slot），不一次性加载全部原图。
Rectangle {
    id: root
    color: "#0B0C0F"
    property var theme: PixoraTheme {}
    property bool showHints: true
    signal exited()

    function photoAtSlot(slot) {
        const idx = App.review.currentIndex + slot
        if (idx < 0 || idx >= App.review.total) return null
        return App.review.photoAt(idx)
    }

    function slotX(slot) {
        // 非线性间距：相邻近、远处远，形成环绕式透视
        const base = Math.min(width * 0.30, 420)
        if (slot === 0) return width / 2
        if (slot === -1) return width / 2 - base
        if (slot === 1) return width / 2 + base
        if (slot === -2) return width / 2 - base * 1.75
        return width / 2 + base * 1.75
    }

    function slotScale(slot) {
        const a = Math.abs(slot)
        return a === 0 ? 1.0 : (a === 1 ? 0.68 : 0.46)
    }

    function slotOpacity(slot) {
        const a = Math.abs(slot)
        return a === 0 ? 1.0 : (a === 1 ? 0.72 : 0.38)
    }

    // 环绕式照片槽位：固定 5 个可复用视图，切换时只改数据不重建
    Repeater {
        id: carousel
        model: [-2, -1, 0, 1, 2]
        delegate: Item {
            property int slot: modelData
            property var photoData: root.photoAtSlot(slot)
            property real targetX: root.slotX(slot)
            property real targetScale: root.slotScale(slot)
            property real targetOpacity: root.slotOpacity(slot)

            x: targetX
            y: root.height / 2
            scale: targetScale
            opacity: photoData && photoData.photoId ? targetOpacity : 0
            z: 10 - Math.abs(slot)

            Behavior on x {
                NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
            }
            Behavior on scale {
                NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                NumberAnimation { duration: 200 }
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(root.width * 0.46, 760)
                height: Math.min(root.height * 0.72, 620)
                color: "#111216"
                radius: 4

                Image {
                    id: slotImage
                    anchors.fill: parent
                    anchors.margins: 6
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: true
                    source: {
                        if (!photoData || !photoData.photoId) return ""
                        const cached = App.thumbnailUrl(photoData.photoId)
                        return cached !== "" ? cached : App.imageUrl(photoData.path)
                    }
                    onStatusChanged: {
                        if (status === Image.Error) decodeError.visible = true
                        else decodeError.visible = false
                    }
                }

                Text {
                    id: decodeError
                    anchors.centerIn: parent
                    visible: false
                    text: qsTr("照片解码失败")
                    color: root.theme.textSub
                    font.pixelSize: 14
                }

                // 当前照片的审阅结果角标
                Rectangle {
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 10
                    width: 30
                    height: 30
                    radius: 15
                    visible: photoData && photoData.state === 1 || photoData && photoData.state === 2
                    color: photoData && photoData.state === 1 ? root.theme.success : root.theme.danger
                    Text {
                        anchors.centerIn: parent
                        text: photoData && photoData.state === 1 ? "✓" : "×"
                        color: "white"
                        font.pixelSize: 18
                        font.bold: true
                    }
                }
            }

            // 只预加载当前附近的少量照片
            Component.onCompleted: {
                if (photoData && photoData.photoId)
                    App.requestThumbnail(photoData.photoId, slot === 0 ? 1024 : 480)
            }
            onPhotoDataChanged: {
                if (photoData && photoData.photoId)
                    App.requestThumbnail(photoData.photoId, slot === 0 ? 1024 : 480)
            }
        }
    }

    // 顶部信息栏
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 54
        color: "#121318"
        opacity: 0.94
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            Label {
                text: App.review.currentPhoto && App.review.currentPhoto.fileName
                      ? App.review.currentPhoto.fileName : ""
                color: root.theme.text
                font.pixelSize: 14
                font.bold: true
                Layout.fillWidth: true
                elide: Text.ElideMiddle
            }
            Label {
                text: qsTr("第 %1 / %2 张").arg(App.review.currentIndex + 1).arg(App.review.total)
                color: root.theme.textSub
                font.pixelSize: 12
            }
            Rectangle { width: 1; height: 20; color: root.theme.border }
            Label { text: qsTr("保留 %1").arg(App.review.keptCount); color: root.theme.success; font.pixelSize: 12 }
            Label { text: qsTr("剔除 %1").arg(App.review.rejectedCount); color: root.theme.danger; font.pixelSize: 12 }
            Label { text: qsTr("待审 %1").arg(App.review.pendingCount); color: root.theme.textSub; font.pixelSize: 12 }
        }
    }

    // 底部快捷键提示
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: 46
        color: "#121318"
        opacity: 0.94
        visible: root.showHints
        RowLayout {
            anchors.centerIn: parent
            spacing: 22
            Repeater {
                model: [
                    ["←", qsTr("上一张")],
                    ["→", qsTr("下一张")],
                    ["↑", qsTr("剔除")],
                    ["↓", qsTr("保留")],
                    ["Enter", qsTr("确认结果")],
                    ["Esc", qsTr("退出")]
                ]
                Row {
                    spacing: 6
                    Rectangle {
                        width: modelData[0].length > 2 ? 46 : 28
                        height: 24
                        radius: 4
                        color: root.theme.surfaceLight
                        border.width: 1
                        border.color: root.theme.border
                        Label {
                            anchors.centerIn: parent
                            text: modelData[0]
                            color: root.theme.text
                            font.pixelSize: 11
                        }
                    }
                    Label {
                        text: modelData[1]
                        color: root.theme.textSub
                        font.pixelSize: 11
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }
        }
    }

    // 键盘交互：审阅模式最重要的部分
    focus: true
    Keys.onPressed: function(event) {
        switch (event.key) {
        case Qt.Key_Left:
            App.review.previous()
            event.accepted = true
            break
        case Qt.Key_Right:
            App.review.next()
            event.accepted = true
            break
        case Qt.Key_Up:
            App.review.reject()   // 剔除只影响审阅队列，不删除原始文件
            event.accepted = true
            break
        case Qt.Key_Down:
            App.review.keep()     // 显式保留并前进
            event.accepted = true
            break
        case Qt.Key_Return:
        case Qt.Key_Enter:
            App.review.confirm()
            event.accepted = true
            break
        case Qt.Key_Escape:
            App.review.exit()
            root.exited()
            event.accepted = true
            break
        case Qt.Key_H:
            root.showHints = !root.showHints
            event.accepted = true
            break
        default:
            // 1~5 星级，0 取消评级（审阅结束后对保留照片生效）
            if (event.key >= Qt.Key_1 && event.key <= Qt.Key_5) {
                const current = App.review.currentPhoto
                if (current && current.photoId) {
                    // 通过 photos 模型按 id 定位行并设置星级
                    const row = App.photos.rowForId(current.photoId)
                    if (row >= 0) App.photos.setRatingForRow(row, event.key - Qt.Key_0)
                }
                event.accepted = true
            } else if (event.key === Qt.Key_0) {
                const current0 = App.review.currentPhoto
                if (current0 && current0.photoId) {
                    const row0 = App.photos.rowForId(current0.photoId)
                    if (row0 >= 0) App.photos.setRatingForRow(row0, 0)
                }
                event.accepted = true
            }
        }
    }

    Component.onCompleted: root.forceActiveFocus()
}
