import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// 右侧预览面板
// - 预览图来自 image provider：已按 EXIF 方向矫正、限幅解码、内存 + 磁盘缓存
// - 未就绪时先显示低清缩略图，原图淡入，不残留上一张
// - 支持右键标星、滚轮缩放（双击复位）
Rectangle {
    id: root
    color: theme.surface
    property var theme: PixoraTheme {}
    property var photo: ({})          // 外部绑定（window.currentPhoto），内部绝不回写，避免摧毁绑定
    property var _synced: null        // 模型数据变化后的最新快照

    readonly property bool hasPhoto: viewPhoto && viewPhoto.photoId !== undefined && viewPhoto.photoId !== ""
    readonly property var viewPhoto: _synced ? _synced : photo

    onPhotoChanged: {
        _synced = null
        if (!hasPhoto) return
        // 预览解码 + 相邻照片预取，切换时直接命中缓存
        App.requestPreview(viewPhoto.photoId)
        App.requestThumbnail(viewPhoto.photoId, 720)
    }

    // 模型数据变化（评级 / 颜色标签 / 审阅状态在别处被修改）时同步刷新当前照片快照
    Connections {
        target: App.photos
        function onDataChanged() { root.refreshFromModel() }
    }

    // A2：审阅模式内改星/改色（右键菜单 / 数字键）时 ReviewEngine.ratingsVersion 递增，
    // 强制走一次同步，覆盖「审阅模式改星、主界面预览面板实时跟随」的路径
    Connections {
        target: App.review
        function onRatingsVersionChanged() { root.refreshFromModel(true) }
    }

    function refreshFromModel(force) {
        if (!hasPhoto) return
        const row = App.photos.rowForId(viewPhoto.photoId)
        if (row < 0) {
            // 照片已不在库中（被删除/目录重扫）：清空快照回退到外部 photo 绑定。
            // 之前这里静默 return，会把过期快照永远钉在界面上（"永不刷新"死角）。
            if (_synced !== null)
                console.log("[PreviewPane] 当前照片不在库中，回退外部绑定:", viewPhoto.photoId)
            _synced = null
            return
        }
        const fresh = App.photos.photoAt(row)
        if (!force
                && (fresh.rating || 0) === (viewPhoto.rating || 0)
                && (fresh.colorLabel || 0) === (viewPhoto.colorLabel || 0)
                && (fresh.reviewState || 0) === (viewPhoto.reviewState || 0)) return
        _synced = fresh
    }

    readonly property int reviewStateValue: hasPhoto ? (viewPhoto.reviewState || 0) : 0
    readonly property string reviewStateText:
        reviewStateValue === 1 ? qsTr("已保留")
        : reviewStateValue === 2 ? qsTr("已剔除") : qsTr("待审核")
    readonly property color reviewStateColor:
        reviewStateValue === 1 ? theme.success
        : reviewStateValue === 2 ? theme.danger : theme.textSub

    // 预览地址：读取 thumbnailVersion 建立依赖，缓存就绪后自动重取
    function previewSource() {
        if (!hasPhoto) return ""
        const version = App.thumbnailVersion
        return App.previewUrl(viewPhoto.photoId)
    }

    function lowResSource() {
        if (!hasPhoto) return ""
        const version = App.thumbnailVersion
        return App.thumbnailUrl(viewPhoto.photoId)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 12

        // ===== 大图（无边框） =====
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 220
            color: theme.bgDeep
            radius: theme.radiusLg
            clip: true

            Item {
                id: viewport
                anchors.fill: parent
                property real zoom: 1.0

                // 低清缩略图：原图未就绪时立即显示
                Image {
                    id: lowRes
                    anchors.centerIn: parent
                    width: viewport.width * viewport.zoom
                    height: viewport.height * viewport.zoom
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: true
                    source: root.lowResSource()
                    // 大图就绪即隐藏；否则只要低清本身有效就顶上，避免预览解码期间空白
                    visible: root.hasPhoto && previewImage.status !== Image.Ready
                             && status === Image.Ready && source !== ""
                }

                // 预览大图（EXIF 方向已矫正）
                Image {
                    id: previewImage
                    anchors.centerIn: parent
                    width: viewport.width * viewport.zoom
                    height: viewport.height * viewport.zoom
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: true
                    source: root.previewSource()
                    opacity: status === Image.Ready ? 1.0 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                }

                Text {
                    id: errorLabel
                    anchors.centerIn: parent
                    // 仅当大图失败且低清兜底也不可用/失败时才报错，
                    // 避免「大图还没解码完」这一过渡态被误判为无法解析
                    visible: root.hasPhoto && previewImage.status === Image.Error
                             && lowRes.status !== Image.Ready
                    text: qsTr("无法解析此文件（可能已损坏或为非常规编码）")
                    color: root.theme.textSub
                    font.pixelSize: 12
                }

                Text {
                    visible: !root.hasPhoto
                    anchors.centerIn: parent
                    text: qsTr("选择一张照片")
                    color: root.theme.textMuted
                    font.pixelSize: 12
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onWheel: function(event) {
                        const factor = event.angleDelta.y > 0 ? 1.12 : 0.89
                        viewport.zoom = Math.max(1.0, Math.min(8.0, viewport.zoom * factor))
                    }
                    onDoubleClicked: viewport.zoom = 1.0
                    onPressed: function(mouse) {
                        if (mouse.button === Qt.RightButton && root.hasPhoto)
                            ratingPopup.openAt(mouse.x, mouse.y)
                    }
                }

                Label {
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    anchors.margins: 10
                    visible: viewport.zoom > 1.01
                    text: Math.round(viewport.zoom * 100) + "%"
                    color: root.theme.textMuted
                    font.pixelSize: 10
                }
            }
        }

        // ===== 信息与标记 =====
        ColumnLayout {
            Layout.fillWidth: true
            // 关键：不给 minimumHeight，窗口变矮时布局会把这一块挤成 0 高度，
            // 表现为「预览只剩 EXIF、文件信息整块消失」（v1.4.8 修复）
            Layout.minimumHeight: implicitHeight
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: root.hasPhoto ? (root.viewPhoto.fileName || "") : qsTr("未选择照片")
                color: root.theme.text
                font.pixelSize: 14
                font.bold: true
                elide: Text.ElideMiddle
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                // 审阅状态徽章：随审阅模式操作即时刷新
                Rectangle {
                    visible: root.hasPhoto
                    height: 20
                    width: stateBadgeText.implicitWidth + 18
                    radius: 10
                    color: root.reviewStateValue === 1 ? "#1F3D2E"
                         : root.reviewStateValue === 2 ? "#3D1F22" : "#1C212D"
                    border.width: 1
                    border.color: root.reviewStateColor
                    opacity: root.reviewStateValue === 0 ? 0.85 : 1.0
                    Label {
                        id: stateBadgeText
                        anchors.centerIn: parent
                        text: root.reviewStateText
                        color: root.reviewStateColor
                        font.pixelSize: 10
                        font.bold: true
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: root.hasPhoto
                    text: {
                        const p = root.viewPhoto
                        const parts = []
                        if ((p.width || 0) > 0 && (p.height || 0) > 0)
                            parts.push((p.width || 0) + " × " + (p.height || 0))
                        if (p.format) parts.push(p.format)
                        if ((p.fileSize || 0) > 0) parts.push(formatBytes(p.fileSize))
                        return parts.length > 0 ? parts.join(" · ") : qsTr("文件信息不可用")
                    }
                    color: root.theme.textSub
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                // 星级
                Row {
                    spacing: 2
                    Repeater {
                        model: 5
                        PixoraIcon {
                            name: root.hasPhoto && index < (root.viewPhoto.rating || 0)
                                  ? "star-filled" : "star-outline"
                            size: 18
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (!root.hasPhoto) return
                                    const row = root.viewPhoto.row
                                    App.photos.setRatingForRow(row, index + 1)
                                    root._synced = App.photos.photoAt(row)
                                }
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // 颜色标签
                Repeater {
                    model: 6
                    Rectangle {
                        width: 14; height: 14; radius: 7
                        color: root.theme.labelColors[index + 1]
                        border.width: root.hasPhoto && (root.viewPhoto.colorLabel || 0) === index + 1 ? 2 : 0
                        border.color: root.theme.text
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (!root.hasPhoto) return
                                const row = root.viewPhoto.row
                                const current = root.viewPhoto.colorLabel || 0
                                App.photos.setColorForRow(row, current === index + 1 ? 0 : index + 1)
                                root._synced = App.photos.photoAt(row)
                            }
                        }
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.theme.border }

        // ===== 详细信息 =====
        RowLayout {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            spacing: 6
            PixoraIcon { name: "info"; size: 12; opacity: 0.6 }
            Label {
                text: qsTr("详细信息")
                color: root.theme.textMuted
                font.pixelSize: 11
                font.bold: true
            }
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            columns: 2
            columnSpacing: 8
            rowSpacing: 3
            visible: root.hasPhoto

            Label { text: qsTr("尺寸"); color: root.theme.textMuted; font.pixelSize: 11 }
            Label {
                Layout.fillWidth: true
                text: ((root.viewPhoto.width || 0) > 0 && (root.viewPhoto.height || 0) > 0)
                      ? (root.viewPhoto.width || 0) + " × " + (root.viewPhoto.height || 0)
                      : qsTr("—（无法读取）")
                color: root.theme.textSub; font.pixelSize: 11
            }
            Label { text: qsTr("格式"); color: root.theme.textMuted; font.pixelSize: 11 }
            Label {
                Layout.fillWidth: true
                text: (root.viewPhoto.format || qsTr("—"))
                      + (root.viewPhoto.companionFormat ? "  + " + root.viewPhoto.companionFormat : "")
                color: root.theme.textSub; font.pixelSize: 11
            }
            Label { text: qsTr("大小"); color: root.theme.textMuted; font.pixelSize: 11 }
            Label {
                Layout.fillWidth: true
                text: (root.viewPhoto.fileSize || 0) > 0 ? formatBytes(root.viewPhoto.fileSize) : qsTr("—")
                color: root.theme.textSub; font.pixelSize: 11
            }
            Label { text: qsTr("修改时间"); color: root.theme.textMuted; font.pixelSize: 11 }
            Label {
                Layout.fillWidth: true
                text: root.viewPhoto.modified || "—"
                color: root.theme.textSub; font.pixelSize: 11
                elide: Text.ElideRight
            }
            Label { text: qsTr("位置"); color: root.theme.textMuted; font.pixelSize: 11 }
            Label {
                Layout.fillWidth: true
                text: root.viewPhoto.path || "—"
                color: root.theme.textSub; font.pixelSize: 11
                elide: Text.ElideMiddle
            }
            // 解析失败时明确给出状态，而不是让用户对着空白图猜
            Label {
                text: qsTr("状态")
                visible: previewImage.status === Image.Error && lowRes.status !== Image.Ready
                color: root.theme.textMuted; font.pixelSize: 11
            }
            Label {
                Layout.fillWidth: true
                visible: previewImage.status === Image.Error && lowRes.status !== Image.Ready
                text: qsTr("无法解析（文件可能已损坏或为非常规编码）")
                color: root.theme.danger; font.pixelSize: 11
                wrapMode: Text.WordWrap
            }
            Label {
                text: qsTr("伴生 RAW")
                visible: (root.viewPhoto.companionPath || "") !== ""
                color: root.theme.textMuted; font.pixelSize: 11
            }
            Label {
                Layout.fillWidth: true
                visible: (root.viewPhoto.companionPath || "") !== ""
                text: root.viewPhoto.companionPath || ""
                color: root.theme.textSub; font.pixelSize: 11
                elide: Text.ElideMiddle
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.theme.border }

        // ===== EXIF =====
        RowLayout {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            spacing: 6
            PixoraIcon { name: "search"; size: 12; opacity: 0.6 }
            Label {
                text: qsTr("EXIF")
                color: root.theme.textMuted
                font.pixelSize: 11
                font.bold: true
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 80
            clip: true
            ScrollBar.vertical.policy: ScrollBar.AsNeeded

            Column {
                width: parent.width
                spacing: 4

                Repeater {
                    model: root.hasPhoto ? Object.keys(App.exif(root.viewPhoto.photoId || "")) : []
                    Row {
                        width: parent.width
                        spacing: 6
                        Label {
                            width: 84
                            text: exifLabel(modelData)
                            color: root.theme.textMuted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                        Label {
                            width: parent.width - 90
                            text: {
                                const d = App.exif(root.hasPhoto ? root.viewPhoto.photoId : "")
                                const v = d[modelData]
                                return (typeof v === "boolean") ? (v ? qsTr("是") : qsTr("否")) : String(v)
                            }
                            color: root.theme.textSub
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }

    // ===== 右键标星菜单 =====
    Popup {
        id: ratingPopup
        parent: viewport
        padding: 6
        modal: false
        function openAt(x, y) {
            ratingPopup.x = Math.min(x, viewport.width - width)
            ratingPopup.y = Math.min(y, viewport.height - height)
            open()
        }
        background: Rectangle {
            implicitWidth: 168
            color: "#1C212D"
            radius: 10
            border.width: 1
            border.color: root.theme.borderStrong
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
                    width: 156
                    height: 28
                    radius: 6
                    color: itemMouse.containsMouse ? root.theme.surfaceHover : "transparent"
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        text: modelData.label
                        color: modelData.value === 0 ? root.theme.textSub : root.theme.star
                        font.pixelSize: 12
                    }
                    MouseArea {
                        id: itemMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (!root.hasPhoto) return
                            const row = root.viewPhoto.row
                            App.photos.setRatingForRow(row, modelData.value)
                            root._synced = App.photos.photoAt(row)
                            ratingPopup.close()
                        }
                    }
                }
            }
        }
    }

    function exifLabel(key) {
        const labels = {
            cameraMake: qsTr("相机品牌"),
            cameraModel: qsTr("相机型号"),
            lensModel: qsTr("镜头"),
            focalLength: qsTr("焦距"),
            aperture: qsTr("光圈"),
            shutterSpeed: qsTr("快门"),
            iso: "ISO",
            captured: qsTr("拍摄时间"),
            latitude: qsTr("纬度"),
            longitude: qsTr("经度")
        }
        return labels[key] !== undefined ? labels[key] : key
    }

    function formatBytes(bytes) {
        if (bytes < 1024) return bytes + " B"
        if (bytes < 1048576) return (bytes / 1024).toFixed(1) + " KB"
        if (bytes < 1073741824) return (bytes / 1048576).toFixed(1) + " MB"
        return (bytes / 1073741824).toFixed(2) + " GB"
    }
}
