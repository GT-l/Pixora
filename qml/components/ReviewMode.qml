import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// Bridge 风格审阅模式 v2：中心槽位读原图保证画质，淡入过渡 + 平滑位移动画。
// 架构固定 5 槽位（-2,-1,0,1,2），切换只改数据不重建，QML 开销可控。
Rectangle {
    id: root
    color: "#08090D"
    property var theme: PixoraTheme {}
    property bool showHints: true
    signal exited()

    gradient: Gradient {
        orientation: Gradient.Vertical
        GradientStop { position: 0.0; color: "#0B0D14" }
        GradientStop { position: 0.5; color: "#08090D" }
        GradientStop { position: 1.0; color: "#05060A" }
    }

    function photoAtSlot(slot) {
        const idx = App.review.currentIndex + slot
        if (idx < 0 || idx >= App.review.total) return null
        return App.review.photoAt(idx)
    }

    function slotX(slot) {
        const base = Math.min(width * 0.28, 400)
        if (slot === 0) return width / 2
        if (slot === -1) return width / 2 - base
        if (slot === 1) return width / 2 + base
        if (slot === -2) return width / 2 - base * 1.82
        return width / 2 + base * 1.82
    }

    function slotScale(slot) {
        const a = Math.abs(slot)
        return a === 0 ? 1.0 : (a === 1 ? 0.62 : 0.38)
    }

    function slotOpacity(slot) {
        const a = Math.abs(slot)
        return a === 0 ? 1.0 : (a === 1 ? 0.60 : 0.28)
    }

    // ===== 环绕式照片槽位 =====
    Repeater {
        id: carousel
        model: [-2, -1, 0, 1, 2]
        delegate: Item {
            id: slotItem
            property int slot: modelData

            // 关键：显式依赖 App.review.currentIndex 触发 photoAtSlot 重求值
            property var photoData: {
                const _idx = App.review.currentIndex   // 强制绑定依赖
                return root.photoAtSlot(slot)
            }
            property real targetX: root.slotX(slot)
            property real targetScale: root.slotScale(slot)
            property real targetOpacity: root.slotOpacity(slot)

            x: targetX
            y: root.height / 2 + 8
            scale: targetScale
            opacity: photoData && photoData.photoId ? targetOpacity : 0
            z: 10 - Math.abs(slot)

            Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: 180 } }

            // ===== 照片卡 =====
            Rectangle {
                id: photoCard
                anchors.centerIn: parent
                width: Math.min(root.width * 0.46, 760)
                height: Math.min(root.height * 0.72, 620)
                radius: 14
                color: "#0E1118"
                border.width: slot === 0 ? 1 : 0
                border.color: slot === 0 ? "#2A3244" : "transparent"

                // 外围光晕（仅中心槽位）
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -8
                    radius: 18
                    color: "transparent"
                    border.width: 1
                    border.color: slot === 0 ? "#22FFFFFF" : "transparent"
                }

                // ===== 图片层（低清先行 + 双图层淡入淡出）=====
                CrossfadeImage {
                    id: slotImage
                    anchors.fill: parent
                    anchors.margins: 10
                    duration: slot === 0 ? 280 : 220
                    // 中心槽位：先显示目标照片的低清缩略图，再淡入原图；
                    // 切换时立即清掉上一张原图，不残留旧画面。
                    clearOnSwitch: slot === 0
                    lowResSource: {
                        if (!photoData || !photoData.photoId) return ""
                        const version = App.thumbnailVersion
                        return App.thumbnailUrl(photoData.photoId)
                    }
                    // 中心槽位：走预览 provider（EXIF 方向矫正 + 限幅解码 + 缓存）。
                    // 侧面槽位：缩略图省内存。
                    source: {
                        if (!photoData || !photoData.photoId) return ""
                        if (slot === 0) {
                            const version = App.thumbnailVersion
                            return App.previewUrl(photoData.photoId)
                        } else {
                            const version = App.thumbnailVersion
                            const cached = App.thumbnailUrl(photoData.photoId)
                            return cached !== "" ? cached : App.imageUrl(photoData.path)
                        }
                    }
                }

                // Loading 占位：等原图加载时显示骨架/进度
                Rectangle {
                    id: loadingOverlay
                    anchors.fill: parent
                    anchors.margins: 10
                    color: "#0A0D16"
                    visible: slotImage.busy && !!(photoData && photoData.photoId)

                    BusyIndicator {
                        anchors.centerIn: parent
                        width: 44; height: 44
                        running: true
                    }
                }

                Text {
                    id: decodeError
                    anchors.centerIn: parent
                    visible: slotImage.failed
                    text: qsTr("照片解码失败")
                    color: root.theme.textSub
                    font.pixelSize: 14
                }

                // 右键标星（仅中央槽位）
                MouseArea {
                    anchors.fill: parent
                    enabled: slot === 0
                    acceptedButtons: Qt.RightButton
                    onPressed: function(mouse) {
                        if (mouse.button !== Qt.RightButton) return
                        const p = photoCard.mapToItem(root, mouse.x, mouse.y)
                        ratingPopup.showAt(p.x, p.y)
                    }
                }

                // ===== 角标：审阅结果 =====
                Rectangle {
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 14
                    width: 32
                    height: 32
                    radius: 16
                    visible: !!(photoData && (photoData.state === 1 || photoData.state === 2))
                    color: photoData && photoData.state === 1 ? root.theme.success : root.theme.danger
                    opacity: slot === 0 ? 1.0 : 0.7
                    PixoraIcon {
                        anchors.centerIn: parent
                        name: photoData && photoData.state === 1 ? "check-white" : "close-white"
                        size: 15
                    }
                }

                // ===== 角标：序号（仅中心槽位）=====
                Rectangle {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.margins: 14
                    height: 22
                    width: indexLabel.implicitWidth + 16
                    radius: 11
                    color: "#99000000"
                    visible: slot === 0 && root.photoDataValid(photoData)
                    Text {
                        id: indexLabel
                        anchors.centerIn: parent
                        text: qsTr("%1 / %2").arg(App.review.currentIndex + 1).arg(App.review.total)
                        color: root.theme.textSub
                        font.pixelSize: 10
                    }
                }

                // ===== 文件名（底部，仅中心槽位）=====
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 32
                    color: "#00000088"
                    visible: slot === 0 && root.photoDataValid(photoData)
                    Text {
                        anchors.centerIn: parent
                        text: photoData ? photoData.fileName : ""
                        color: root.theme.textSub
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                    }
                }
            }

            // ===== 预加载策略 =====
            Component.onCompleted: { preloadForSlot() }
            onPhotoDataChanged: { preloadForSlot() }

            function preloadForSlot() {
                if (!photoData || !photoData.photoId) return
                if (slot === 0) {
                    // 中心槽位：预热预览解码（requestPreview 解码完整分辨率）
                    Qt.callLater(App.requestPreview, photoData.photoId)
                    // 同时把当前图也写入缩略图缓存，后续侧面引用时直接命中
                    Qt.callLater(App.requestThumbnail, photoData.photoId, 1600)
                } else {
                    // 侧面槽位：更大缩略图（比之前 480 清晰）
                    Qt.callLater(App.requestThumbnail, photoData.photoId, slot === 1 || slot === -1 ? 800 : 560)
                }
            }
        }
    }

    function photoDataValid(p) { return p && p.photoId ? true : false }

    // ===== 左右切换按钮 =====
    Button {
        anchors.left: parent.left
        anchors.leftMargin: 26
        anchors.verticalCenter: parent.verticalCenter
        width: 46
        height: 46
        visible: App.review.currentIndex > 0
        onClicked: App.reviewPrevious()
        background: Rectangle {
            radius: 23
            color: parent.hovered ? "#33FFFFFF" : "#1AFFFFFF"
            border.width: 1
            border.color: "#33FFFFFF"
        }
        contentItem: PixoraIcon { name: "chevron-left-white"; size: 18 }
    }
    Button {
        anchors.right: parent.right
        anchors.rightMargin: 26
        anchors.verticalCenter: parent.verticalCenter
        width: 46
        height: 46
        // 到最后一张也不再禁用：按设置循环或进入下一个文件夹
        visible: App.review.total > 1
        onClicked: App.reviewNext()
        background: Rectangle {
            radius: 23
            color: parent.hovered ? "#33FFFFFF" : "#1AFFFFFF"
            border.width: 1
            border.color: "#33FFFFFF"
        }
        contentItem: PixoraIcon { name: "chevron-right-white"; size: 18 }
    }

    // ===== 顶部信息栏 =====
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 60
        color: "#0C0E14"
        opacity: 0.96

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#1F2533"
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 22
            anchors.rightMargin: 22
            spacing: 14

            Image {
                source: "qrc:/images/AppIcon.png"
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                fillMode: Image.PreserveAspectFit
            }
            Label {
                text: qsTr("审阅模式")
                color: root.theme.text
                font.pixelSize: 14
                font.bold: true
            }
            Rectangle { width: 1; height: 20; color: "#2A3142" }

            Label {
                Layout.fillWidth: true
                text: App.review.currentPhoto && App.review.currentPhoto.fileName
                      ? App.review.currentPhoto.fileName : ""
                color: root.theme.textSub
                font.pixelSize: 11
                elide: Text.ElideMiddle
            }

            Label { text: qsTr("保留 %1").arg(App.review.keptCount); color: root.theme.success; font.pixelSize: 11 }
            Label { text: qsTr("剔除 %1").arg(App.review.rejectedCount); color: root.theme.danger; font.pixelSize: 11 }
            Label { text: qsTr("待审 %1").arg(App.review.pendingCount); color: root.theme.textSub; font.pixelSize: 11 }

            Button {
                text: qsTr("退出")
                Layout.preferredHeight: 28
                onClicked: { App.review.exit(); root.exited() }
                background: Rectangle {
                    radius: 8
                    color: parent.hovered ? "#2A3142" : "#1A1F2B"
                    border.width: 1
                    border.color: "#2A3142"
                }
                contentItem: Text {
                    text: parent.text
                    color: root.theme.textSub
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 10
                    rightPadding: 10
                }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width * (App.review.total > 0 ? (App.review.currentIndex + 1) / App.review.total : 0)
            height: 2
            color: root.theme.accent
            Behavior on width { NumberAnimation { duration: 200 } }
        }
    }

    // ===== 底部快捷键提示 =====
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: 52
        color: "#0C0E14"
        opacity: 0.96
        visible: root.showHints

        Rectangle {
            anchors.top: parent.top
            width: parent.width
            height: 1
            color: "#1F2533"
        }

        RowLayout {
            anchors.centerIn: parent
            spacing: 16
            Repeater {
                model: [
                    ["←", qsTr("上一张")],
                    ["→", qsTr("下一张")],
                    ["↑", qsTr("剔除")],
                    ["↓", qsTr("保留")],
                    ["Enter", qsTr("确认")],
                    ["Esc", qsTr("退出")],
                    ["H", qsTr("隐藏")]
                ]
                Row {
                    spacing: 6
                    Rectangle {
                        width: modelData[0].length > 2 ? 44 : 26
                        height: 24
                        radius: 6
                        color: "#1A1F2B"
                        border.width: 1
                        border.color: "#2A3142"
                        Text {
                            anchors.centerIn: parent
                            text: modelData[0]
                            color: root.theme.text
                            font.pixelSize: 10
                        }
                    }
                    Text {
                        text: modelData[1]
                        color: root.theme.textMuted
                        font.pixelSize: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }
        }
    }

    // ===== 右键标星菜单 =====
    Popup {
        id: ratingPopup
        padding: 6
        modal: false
        function showAt(px, py) {
            ratingPopup.x = Math.max(8, Math.min(px, root.width - width - 8))
            ratingPopup.y = Math.max(8, Math.min(py, root.height - height - 8))
            open()
        }
        background: Rectangle {
            implicitWidth: 176
            color: "#1B2029"
            radius: 10
            border.width: 1
            border.color: "#333C50"
        }
        contentItem: Column {
            spacing: 2
            Repeater {
                model: [
                    { label: qsTr("★★★★★   5 星"), value: 5 },
                    { label: qsTr("★★★★   4 星"), value: 4 },
                    { label: qsTr("★★★   3 星"), value: 3 },
                    { label: qsTr("★★   2 星"), value: 2 },
                    { label: qsTr("★   1 星"), value: 1 },
                    { label: qsTr("清除星级"), value: 0 }
                ]
                delegate: Rectangle {
                    width: 164
                    height: 30
                    radius: 6
                    color: itemHover.containsMouse ? "#2A3346" : "transparent"
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        text: modelData.label
                        color: modelData.value === 0 ? root.theme.textSub : root.theme.star
                        font.pixelSize: 12
                    }
                    MouseArea {
                        id: itemHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            const current = App.review.currentPhoto
                            if (current && current.photoId) {
                                const row = App.photos.rowForId(current.photoId)
                                if (row >= 0) App.photos.setRatingForRow(row, modelData.value)
                            }
                            ratingPopup.close()
                        }
                    }
                }
            }
        }
    }

    // ===== 键盘交互 =====
    focus: visible
    onVisibleChanged: if (visible) forceActiveFocus()
    Component.onCompleted: if (visible) forceActiveFocus()

    Keys.onPressed: function(event) {
        switch (event.key) {
        case Qt.Key_Left:
            App.reviewPrevious()
            event.accepted = true
            break
        case Qt.Key_Right:
            App.reviewNext()
            event.accepted = true
            break
        case Qt.Key_Up:
            App.review.reject()   // 剔除只改状态，不删文件
            event.accepted = true
            break
        case Qt.Key_Down:
            App.reviewKeep()      // 保留并前进；末尾按设置循环 / 切换文件夹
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
            if (event.key >= Qt.Key_1 && event.key <= Qt.Key_5) {
                const current = App.review.currentPhoto
                if (current && current.photoId) {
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
}
