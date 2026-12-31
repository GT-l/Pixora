import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2
import QtQuick.Effects

// Bridge 风格审阅模式 v3：
// - 全屏虚化背景：当前照片低清缩略图放大模糊铺满（音乐 App 式沉浸感）
// - 中心槽位：纯净照片，无边框无底框；侧面照片做 Y 轴 3D 旋转，整体如立体前后旋转的圆
// - 中心槽位读原图保证画质，低清先行淡入；切换只改数据不重建，QML 开销可控
// - 星标/剔除状态即时显示在照片上
Rectangle {
    id: root
    color: "#08090D"
    property var theme: PixoraTheme {}
    // v1.5.1：根据用户持久化的「不再提醒」决定初始显示
    property bool showHints: !App.reviewHintsDismissed
    // v1.5.3：标记方式由设置页多选决定；默认保留右键 + 数字键盘。
    readonly property bool markByRightClick: App.reviewMarkMethods.indexOf("rightClick") >= 0
    readonly property bool markByNumberPad: App.reviewMarkMethods.indexOf("numberPad") >= 0
    readonly property bool markByBottomBar: App.reviewMarkMethods.indexOf("bottomBar") >= 0
    signal exited()

    // ===== B3 快速连按防跳格 =====
    // 400ms 内连续导航视为快速连按：x/scale 动画降到 90ms、侧面槽位 3D 角度直出，
    // 慢速单张浏览保持 260ms 全动画。cursorChanged 复位由 fastNavReset 兜底。
    property bool fastNav: false
    property real lastNavAt: 0
    function noteNavigation() {
        const now = Date.now()
        fastNav = (now - lastNavAt) < 400
        lastNavAt = now
        fastNavReset.restart()
    }
    Connections {
        target: App.review
        function onCursorChanged() { root.noteNavigation() }
    }
    Timer { id: fastNavReset; interval: 450; onTriggered: root.fastNav = false }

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
        const base = Math.min(width * 0.26, 380)
        if (slot === 0) return width / 2
        if (slot === -1) return width / 2 - base
        if (slot === 1) return width / 2 + base
        if (slot === -2) return width / 2 - base * 1.80
        return width / 2 + base * 1.80
    }

    function slotScale(slot) {
        const a = Math.abs(slot)
        return a === 0 ? 1.0 : (a === 1 ? 0.66 : 0.42)
    }

    function slotOpacity(slot) {
        const a = Math.abs(slot)
        return a === 0 ? 1.0 : (a === 1 ? 0.72 : 0.40)
    }

    function slotAngle(slot) {
        // 3D 透视：左侧照片右缘朝向中心，右侧照片左缘朝向中心（cover-flow）
        if (slot === 0) return 0
        const a = Math.abs(slot)
        const deg = a === 1 ? 26 : 38
        return slot < 0 ? deg : -deg
    }

    // ===== 全屏虚化背景 =====
    Image {
        id: backdropSource
        anchors.fill: parent
        // 拉大裁切：只留氛围不留细节
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: true
        smooth: true
        visible: false
        source: {
            const version = App.thumbnailVersion
            const _idx = App.review.currentIndex
            const p = root.photoAtSlot(0)
            return p && p.photoId ? App.thumbnailUrl(p.photoId) : ""
        }
        sourceSize.width: 640
    }
    MultiEffect {
        anchors.fill: parent
        source: backdropSource
        blurEnabled: true
        blur: 1.0
        blurMax: 96
        brightness: -0.55
        saturation: -0.45
        autoPaddingEnabled: false
    }
    // 暗角：上下渐变压暗，突出中心照片
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#66060A12" }
            GradientStop { position: 0.45; color: "#11060A12" }
            GradientStop { position: 1.0; color: "#9905060A" }
        }
    }

    // ===== 环绕式照片槽位 =====
    Repeater {
        id: carousel
        model: [-2, -1, 0, 1, 2]
        delegate: Item {
            id: slotItem
            property int slot: modelData

            // 关键：NOTIFY 驱动的快照绑定（A1 根治）。
            // 中心槽位直接绑定 App.review.currentPhoto——它是 NOTIFY 属性，
            // 改星/改色/改状态后由 ReviewEngine 显式广播，不依赖函数快照的调用时机。
            property var photoData: {
                if (slot === 0) return App.review.currentPhoto
                // 侧面槽位仍走 photoAt 快照：显式依赖 currentIndex/ratingsVersion 触发重求值
                const _idx = App.review.currentIndex
                const _v = App.review.ratingsVersion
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

            // B3：快速连按时动画缩短到 90ms，避免动画队列堆积导致跳格残影
            Behavior on x { NumberAnimation { duration: root.fastNav ? 90 : 260; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: root.fastNav ? 90 : 260; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: 180 } }

            // ===== 照片（纯净：无边框、无底框；按原始宽高比自适应，杜绝黑边）=====
            Rectangle {
                id: photoCard
                anchors.centerIn: parent
                // 依照片实际宽高比计算卡片尺寸：宽度基准受限时高随宽走，高度超限时宽随高走
                readonly property real imgAspect:
                    (photoData && (photoData.width || 0) > 0 && (photoData.height || 0) > 0)
                    ? photoData.width / photoData.height : 1.5
                readonly property real baseW: Math.min(root.width * 0.46, 760)
                readonly property real baseH: baseW / imgAspect
                readonly property real maxH: root.height * 0.66
                width: baseH > maxH ? maxH * imgAspect : baseW
                height: Math.min(baseH, maxH)
                radius: 12
                color: "transparent"
                clip: true
                border.width: 0

                // 3D 旋转：侧面照片绕 Y 轴转向中心，营造「前后旋转的圆」
                transform: Rotation {
                    origin.x: photoCard.width / 2
                    origin.y: photoCard.height / 2
                    axis { x: 0; y: 1; z: 0 }
                    angle: root.slotAngle(slot)
                    // B5：快速连按时跳过角度动画直出，避免侧面槽位旋转拖尾
                    Behavior on angle { NumberAnimation { duration: root.fastNav ? 0 : 260; easing.type: Easing.OutCubic } }
                }

                // 侧面照片压暗，让视线聚焦中心
                Rectangle {
                    anchors.fill: parent
                    visible: slot !== 0
                    color: slot === 1 || slot === -1 ? "#54000000" : "#8A000000"
                    z: 100
                }

                // ===== 图片层（低清先行 + 双图层淡入淡出）=====
                CrossfadeImage {
                    id: slotImage
                    objectName: slot === 0 ? "reviewCenter" : ""
                    anchors.fill: parent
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
                            // v1.4.9：绝不直读原文件（绕过 qlmanage 兜底），留空等
                            // requestThumbnail（L306 已触发）+ version 通知重取。
                            return cached
                        }
                    }
                }

                // Loading 占位：仅在「无旧帧可显示 && 低清缩略图也未就绪」时才出骨架，
                // 旧画面在或低清先行时保持安静，杜绝切换瞬间的骨架闪烁（B2）
                Rectangle {
                    id: loadingOverlay
                    anchors.fill: parent
                    color: "#0A0D16"
                    visible: slotImage.busy && !slotImage.oldFrameVisible
                             && !slotImage.lowResReady && !!(photoData && photoData.photoId)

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
                    text: qsTr("无法解析此文件")
                    color: root.theme.textSub
                    font.pixelSize: 14
                }

                // 右键标星（仅中央槽位）
                MouseArea {
                    anchors.fill: parent
                    enabled: slot === 0 && root.markByRightClick
                    acceptedButtons: Qt.RightButton
                    onPressed: function(mouse) {
                        if (mouse.button !== Qt.RightButton) return
                        const p = photoCard.mapToItem(root, mouse.x, mouse.y)
                        ratingPopup.showAt(p.x, p.y)
                    }
                }

                // ===== 角标：审阅结果（保留/剔除）=====
                Rectangle {
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 14
                    width: 30
                    height: 30
                    radius: 15
                    visible: !!(photoData && (photoData.state === 1 || photoData.state === 2))
                    color: photoData && photoData.state === 1 ? root.theme.success : root.theme.danger
                    opacity: slot === 0 ? 1.0 : 0.7
                    PixoraIcon {
                        anchors.centerIn: parent
                        name: photoData && photoData.state === 1 ? "check-white" : "close-white"
                        size: 14
                    }
                }
            }

            // ===== 星级：图片正下方居中，按星级显示对应数量的星星 =====
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                // 卡片随槽位缩放：底部偏移按缩放后的实际视觉高度计算
                y: photoCard.height * slotScale(slot) / 2 + 14
                spacing: slot === 0 ? 6 : 4
                visible: !!(photoData && (photoData.rating || 0) > 0)
                opacity: slot === 0 ? 1.0 : 0.75
                Repeater {
                    model: photoData ? Math.max(0, Math.min(5, photoData.rating || 0)) : 0
                    PixoraIcon {
                        name: "star-filled"
                        size: slot === 0 ? 22 : (Math.abs(slot) === 1 ? 15 : 11)
                    }
                }
            }

            // ===== 预加载策略 =====
            Component.onCompleted: { preloadForSlot() }
            onPhotoDataChanged: { preloadForSlot() }

            property string preloadedId: ""   // D2：记录已预热的照片 id

            function preloadForSlot() {
                if (!photoData || !photoData.photoId) return
                // D2：星级/状态变化时 photoData 换了对象但 photoId 相同——跳过重解码，
                // 只预热当前显示所需资源一次，避免改星触发整张照片重新解码
                if (photoData.photoId === preloadedId) return
                preloadedId = photoData.photoId
                if (slot === 0) {
                    // 中心槽位：预热预览解码（requestPreview 解码完整分辨率）
                    Qt.callLater(App.requestPreview, photoData.photoId)
                    // 同时把当前图也写入缩略图缓存，后续侧面引用时直接命中
                    Qt.callLater(App.requestThumbnail, photoData.photoId, 800)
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
            color: parent.hovered ? theme.accentHover : theme.accent
            border.width: 1
            border.color: theme.accent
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
            color: parent.hovered ? theme.accentHover : theme.accent
            border.width: 1
            border.color: theme.accent
        }
        contentItem: PixoraIcon { name: "chevron-right-white"; size: 18 }
    }

    // ===== 顶部信息栏 =====
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 60
        // v1.5.1：原 #FF6B6B14 是完全不透明的黄绿 (107,107,20)，深色场景太抢眼
        // 改为极低透明度的深色，让信息条退居背景、照片成为唯一视觉焦点
        color: "#1408090D"

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#1C1C1F"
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
            Rectangle { width: 1; height: 20; color: "#26262A" }

            // 当前序号胶囊。
            // RowLayout 只认 Layout.preferredWidth；旧版只写 width（implicitWidth=0），
            // 布局按 0 宽排版 → 文字左右溢出胶囊、并直接压到后面的文件名上（v1.5.5 修复）。
            Rectangle {
                Layout.preferredWidth: positionLabel.implicitWidth + 18
                Layout.preferredHeight: 22
                Layout.maximumHeight: 22
                Layout.alignment: Qt.AlignVCenter
                radius: 11
                color: "#1C1C1F"
                border.width: 1
                border.color: "#26262A"
                Label {
                    id: positionLabel
                    anchors.centerIn: parent
                    text: App.review.total > 0
                          ? qsTr("%1 / %2").arg(App.review.currentIndex + 1).arg(App.review.total)
                          : ""
                    color: root.theme.textSub
                    font.pixelSize: 11
                }
            }

            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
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
                onClicked: { if (App.review.exit()) root.exited() }
                background: Rectangle {
                    radius: 8
                    color: parent.hovered ? "#26262A" : "#1C1C1F"
                    border.width: 1
                    border.color: "#26262A"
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
        // v1.5.1：同顶部，原完全不透明黄色太抢眼
        color: "#1408090D"
        visible: root.showHints

        Rectangle {
            anchors.top: parent.top
            width: parent.width
            height: 1
            color: "#1C1C1F"
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 22
            anchors.rightMargin: 14
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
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
                            color: "#1C1C1F"
                            border.width: 1
                            border.color: "#26262A"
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

            // v1.5.1：不再提醒按钮 —— 点了之后持久化，下次进入审阅默认隐藏
            Rectangle {
                height: 28
                radius: root.theme.radiusSm
                color: dismissMouse.containsMouse ? root.theme.surfaceHover : "transparent"
                RowLayout {
                    anchors.centerIn: parent
                    spacing: 4
                    Text {
                        text: qsTr("不再提醒")
                        color: root.theme.textMuted
                        font.pixelSize: 10
                    }
                }
                MouseArea {
                    id: dismissMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        root.showHints = false
                        App.setReviewHintsDismissed(true)
                    }
                }
                ToolTip.visible: dismissMouse.containsMouse
                ToolTip.text: qsTr("按 H 键可随时重新显示")
            }

            // 立即隐藏（点一下关掉，但不持久化）
            Rectangle {
                width: 28
                height: 28
                radius: root.theme.radiusSm
                color: hideMouse.containsMouse ? root.theme.surfaceHover : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "×"
                    color: root.theme.textMuted
                    font.pixelSize: 12
                }
                MouseArea {
                    id: hideMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.showHints = false
                }
                ToolTip.visible: hideMouse.containsMouse
                ToolTip.text: qsTr("隐藏快捷键提示（按 H 可恢复）")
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
                    color: itemHover.containsMouse ? "#26262A" : "transparent"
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
                        onClicked: {
                            // 审阅内改星：同步审阅徽标 + 主界面 + 数据库
                            App.reviewSetRating(modelData.value)
                            ratingPopup.close()
                        }
                    }
                }
            }
        }
    }

    // ===== 底部工作台（程序坞）=====
    // v1.5.3：设置里勾选「底部工具栏」才出现；与快捷键提示条上下错开，互不遮挡。
    ReviewMarkDock {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.showHints ? 64 : 14
        visible: root.markByBottomBar
        z: 30
        onRatingClicked: function(rating) { App.reviewSetRating(rating) }
        onColorClicked: function(color) {
            const current = App.review.currentPhoto ? (App.review.currentPhoto.colorLabel || 0) : 0
            App.reviewSetColor(current === color ? 0 : color)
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
            if (event.isAutoRepeat) { event.accepted = true; break }
            App.review.reject()   // 剔除只改状态，不删文件
            event.accepted = true
            break
        case Qt.Key_Down:
            if (event.isAutoRepeat) { event.accepted = true; break }
            App.reviewKeep()      // 保留并前进；末尾按设置循环 / 切换文件夹
            event.accepted = true
            break
        case Qt.Key_Return:
        case Qt.Key_Enter:
            App.confirmReview()
            event.accepted = true
            break
        case Qt.Key_Escape:
            if (App.review.exit()) root.exited()
            event.accepted = true
            break
        case Qt.Key_H:
            // v1.5.1：H 是临时切换，显示时清除 dismissed 让用户能再次看到；
            // 不持久化 dismiss（和右侧「不再提醒」按钮区分）
            root.showHints = !root.showHints
            if (root.showHints && App.reviewHintsDismissed)
                App.setReviewHintsDismissed(false)
            event.accepted = true
            break
        default:
            // 数字键盘标记由设置项控制；关闭后不再吞掉按键，其它快捷键照常工作。
            if (root.markByNumberPad && event.key >= Qt.Key_1 && event.key <= Qt.Key_5) {
                App.reviewSetRating(event.key - Qt.Key_0)
                event.accepted = true
            } else if (root.markByNumberPad && event.key === Qt.Key_0) {
                App.reviewSetRating(0)
                event.accepted = true
            } else if (root.markByNumberPad && event.text) {
                const key = event.text.toLowerCase()
                const colorMap = { r: 1, g: 2, b: 3, y: 4, p: 5, v: 6 }
                if (colorMap[key] !== undefined) {
                    App.reviewSetColor(colorMap[key])
                    event.accepted = true
                }
            }
        }
    }
}
