import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// 左侧边栏：打开入口、最近打开、常用位置、当前文件夹子树。
//
// HIG sidebars.md › Best practices 的三条在本组件的落地：
//   - "In general, show no more than two levels of hierarchy"：侧栏只放「最近打开 + 位置」两级，
//     更深的层级交给中间内容区的路径标题，不在侧栏里继续嵌套。
//   - "Avoid putting critical information or actions at the bottom of a sidebar"：
//     主操作「打开文件夹」在最顶部，底部没有任何关键动作。
//   - "If you need to include two levels... use succinct, descriptive labels"：
//     分组标题用两字词（最近 / 位置 / 目录）。
Rectangle {
    id: root
    color: theme.surface
    property var theme: PixoraTheme {}
    property var icons: PixoraIcons {}

    signal folderSelected(string path)
    signal openFolderRequested()
    signal reviewRequested()

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        spacing: 8

        // ------------------------------------------------------------------
        // 主操作：打开文件夹（唯一 prominent，trailing 无其它主按钮）
        // ------------------------------------------------------------------
        Button {
            id: openButton
            Layout.fillWidth: true
            Layout.preferredHeight: theme.controlHeightLarge
            onClicked: root.openFolderRequested()
            background: Rectangle {
                radius: theme.radius
                color: openButton.hovered ? theme.accentHover : theme.accent
            }
            contentItem: Row {
                spacing: 6
                anchors.centerIn: parent
                PixoraGlyph {
                    glyph: root.icons.folderOpen
                    color: theme.onAccent
                    width: 15; height: 15
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: qsTr("打开文件夹")
                    color: theme.onAccent
                    font.pixelSize: theme.fontControl
                    font.bold: true
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("导入照片文件夹，也可以直接把文件夹拖进窗口")
        }

        // ------------------------------------------------------------------
        // 最近打开（用户要求：左侧顶部保存上次打开的记录）
        // ------------------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            visible: App.recentFolders.length > 0
            Label {
                text: qsTr("最近")
                color: theme.textMuted
                font.pixelSize: theme.fontCaption
                font.bold: true
                leftPadding: 4
                Layout.fillWidth: true
            }
            Rectangle {
                Layout.preferredWidth: 22
                Layout.preferredHeight: 20
                radius: theme.radiusSm
                color: clearMouse.containsMouse ? theme.surfaceHover : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: qsTr("清除")
                    color: theme.textMuted
                    font.pixelSize: 9
                }
                MouseArea {
                    id: clearMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: App.clearRecentFolders()
                }
                ToolTip.visible: clearMouse.containsMouse
                ToolTip.text: qsTr("清空最近打开记录（不会删除任何文件）")
            }
        }

        Repeater {
            model: App.recentFolders
            delegate: Item {
                required property string modelData
                Layout.fillWidth: true
                Layout.preferredHeight: 30

                MouseArea {
                    id: recentMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    // 声明在其它子项之前：层级更低，行内「移除」按钮优先接收点击
                    onClicked: root.folderSelected(modelData)
                }

                Rectangle {
                    anchors.fill: parent
                    radius: theme.radiusSm
                    color: recentMouse.containsMouse ? theme.surfaceHover : "transparent"
                    border.width: modelData === App.currentFolder ? 1 : 0
                    border.color: theme.accent
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 8

                    PixoraGlyph {
                        glyph: root.icons.history
                        color: modelData === App.currentFolder ? theme.accent : theme.textMuted
                        width: 14; height: 14
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label {
                            Layout.fillWidth: true
                            text: modelData.split("/").filter(function(s) { return s !== "" }).pop() || modelData
                            color: modelData === App.currentFolder ? theme.text : theme.textSub
                            font.pixelSize: theme.fontBody
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: modelData
                            color: theme.textMuted
                            font.pixelSize: 9
                            elide: Text.ElideMiddle
                        }
                    }

                    // 悬停才出现的移除按钮：不占常驻视觉重量
                    Rectangle {
                        Layout.preferredWidth: 20
                        Layout.preferredHeight: 20
                        radius: 10
                        color: removeMouse.containsMouse ? theme.surfaceLight : "transparent"
                        visible: recentMouse.containsMouse || removeMouse.containsMouse
                        PixoraGlyph {
                            anchors.centerIn: parent
                            glyph: root.icons.close
                            color: theme.textMuted
                            width: 10; height: 10
                        }
                        MouseArea {
                            id: removeMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: App.removeRecentFolder(modelData)
                        }
                        ToolTip.visible: removeMouse.containsMouse
                        ToolTip.text: qsTr("从最近记录中移除")
                    }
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

        // ------------------------------------------------------------------
        // 位置
        // ------------------------------------------------------------------
        Label {
            text: qsTr("位置")
            color: theme.textMuted
            font.pixelSize: theme.fontCaption
            font.bold: true
            leftPadding: 4
        }

        // v1.5.2：位置区从 Repeater 改为 ListView，条目过多自动滚
        // Windows 常见多个本地磁盘 + 外接盘，Repeater 会无限撑高侧栏
        ListView {
            id: placeList
            Layout.fillWidth: true
            Layout.preferredHeight: 170     // 约 6 项可见（每项 28px + spacing）
            Layout.minimumHeight: 84        // 窗口极小时仍保证 3 项可见
            clip: true
            model: App.places()
            spacing: 1
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Item {
                required property var modelData
                width: placeList.width
                height: 28

                Rectangle {
                    anchors.fill: parent
                    radius: theme.radiusSm
                    color: placeMouse.containsMouse ? theme.surfaceHover : "transparent"
                    border.width: modelData.path === App.currentFolder ? 1 : 0
                    border.color: theme.accent
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8
                    Image {
                        width: 16; height: 16
                        sourceSize.width: 32; sourceSize.height: 32
                        source: "image://sysicons/" + modelData.kind
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        asynchronous: true
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                    }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.name
                        color: theme.text
                        font.pixelSize: theme.fontBody
                        elide: Text.ElideRight
                    }
                }
                MouseArea {
                    id: placeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.folderSelected(modelData.path)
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

        // ------------------------------------------------------------------
        // 当前文件夹子树
        // ------------------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 26
            spacing: 6
            Label {
                text: qsTr("目录")
                color: theme.textMuted
                font.pixelSize: theme.fontCaption
                font.bold: true
                Layout.fillWidth: true
                leftPadding: 4
            }
            Rectangle {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 22
                radius: theme.radiusSm
                color: upMouse.containsMouse ? theme.surfaceHover : "transparent"
                opacity: App.currentFolder !== "" ? 1 : 0.35
                PixoraGlyph {
                    anchors.centerIn: parent
                    glyph: root.icons.arrowUp
                    color: theme.textSub
                    width: 13; height: 13
                }
                MouseArea {
                    id: upMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: App.currentFolder !== ""
                    onClicked: root.folderSelected(App.parentPath(App.currentFolder))
                }
                ToolTip.visible: upMouse.containsMouse
                ToolTip.text: qsTr("上一级文件夹")
            }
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
                height: 28

                Rectangle {
                    anchors.fill: parent
                    radius: theme.radiusSm
                    color: folderMouse.containsMouse ? theme.surfaceHover : "transparent"
                    border.width: model.path === App.currentFolder ? 1 : 0
                    border.color: theme.accentSoft
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: model.isRoot ? 8 : 18
                    anchors.rightMargin: 8
                    spacing: 8

                    Image {
                        width: 16; height: 16
                        sourceSize.width: 32; sourceSize.height: 32
                        source: "image://sysicons/" + (model.isRoot ? "folder-open" : "folder")
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        asynchronous: true
                        opacity: model.isRoot ? 1.0 : 0.9
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                    }
                    Label {
                        Layout.fillWidth: true
                        text: model.name
                        color: model.path === App.currentFolder ? theme.text : theme.textSub
                        font.pixelSize: theme.fontBody
                        font.bold: model.path === App.currentFolder
                        elide: Text.ElideRight
                    }
                    Label {
                        text: model.photoCount > 0 ? model.photoCount : ""
                        color: theme.textMuted
                        font.pixelSize: 9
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
    }
}
