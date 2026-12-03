import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

Rectangle {
    id: root
    color: theme.surface
    property var theme: PixoraTheme {}
    property var photo: ({})

    readonly property bool hasPhoto: photo && photo.photoId !== undefined && photo.photoId !== ""

    onPhotoChanged: {
        if (hasPhoto) {
            App.requestPreview(photo.photoId)
            // 低清占位：立即请求较大尺寸缩略图，原图解码期间先显示它
            App.requestThumbnail(photo.photoId, 720)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 10

        // 大图预览
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 220
            color: theme.bgDeep
            radius: theme.radiusLg
            border.width: 1
            border.color: theme.border
            clip: true

            Item {
                id: viewport
                anchors.fill: parent
                anchors.margins: 8
                property real zoom: 1.0

                // 低清占位：原图解码期间立即显示目标照片的缩略图
                Image {
                    id: lowResPreview
                    anchors.centerIn: parent
                    width: viewport.width * viewport.zoom
                    height: viewport.height * viewport.zoom
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: true
                    visible: root.hasPhoto && preview.status !== Image.Ready
                             && root.thumbnailUrl() !== ""
                    source: root.hasPhoto ? root.thumbnailUrl() : ""
                    opacity: visible ? 1.0 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 140 } }
                }

                Image {
                    id: preview
                    anchors.centerIn: parent
                    width: viewport.width * viewport.zoom
                    height: viewport.height * viewport.zoom
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                    source: root.hasPhoto ? App.imageUrl(root.photo.path) : ""
                    // 加载完成前完全透明：切换照片不残留上一张
                    opacity: status === Image.Ready ? 1.0 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    onStatusChanged: errorLabel.visible = (status === Image.Error)
                }

                BusyIndicator {
                    anchors.centerIn: parent
                    running: root.hasPhoto && preview.status === Image.Loading
                             && root.thumbnailUrl() === ""
                    visible: running
                    width: 42
                    height: 42
                }

                Text {
                    id: errorLabel
                    anchors.centerIn: parent
                    visible: false
                    text: qsTr("该格式暂无法预览\n原文件未被修改")
                    color: root.theme.textSub
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                }

                Text {
                    visible: !root.hasPhoto
                    anchors.centerIn: parent
                    text: qsTr("选择一张照片查看大图")
                    color: root.theme.textMuted
                    font.pixelSize: 12
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    onWheel: function(event) {
                        const factor = event.angleDelta.y > 0 ? 1.12 : 0.89
                        viewport.zoom = Math.max(1.0, Math.min(8.0, viewport.zoom * factor))
                    }
                    onDoubleClicked: viewport.zoom = 1.0
                }
            }

            Label {
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.margins: 10
                visible: root.hasPhoto
                text: Math.round(viewport.zoom * 100) + "%"
                color: root.theme.textMuted
                font.pixelSize: 10
            }
        }

        // 文件信息
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                Layout.fillWidth: true
                text: root.hasPhoto ? (root.photo.fileName || "") : qsTr("未选择照片")
                color: root.theme.text
                font.pixelSize: 14
                font.bold: true
                elide: Text.ElideMiddle
            }

            Label {
                Layout.fillWidth: true
                text: root.hasPhoto
                      ? ((root.photo.width || 0) + " × " + (root.photo.height || 0) + " · "
                         + (root.photo.format || "") + " · " + formatBytes(root.photo.fileSize || 0))
                      : qsTr("打开文件夹后，点击任意照片")
                color: root.theme.textSub
                font.pixelSize: 11
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Row {
                    spacing: 3
                    Repeater {
                        model: 5
                        PixoraIcon {
                            name: root.hasPhoto && index < (root.photo.rating || 0)
                                  ? "star-filled" : "star-outline"
                            size: 17
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (!root.hasPhoto) return
                                    const row = root.photo.row
                                    App.photos.setRatingForRow(row, index + 1)
                                    root.photo = App.photos.photoAt(row)
                                }
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Repeater {
                    model: 6
                    Rectangle {
                        width: 14
                        height: 14
                        radius: 7
                        color: root.theme.labelColors[index + 1]
                        border.width: root.hasPhoto && (root.photo.colorLabel || 0) === index + 1 ? 2 : 0
                        border.color: root.theme.text
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (!root.hasPhoto) return
                                const row = root.photo.row
                                const current = root.photo.colorLabel || 0
                                App.photos.setColorForRow(row, current === index + 1 ? 0 : index + 1)
                                root.photo = App.photos.photoAt(row)
                            }
                        }
                    }
                }
            }

            Button {
                id: revealButton
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                text: qsTr("在文件管理器中显示")
                enabled: root.hasPhoto
                onClicked: App.revealInFileManager(root.photo.path || "")
                background: Rectangle {
                    radius: root.theme.radiusSm
                    color: parent.hovered ? root.theme.surfaceHover : root.theme.surfaceLight
                    border.width: 1
                    border.color: root.theme.border
                }
                contentItem: Item {
                    implicitWidth: revealRow.implicitWidth
                    implicitHeight: revealRow.implicitHeight
                    Row {
                        id: revealRow
                        anchors.centerIn: parent
                        spacing: 6
                        PixoraIcon {
                            name: "reveal"
                            size: 13
                            opacity: revealButton.enabled ? 0.8 : 0.35
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: revealButton.text
                            color: revealButton.enabled ? root.theme.textSub : root.theme.textMuted
                            font.pixelSize: 11
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: root.theme.border
        }

        Label {
            text: qsTr("EXIF 信息")
            color: root.theme.textMuted
            font.pixelSize: 10
            font.bold: true
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 110
            clip: true
            ScrollBar.vertical.policy: ScrollBar.AsNeeded

            Column {
                width: parent.width
                spacing: 4

                Repeater {
                    model: root.hasPhoto ? Object.keys(App.exif(root.photo.photoId || "")) : []
                    Row {
                        width: parent.width
                        spacing: 6
                        Label {
                            width: 84
                            text: exifLabel(modelData)
                            color: root.theme.textMuted
                            font.pixelSize: 10
                            elide: Text.ElideRight
                        }
                        Label {
                            width: parent.width - 90
                            text: {
                                const d = App.exif(root.hasPhoto ? root.photo.photoId : "")
                                const v = d[modelData]
                                return (typeof v === "boolean") ? (v ? qsTr("是") : qsTr("否")) : String(v)
                            }
                            color: root.theme.textSub
                            font.pixelSize: 10
                            elide: Text.ElideRight
                        }
                    }
                }

                Text {
                    visible: root.hasPhoto && Object.keys(App.exif(root.photo.photoId || "")).length === 0
                    text: qsTr("没有可读取的 EXIF 信息")
                    color: root.theme.textMuted
                    font.pixelSize: 10
                }
            }
        }
    }

    function thumbnailUrl() {
        if (!root.hasPhoto) return ""
        const version = App.thumbnailVersion
        if (version >= 0) {
            const cached = App.thumbnailUrl(root.photo.photoId)
            if (cached !== "") return cached
        }
        return ""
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
