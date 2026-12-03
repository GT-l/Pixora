import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// 左侧边栏：导入入口、常用位置、当前文件夹子目录、审阅入口与拖拽提示。
Rectangle {
    id: root
    color: theme.surface
    property var theme: PixoraTheme {}

    signal folderSelected(string path)
    signal openFolderRequested()
    signal reviewRequested()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 10

        // 主操作：打开文件夹
        Button {
            id: openButton
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            onClicked: root.openFolderRequested()
            background: Rectangle {
                radius: theme.radius
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: openButton.hovered ? "#8A6BFF" : "#7C5CFF" }
                    GradientStop { position: 0.55; color: openButton.hovered ? "#74A0FF" : "#5B8CFF" }
                    GradientStop { position: 1.0; color: openButton.hovered ? "#3BE0F5" : "#22D3EE" }
                }
            }
            contentItem: Row {
                spacing: 8
                anchors.centerIn: parent
                PixoraIcon {
                    name: "plus-white"
                    size: 15
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: qsTr("打开文件夹")
                    color: "#FFFFFF"
                    font.pixelSize: 13
                    font.bold: true
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("导入照片文件夹，也可以直接把文件夹拖进窗口")
        }

        // 常用位置
        Label {
            text: qsTr("位置")
            color: theme.textMuted
            font.pixelSize: 10
            font.bold: true
            leftPadding: 4
        }

        Repeater {
            model: App.places()
            delegate: Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 32

                Rectangle {
                    anchors.fill: parent
                    radius: theme.radiusSm
                    color: placeMouse.containsMouse ? theme.surfaceHover : "transparent"
                    border.width: model.modelData.path === App.currentFolder ? 1 : 0
                    border.color: theme.accent
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    Rectangle {
                        width: 7; height: 7; radius: 4
                        color: {
                            const kind = model.modelData.kind
                            if (kind === "drive" || kind === "volume") return root.theme.warning
                            if (kind === "download") return root.theme.success
                            return root.theme.accent
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: model.modelData.name
                        color: theme.text
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
                MouseArea {
                    id: placeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.folderSelected(model.modelData.path)
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.border
            Layout.topMargin: 2
            Layout.bottomMargin: 2
        }

        // 当前文件夹
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            spacing: 6
            Label {
                text: qsTr("当前文件夹")
                color: theme.textMuted
                font.pixelSize: 10
                font.bold: true
                Layout.fillWidth: true
                leftPadding: 4
            }
            Button {
                implicitWidth: 28
                implicitHeight: 24
                enabled: App.currentFolder !== ""
                onClicked: root.folderSelected(App.parentPath(App.currentFolder))
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? theme.surfaceHover : "transparent"
                }
                contentItem: PixoraIcon {
                    name: "arrow-up"
                    size: 14
                    opacity: parent.enabled ? 0.8 : 0.35
                }
                ToolTip.visible: hovered
                ToolTip.text: qsTr("上一级文件夹")
            }
        }

        Label {
            Layout.fillWidth: true
            text: App.currentFolder !== "" ? App.currentFolder : qsTr("尚未打开文件夹")
            color: theme.textMuted
            font.pixelSize: 10
            elide: Text.ElideMiddle
            leftPadding: 4
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: App.folders
            spacing: 1
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Item {
                width: ListView.view.width
                height: 32

                Rectangle {
                    anchors.fill: parent
                    radius: theme.radiusSm
                    color: folderMouse.containsMouse ? theme.surfaceHover : "transparent"
                    border.width: model.path === App.currentFolder ? 1 : 0
                    border.color: theme.accentSoft
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: model.isRoot ? 8 : 16
                    anchors.rightMargin: 8
                    spacing: 8

                    PixoraIcon {
                        name: model.isRoot ? "folder-open" : "folder"
                        size: 16
                        opacity: model.isRoot ? 0.95 : 0.6
                    }
                    Label {
                        Layout.fillWidth: true
                        text: model.name
                        color: model.path === App.currentFolder ? theme.text : theme.textSub
                        font.pixelSize: 12
                        font.bold: model.path === App.currentFolder
                        elide: Text.ElideRight
                    }
                    Label {
                        text: model.photoCount > 0 ? model.photoCount : ""
                        color: theme.textMuted
                        font.pixelSize: 10
                    }
                }

                MouseArea {
                    id: folderMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.folderSelected(model.path)
                }
            }
        }

        // 审阅模式入口：让核心功能始终可见
        Button {
            id: reviewButton
            Layout.fillWidth: true
            Layout.preferredHeight: 46
            onClicked: root.reviewRequested()
            background: Rectangle {
                radius: theme.radius
                color: reviewButton.hovered ? "#2B3550" : "#222A3D"
                border.width: 1
                border.color: reviewButton.hovered ? theme.accent : theme.borderStrong
            }
            contentItem: RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8
                PixoraIcon {
                    name: "play"
                    size: 14
                }
                Column {
                    Layout.fillWidth: true
                    spacing: 1
                    Text { text: qsTr("审阅模式"); color: theme.text; font.pixelSize: 12; font.bold: true }
                    Text { text: qsTr("← → 切换 · ↑ 剔除 · ↓ 保留"); color: theme.textMuted; font.pixelSize: 9 }
                }
                Text {
                    text: "R"
                    color: theme.textSub
                    font.pixelSize: 10
                    font.bold: true
                    padding: 4
                    rightPadding: 6
                    leftPadding: 6
                    Rectangle {
                        anchors.fill: parent
                        z: -1
                        radius: 4
                        color: theme.surfaceLight
                        border.width: 1
                        border.color: theme.border
                    }
                }
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("选中照片后进入环绕式审阅；未选中则审阅当前文件夹全部照片")
        }

        // 拖拽提示
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 54
            radius: theme.radius
            color: "transparent"
            border.width: 1
            border.color: theme.border
            Column {
                anchors.centerIn: parent
                spacing: 2
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("拖拽导入")
                    color: theme.textSub
                    font.pixelSize: 11
                    font.bold: true
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("文件夹或照片直接拖进窗口")
                    color: theme.textMuted
                    font.pixelSize: 9
                }
            }
        }
    }
}
