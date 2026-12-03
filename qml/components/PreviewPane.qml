import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

Rectangle {
    id: root
    color: theme.surface
    property var theme: PixoraTheme {}
    property var photo: ({})

    onPhotoChanged: {
        if (photo && photo.photoId) {
            App.requestPreview(photo.photoId)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#101115"
            radius: 6
            clip: true

            Item {
                id: viewport
                anchors.fill: parent
                property real zoom: 1.0
                property bool fitMode: true

                Image {
                    id: preview
                    anchors.centerIn: parent
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                    source: App.imageUrl(root.photo ? root.photo.path : "")
                    scale: viewport.zoom
                    transformOrigin: Item.Center

                    onStatusChanged: {
                        if (status === Image.Error) errorLabel.visible = true
                        else errorLabel.visible = false
                    }
                }

                Text {
                    id: errorLabel
                    anchors.centerIn: parent
                    visible: false
                    text: qsTr("该格式无法预览\n（原文件未被修改）")
                    color: root.theme.textSub
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    onWheel: function(event) {
                        viewport.fitMode = false
                        viewport.zoom = Math.max(0.1, Math.min(8.0,
                            viewport.zoom * (event.angleDelta.y > 0 ? 1.15 : 0.87)))
                    }
                    onDoubleClicked: {
                        viewport.fitMode = !viewport.fitMode
                        viewport.zoom = 1.0
                    }
                }
            }
        }

        Column {
            Layout.fillWidth: true
            spacing: 4
            Label {
                width: parent.width
                text: root.photo ? (root.photo.fileName || "") : ""
                color: root.theme.text
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideMiddle
            }
            Label {
                width: parent.width
                text: root.photo ? ((root.photo.width || 0) + " × " + (root.photo.height || 0) + " · " + (root.photo.format || "")) : ""
                color: root.theme.textSub
                font.pixelSize: 11
            }
            Row {
                spacing: 8
                Repeater {
                    model: 5
                    Text {
                        text: root.photo && index < (root.photo.rating || 0) ? "★" : "☆"
                        color: root.theme.star
                        font.pixelSize: 16
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (!root.photo) return
                                const row = root.photo.row
                                App.photos.setRatingForRow(row, index + 1)
                                root.photo = App.photos.photoAt(row)
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: root.theme.border
            }

            Label {
                text: qsTr("EXIF 信息")
                color: root.theme.textSub
                font.pixelSize: 11
                font.bold: true
            }
            Repeater {
                id: exifRepeater
                model: root.photo ? Object.keys(App.exif(root.photo.photoId || "")) : []
                Row {
                    spacing: 6
                    Label {
                        width: 78
                        text: modelData.replace(/([A-Z])/g, " $1").trim()
                        color: root.theme.textSub
                        font.pixelSize: 10
                    }
                    Label {
                        width: 170
                        text: {
                            const d = App.exif(root.photo ? root.photo.photoId : "")
                            const v = d[modelData]
                            return (typeof v === "boolean") ? (v ? "是" : "否") : String(v)
                        }
                        color: root.theme.text
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
