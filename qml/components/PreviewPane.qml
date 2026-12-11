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
                         : root.reviewStateValue === 2 ? "#3D1F22" : "#1C1C1F"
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

        // ===== 文件信息 + 拍摄参数（同一滚动区，信息再多也不会把布局挤爆）=====
        // v1.6.1：默认只显示核心 6 项，其余（权限 / 创建访问时间 / 完整路径 …）折叠。
        // 之前把 16 项一次性铺开，窄面板里视觉密度突然翻了三倍，看着像排版坏了。
        RowLayout {
            spacing: 6
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            PixoraIcon { name: "info"; size: 12; opacity: 0.6; Layout.alignment: Qt.AlignVCenter }
            Label {
                text: qsTr("详细信息")
                color: root.theme.textMuted
                font.pixelSize: 11
                font.bold: true
                Layout.alignment: Qt.AlignVCenter
            }
            Item { Layout.fillWidth: true }
            Label {
                id: detailToggle
                visible: root.hasPhoto && root.detailExtraCount > 0
                text: root.detailExpanded ? qsTr("收起")
                                          : qsTr("更多 %1 项").arg(root.detailExtraCount)
                color: detailToggleArea.containsMouse ? root.theme.accent : root.theme.textMuted
                font.pixelSize: 10
                Layout.alignment: Qt.AlignVCenter
                MouseArea {
                    id: detailToggleArea
                    anchors.fill: parent
                    anchors.margins: -4
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.detailExpanded = !root.detailExpanded
                }
            }
        }

        ScrollView {
            id: detailScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 120
            clip: true
            // 内容宽度只跟控件可见宽度走，不能跟 contentItem.width 互相绑定：
            // 否则 contentItem 会按内容隐式宽度（约 130px）收敛，值列被压成逐字换行。
            contentWidth: detailScroll.availableWidth
            ScrollBar.vertical.policy: ScrollBar.AsNeeded

            Column {
                width: detailScroll.availableWidth
                spacing: 6

                // ---- 文件 / 存储层面 ----
                Repeater {
                    model: root.detailRows
                    Row {
                        width: parent.width
                        spacing: 6
                        visible: !modelData.extra || root.detailExpanded
                        Label {
                            width: 76
                            text: modelData.k
                            color: root.theme.textMuted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                        Label {
                            width: Math.max(0, parent.width - 82)
                            text: modelData.v
                            color: modelData.warn ? root.theme.danger : root.theme.textSub
                            font.pixelSize: 11
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        }
                    }
                }

                // ---- 拍摄参数（EXIF）----
                Rectangle {
                    width: parent.width
                    height: 1
                    color: root.theme.border
                    visible: root.hasPhoto
                }

                Row {
                    spacing: 6
                    visible: root.hasPhoto
                    PixoraIcon { name: "search"; size: 12; opacity: 0.6; anchors.verticalCenter: parent.verticalCenter }
                    Label {
                        text: qsTr("拍摄参数（EXIF）")
                        color: root.theme.textMuted
                        font.pixelSize: 11
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Label {
                    width: parent.width
                    visible: root.hasPhoto && root.exifRows.length === 0
                    text: qsTr("此文件不含可读的 EXIF 拍摄参数")
                    color: root.theme.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                Repeater {
                    model: root.exifRows
                    Row {
                        width: parent.width
                        spacing: 6
                        Label {
                            width: 76
                            text: modelData.k
                            color: root.theme.textMuted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                        Label {
                            width: Math.max(0, parent.width - 82)
                            text: modelData.v
                            color: root.theme.textSub
                            font.pixelSize: 11
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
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
            color: "#1C1C1F"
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

    // ===== 文件信息行（只输出有值的项，按固定顺序，避免顺序随文件变化）=====
    // detailExpanded=false 时只显示核心项（extra=false），其余折叠成一行「更多 N 项」
    property bool detailExpanded: false
    readonly property int detailExtraCount: {
        let n = 0
        const rows = detailRows
        for (let i = 0; i < rows.length; ++i) if (rows[i].extra) ++n
        return n
    }

    readonly property var detailRows: {
        if (!hasPhoto) return []
        const p = viewPhoto
        const info = App.fileInfo(p.photoId || "")
        const rows = []
        const add = function (k, v, warn, extra) {
            if (v === undefined || v === null) return
            const s = String(v)
            if (s === "") return
            rows.push({ k: k, v: s, warn: warn === true, extra: extra === true })
        }
        const w = p.width || 0
        const h = p.height || 0
        const hasSize = w > 0 && h > 0
        // ---- 核心项：日常审阅真正会看的信息 ----
        add(qsTr("文件名"), p.fileName)
        add(qsTr("格式"), (p.format || "") + (p.companionFormat ? " + " + p.companionFormat : ""))
        add(qsTr("尺寸"), hasSize ? (w + " × " + h) : qsTr("—（无法读取）"), !hasSize)
        add(qsTr("大小"), (p.fileSize || 0) > 0 ? formatBytes(p.fileSize) : "")
        add(qsTr("修改时间"), info.modified || p.modified)
        add(qsTr("所在文件夹"), info.folder)
        // ---- 折叠项：排查 / 归档时才需要 ----
        add(qsTr("扩展名"), info.suffix, false, true)
        if (hasSize) {
            add(qsTr("像素"), formatMegapixels(w, h), false, true)
            add(qsTr("宽高比"), aspectRatio(w, h), false, true)
        }
        add(qsTr("创建时间"), info.birthTime, false, true)
        add(qsTr("访问时间"), info.accessed, false, true)
        add(qsTr("文件权限"), info.permissions, false, true)
        add(qsTr("完整路径"), p.path, false, true)
        add(qsTr("伴生 RAW"), p.companionPath, false, true)
        add(qsTr("审阅状态"), reviewStateText, false, true)
        return rows
    }

    // ===== EXIF 行：key 顺序固定，标签全部中文化 =====
    readonly property var exifKeys: [
        "cameraMake", "cameraModel", "bodySerial", "lensMake", "lensModel", "lensSerial",
        "focalLength", "focalLength35", "aperture", "maxAperture", "shutterSpeed", "iso",
        "exposureBias", "exposureProgram", "exposureMode", "meteringMode", "flash",
        "whiteBalance", "lightSource", "subjectDistance", "digitalZoom", "sceneCaptureType",
        "captured", "modified", "digitized", "colorSpace", "resolution", "orientation",
        "software", "artist", "copyright", "imageDescription", "uniqueId",
        "latitude", "longitude", "gpsAltitude", "gpsTimestamp"
    ]

    readonly property var exifRows: {
        if (!hasPhoto) return []
        const d = App.exif(viewPhoto.photoId || "")
        const rows = []
        for (let i = 0; i < exifKeys.length; ++i) {
            const key = exifKeys[i]
            const value = d[key]
            if (value === undefined || value === null || value === "") continue
            rows.push({ k: exifLabel(key), v: formatExifValue(key, value) })
        }
        return rows
    }

    function formatExifValue(key, value) {
        if (typeof value === "boolean") return value ? qsTr("是") : qsTr("否")
        if (key === "latitude" || key === "longitude") return Number(value).toFixed(6)
        if (key === "captured" || key === "modified" || key === "digitized") {
            // EXIF 原始时间是 "2024:06:23 18:28:03"，统一成 "2024-06-23 18:28:03"
            let s = String(value).replace("T", " ")
            s = s.replace(/^(\d{4}):(\d{2}):(\d{2})/, "$1-$2-$3")
            return s.length >= 19 ? s.substring(0, 19) : s
        }
        if (key === "iso") return "ISO " + value
        return String(value)
    }

    function exifLabel(key) {
        const labels = {
            cameraMake: qsTr("相机品牌"),
            cameraModel: qsTr("相机型号"),
            bodySerial: qsTr("机身序列号"),
            lensMake: qsTr("镜头品牌"),
            lensModel: qsTr("镜头型号"),
            lensSerial: qsTr("镜头序列号"),
            focalLength: qsTr("焦距"),
            focalLength35: qsTr("等效焦距"),
            aperture: qsTr("光圈"),
            maxAperture: qsTr("最大光圈"),
            shutterSpeed: qsTr("快门速度"),
            iso: "ISO",
            exposureBias: qsTr("曝光补偿"),
            exposureProgram: qsTr("曝光程序"),
            exposureMode: qsTr("曝光模式"),
            meteringMode: qsTr("测光模式"),
            flash: qsTr("闪光灯"),
            whiteBalance: qsTr("白平衡"),
            lightSource: qsTr("光源"),
            subjectDistance: qsTr("主体距离"),
            digitalZoom: qsTr("数码变焦"),
            sceneCaptureType: qsTr("场景类型"),
            captured: qsTr("拍摄时间"),
            modified: qsTr("文件内时间"),
            digitized: qsTr("数字化时间"),
            colorSpace: qsTr("色彩空间"),
            resolution: qsTr("影像分辨率"),
            orientation: qsTr("方向"),
            software: qsTr("处理软件"),
            artist: qsTr("作者"),
            copyright: qsTr("版权"),
            imageDescription: qsTr("图像描述"),
            uniqueId: qsTr("图像唯一 ID"),
            latitude: qsTr("纬度"),
            longitude: qsTr("经度"),
            gpsAltitude: qsTr("海拔"),
            gpsTimestamp: qsTr("GPS 时间")
        }
        return labels[key] !== undefined ? labels[key] : key
    }

    function formatMegapixels(w, h) {
        const mp = (w * h) / 1000000
        return (mp >= 10 ? mp.toFixed(1) : mp.toFixed(2)) + " MP"
    }

    function aspectRatio(w, h) {
        const gcd = function (a, b) { return b === 0 ? a : gcd(b, a % b) }
        const g = gcd(w, h)
        if (g <= 0) return "—"
        const rw = w / g
        const rh = h / g
        // 化简后分母过大时用小数形式更直观（如 16:9 之外的怪异比例）
        if (rw > 50 || rh > 50) return (w / h).toFixed(2) + " : 1"
        return rw + " : " + rh
    }

    function formatBytes(bytes) {
        if (bytes < 1024) return bytes + " B"
        if (bytes < 1048576) return (bytes / 1024).toFixed(1) + " KB"
        if (bytes < 1073741824) return (bytes / 1048576).toFixed(1) + " MB"
        return (bytes / 1073741824).toFixed(2) + " GB"
    }
}
