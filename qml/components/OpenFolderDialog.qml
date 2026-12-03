import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// 自定义文件夹选择器：
// - 路径可直接粘贴 / 输入，回车跳转
// - 左侧可切换主目录、桌面、下载、其他磁盘 / 卷宗
// - 双击进入子文件夹不会关闭对话框，只有「打开」才确认导入
Dialog {
    id: root
    title: qsTr("导入照片文件夹")
    modal: true
    width: Math.min(parent ? parent.width - 80 : 880, 900)
    height: Math.min(parent ? parent.height - 80 : 620, 640)
    anchors.centerIn: parent
    padding: 0
    standardButtons: Dialog.NoButton

    property var ui: PixoraTheme {}
    property string currentPath: ""
    property string selectedPath: ""
    property string errorText: ""
    property var entries: []
    property var places: []

    signal folderAccepted(string path)

    function navigate(target) {
        const path = App.expandPath(target)
        if (!App.pathIsDir(path)) {
            root.errorText = qsTr("路径不存在或不是文件夹：%1").arg(target)
            return false
        }
        root.currentPath = path
        root.selectedPath = ""
        root.errorText = ""
        root.entries = App.folderEntries(path)
        root.places = App.places()
        pathField.text = path
        entryList.positionViewAtBeginning()
        return true
    }

    function targetPath() {
        return root.selectedPath !== "" ? root.selectedPath : root.currentPath
    }

    background: Rectangle {
        color: root.ui.surface
        radius: root.ui.radiusLg
        border.width: 1
        border.color: root.ui.borderStrong
    }

    onOpened: {
        root.places = App.places()
        root.navigate(App.currentFolder !== "" ? App.currentFolder : App.homePath())
    }

    header: Rectangle {
        implicitHeight: 62
        color: "transparent"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 22
            anchors.rightMargin: 16
            spacing: 10

            Rectangle {
                width: 30; height: 30; radius: 9
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#7C5CFF" }
                    GradientStop { position: 0.55; color: "#5B8CFF" }
                    GradientStop { position: 1.0; color: "#22D3EE" }
                }
                Image {
                    anchors.centerIn: parent
                    source: "qrc:/images/AppIcon.png"
                    width: 30; height: 30
                    fillMode: Image.PreserveAspectFit
                    layer.enabled: true
                    // 图标自身带圆角，这里仅做小尺寸展示
                }
            }
            Column {
                spacing: 2
                Label { text: root.title; color: root.ui.text; font.pixelSize: 16; font.bold: true }
                Label { text: qsTr("可直接粘贴路径，或浏览任意磁盘位置"); color: root.ui.textSub; font.pixelSize: 11 }
            }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("取消")
                onClicked: root.close()
                background: Rectangle {
                    radius: root.ui.radiusSm
                    color: parent.hovered ? root.ui.surfaceHover : root.ui.surfaceLight
                }
                contentItem: Text {
                    text: parent.text
                    color: root.ui.text
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: root.ui.border
        }
    }

    contentItem: ColumnLayout {
        spacing: 0

        // 路径输入栏
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 60
            color: "transparent"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                spacing: 8

                Button {
                    implicitWidth: 38
                    implicitHeight: 34
                    onClicked: root.navigate(App.parentPath(root.currentPath))
                    background: Rectangle {
                        radius: root.ui.radiusSm
                        color: parent.hovered ? root.ui.surfaceHover : root.ui.surfaceLight
                        border.width: 1
                        border.color: root.ui.border
                    }
                    contentItem: PixoraIcon { name: "arrow-up"; size: 15 }
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("上一级")
                }

                TextField {
                    id: pathField
                    Layout.fillWidth: true
                    implicitHeight: 34
                    placeholderText: qsTr("粘贴或输入文件夹路径，按回车跳转")
                    color: root.ui.text
                    font.pixelSize: 13
                    selectByMouse: true
                    background: Rectangle {
                        radius: root.ui.radiusSm
                        color: root.ui.bg
                        border.width: 1
                        border.color: pathField.activeFocus ? root.ui.accent : root.ui.border
                    }
                    onAccepted: root.navigate(text)
                }

                Button {
                    text: qsTr("转到")
                    implicitWidth: 58
                    implicitHeight: 34
                    onClicked: root.navigate(pathField.text)
                    background: Rectangle {
                        radius: root.ui.radiusSm
                        color: parent.hovered ? root.ui.accentHover : root.ui.accent
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#FFFFFF"
                        font.pixelSize: 12
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: root.ui.border
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // 左侧快捷位置
            Rectangle {
                Layout.preferredWidth: 196
                Layout.fillHeight: true
                color: root.ui.bg
                radius: 0

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 4

                    Label {
                        text: qsTr("位置")
                        color: root.ui.textMuted
                        font.pixelSize: 10
                        font.bold: true
                        leftPadding: 8
                        topPadding: 4
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: root.places
                        spacing: 2
                        delegate: Item {
                            width: ListView.view.width
                            height: 34

                            Rectangle {
                                anchors.fill: parent
                                radius: root.ui.radiusSm
                                color: placeMouse.containsMouse ? root.ui.surfaceHover : "transparent"
                                border.width: model.modelData.path === root.currentPath ? 1 : 0
                                border.color: root.ui.accent
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 9
                                anchors.rightMargin: 8
                                spacing: 8

                                Rectangle {
                                    width: 8; height: 8; radius: 4
                                    color: {
                                        const kind = model.modelData.kind
                                        if (kind === "drive" || kind === "volume") return root.ui.warning
                                        if (kind === "download") return root.ui.success
                                        return root.ui.accent
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: model.modelData.name
                                    color: root.ui.text
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }

                            MouseArea {
                                id: placeMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: root.navigate(model.modelData.path)
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: root.ui.border
            }

            // 右侧文件夹列表
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    color: "transparent"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 8
                        Label {
                            text: qsTr("子文件夹")
                            color: root.ui.textSub
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: qsTr("%1 个文件夹 · 当前目录 %2 张照片")
                                .arg(root.entries.length)
                                .arg(App.photoCountInFolder(root.currentPath))
                            color: root.ui.textMuted
                            font.pixelSize: 11
                        }
                    }
                }

                ListView {
                    id: entryList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.entries
                    spacing: 2
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Item {
                        width: entryList.width
                        height: 44

                        Rectangle {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            radius: root.ui.radiusSm
                            color: {
                                if (model.modelData.path === root.selectedPath) return root.ui.accentSoft
                                if (entryMouse.containsMouse) return root.ui.surfaceLight
                                return "transparent"
                            }
                            border.width: model.modelData.path === root.selectedPath ? 1 : 0
                            border.color: root.ui.accent
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 22
                            anchors.rightMargin: 22
                            spacing: 10

                            PixoraIcon {
                                name: "folder"
                                size: 18
                                opacity: 0.75
                            }
                            Label {
                                Layout.fillWidth: true
                                text: model.modelData.name
                                color: root.ui.text
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }
                            Label {
                                text: model.modelData.photoCount > 0
                                      ? qsTr("%1 张照片").arg(model.modelData.photoCount)
                                      : (model.modelData.photoCount === 0 ? qsTr("无照片") : "")
                                color: model.modelData.photoCount > 0 ? root.ui.textSub : root.ui.textMuted
                                font.pixelSize: 11
                            }
                        }

                        MouseArea {
                            id: entryMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: root.selectedPath = model.modelData.path
                            onDoubleClicked: root.navigate(model.modelData.path)
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    color: "transparent"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 8

                        Label {
                            Layout.fillWidth: true
                            text: root.errorText !== ""
                                  ? root.errorText
                                  : qsTr("将打开：%1").arg(root.targetPath())
                            color: root.errorText !== "" ? root.ui.danger : root.ui.textSub
                            font.pixelSize: 11
                            elide: Text.ElideMiddle
                        }
                        Button {
                            text: qsTr("打开")
                            implicitWidth: 96
                            implicitHeight: 32
                            enabled: App.pathIsDir(root.targetPath())
                            onClicked: {
                                const target = root.targetPath()
                                App.openFolder(target)
                                root.folderAccepted(target)
                                root.close()
                            }
                            background: Rectangle {
                                radius: root.ui.radiusSm
                                color: !parent.enabled ? root.ui.surfaceLight
                                     : parent.hovered ? root.ui.accentHover : root.ui.accent
                            }
                            contentItem: Text {
                                text: parent.text
                                color: parent.enabled ? "#FFFFFF" : root.ui.textMuted
                                font.pixelSize: 12
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
            }
        }
    }
}
