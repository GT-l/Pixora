import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2
import QtQuick.Dialogs 6.3
import "components"

ApplicationWindow {
    id: window
    width: 1480
    height: 940
    // 筛选栏的星级/颜色平铺后需要更宽的中间区，1180 会把路径标题挤没
    minimumWidth: 1280
    minimumHeight: 720
    visible: true
    // HIG toolbars.md › Titles：标题要说明「人在哪」，不要只写应用名
    title: App.currentFolder !== ""
           ? qsTr("%1 — Pixora").arg(App.currentFolder.split("/").filter(function(s) { return s !== "" }).pop() || App.currentFolder)
           : qsTr("Pixora — 专业照片审阅与管理")
    color: theme.bg

    property var theme: PixoraTheme {}

    // ------------------------------------------------------------------
    // 深色菜单样式（与界面同一配色体系，避免系统栏/菜单割裂）
    // ------------------------------------------------------------------
    component PixoraMenu: Menu {
        width: 232
        padding: 6
        background: Rectangle {
            color: theme.surface
            radius: theme.radiusLg
            border.width: 1
            border.color: theme.borderStrong
        }
    }
    component PixoraMenuItem: MenuItem {
        id: pixMenuItem
        height: 32
        leftPadding: 12
        rightPadding: 12
        contentItem: Text {
            text: pixMenuItem.text
            color: pixMenuItem.enabled
                   ? (pixMenuItem.highlighted ? theme.text : theme.textSub)
                   : theme.textMuted
            font.pixelSize: 12
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 7
            color: pixMenuItem.highlighted && pixMenuItem.enabled ? theme.accentSoft : "transparent"
            // 悬停左侧强调条
            Rectangle {
                visible: pixMenuItem.highlighted && pixMenuItem.enabled
                width: 2
                height: parent.height - 12
                radius: 1
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 4
                color: theme.accent
            }
        }
    }
    // 颜色标签菜单项：深色主题 + 前置色点（与网格/列表角标颜色一致，避免只靠文字分辨）
    component PixoraColorMenuItem: MenuItem {
        id: colorItem
        property color dotColor: "transparent"
        height: 32
        leftPadding: 12
        rightPadding: 12
        contentItem: Row {
            spacing: 8
            Rectangle {
                width: 10
                height: 10
                radius: 5
                anchors.verticalCenter: parent.verticalCenter
                color: colorItem.dotColor
                visible: colorItem.dotColor !== "transparent"
            }
            Text {
                text: colorItem.text
                color: colorItem.enabled
                       ? (colorItem.highlighted ? "#F2F2F3" : "#A6A6AB")
                       : "#8A8A90"
                font.pixelSize: 12
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        background: Rectangle {
            radius: 7
            color: colorItem.highlighted && colorItem.enabled ? "#26304A" : "transparent"
        }
    }

    // 弹窗统一只用右上角叉号关闭，不再提供底部按钮行（v1.4.8 用户要求）
    // 弹窗标题栏：主题化标题 + 右上角关闭按钮（Basic 风格默认标题行是浅色且无关闭按钮）
    component PixoraDialogHeader: Item {
        id: headerRoot
        property string titleText: ""
        signal closeRequested()
        implicitHeight: 54
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: "#26262A"
            }
        }
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 22
            anchors.verticalCenter: parent.verticalCenter
            text: headerRoot.titleText
            color: "#F2F2F3"
            font.pixelSize: 15
            font.bold: true
        }
        Button {
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 30
            height: 30
            onClicked: headerRoot.closeRequested()
            background: Rectangle {
                radius: 15
                color: parent.hovered ? "#26262A" : "transparent"
                border.width: 1
                border.color: parent.hovered ? "#3C3C42" : "transparent"
            }
            contentItem: PixoraIcon { name: "close"; size: 12; opacity: 0.85; anchors.centerIn: parent }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("关闭")
        }
    }

    component PixoraMenuSeparator: MenuSeparator {
        padding: 5
        contentItem: Rectangle {
            implicitHeight: 1
            color: "#262E40"
        }
    }

    property int viewMode: 2   // 1=列表 2=缩略图
    property var currentPhoto: ({})
    property int lastSelectedRow: -1
    property bool dropActive: false

    // ------------------------------------------------------------------
    // 菜单
    // ------------------------------------------------------------------
    menuBar: MenuBar {
        height: 34
        // 审阅覆盖层只覆盖内容区；菜单栏是 ApplicationWindow 的独立区域。
        // 不隐藏会在 Windows 审阅模式里留下「文件」菜单，鼠标划过仍能触发
        // 底层「打开文件夹」的 ToolTip / 菜单（v1.5.3 修复）。
        visible: !App.review.active
        enabled: !App.review.active
        background: Rectangle {
            color: theme.bg
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.border }
        }
        delegate: MenuBarItem {
            id: barItem
            height: 26
            leftPadding: 10
            rightPadding: 10
            contentItem: Text {
                text: barItem.text
                color: barItem.highlighted ? "#F2F2F3" : "#A6A6AB"
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: 6
                color: barItem.highlighted ? "#26345E" : "transparent"
            }
        }

        PixoraMenu {
            title: qsTr("文件")
            PixoraMenuItem {
                icon.source: "qrc:/icons/folder-open.png"
                icon.width: 14; icon.height: 14
                text: qsTr("打开文件夹…")
                onTriggered: nativeFolderDialog.open()
            }
            PixoraMenuItem {
                icon.source: "qrc:/icons/refresh.png"
                icon.width: 14; icon.height: 14
                text: qsTr("刷新")
                onTriggered: App.refresh()
            }
            PixoraMenuItem {
                icon.source: "qrc:/icons/reveal.png"
                icon.width: 14; icon.height: 14
                text: qsTr("在文件管理器中显示")
                onTriggered: App.revealInFileManager(currentPhoto.path || "")
            }
            // v1.5.0：独立导出入口。数据源 = 已选中 → 否则当前筛选结果，
            // 配合筛选栏的星级/颜色多选，解决「选多种星级只导出一档」。
            PixoraMenuItem {
                icon.source: "qrc:/icons/folder-open.png"
                icon.width: 14; icon.height: 14
                text: App.photos.selectedCount > 0
                      ? qsTr("导出所选 %1 张…").arg(App.photos.selectedCount)
                      : qsTr("导出当前筛选结果…")
                enabled: App.filtered.count > 0
                onTriggered: window.openExport()
            }
            PixoraMenuSeparator {}
            PixoraMenuItem {
                icon.source: "qrc:/icons/settings.png"
                icon.width: 14; icon.height: 14
                text: qsTr("设置…")
                onTriggered: settingsDialog.openTab(0)
            }
            PixoraMenuSeparator {}
            PixoraMenuItem {
                icon.source: "qrc:/icons/close.png"
                icon.width: 14; icon.height: 14
                text: qsTr("退出")
                onTriggered: window.close()
            }
        }
        // 视图菜单已删除：缩略图/列表切换在筛选栏右侧，功能重复
        PixoraMenu {
            title: qsTr("审阅")
            PixoraMenuItem {
                icon.source: "qrc:/icons/play.png"
                icon.width: 14; icon.height: 14
                text: App.photos.selectedCount > 0
                      ? qsTr("审阅所选 %1 张照片").arg(App.photos.selectedCount)
                      : qsTr("审阅当前文件夹全部照片")
                onTriggered: window.enterReview()
            }
            // 「审阅当前文件夹全部照片」重复项已删除：上方无选中时即审阅全部
            PixoraMenuItem {
                icon.source: "qrc:/icons/history.png"
                icon.width: 14; icon.height: 14
                text: qsTr("恢复上次审阅进度")
                onTriggered: App.resumeReview()
            }
            PixoraMenuSeparator {}
            PixoraMenuItem {
                icon.source: "qrc:/icons/help.png"
                icon.width: 14; icon.height: 14
                text: qsTr("审阅模式怎么用？")
                onTriggered: reviewHelpDialog.open()
            }
        }
        PixoraMenu {
            title: qsTr("整理")
            PixoraMenuItem {
                icon.source: "qrc:/icons/folder.png"
                icon.width: 14; icon.height: 14
                text: qsTr("按标记分类整理…")
                onTriggered: openOrganize()
            }
            PixoraMenuItem {
                icon.source: "qrc:/icons/history.png"
                icon.width: 14; icon.height: 14
                text: qsTr("查看操作历史")
                onTriggered: historyDialog.open()
            }
        }
        // 帮助菜单精简：「审阅模式说明」与审阅菜单条目重复，仅保留「关于」
        PixoraMenu {
            title: qsTr("帮助")
            PixoraMenuItem {
                icon.source: "qrc:/icons/info.png"
                icon.width: 14; icon.height: 14
                text: qsTr("关于 Pixora")
                onTriggered: settingsDialog.openTab(2)
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ------------------------------------------------------------------
        // 主体
        // ------------------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Rectangle {
                Layout.preferredWidth: theme.panelWidth
                Layout.fillHeight: true
                color: theme.surface
                FolderPanel {
                    anchors.fill: parent
                    onFolderSelected: function(path) { App.navigateFolder(path) }
                    onOpenFolderRequested: nativeFolderDialog.open()
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: theme.border }

            // 中间列表 / 网格
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                FilterBar {
                    id: filterBar
                    Layout.fillWidth: true
                    Layout.preferredHeight: 76
                    viewMode: window.viewMode
                    onViewModeRequested: function(mode) { window.viewMode = mode }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    StackLayout {
                        anchors.fill: parent
                        currentIndex: window.viewMode - 1
                        PhotoList {
                            onPhotoClicked: function(row, modifiers) { window.handlePhotoClick(row, modifiers) }
                            onPhotoDoubleClicked: function(row) { window.handlePhotoDoubleClick(row) }
                        }
                        PhotoGrid {
                            onPhotoClicked: function(row, modifiers) { window.handlePhotoClick(row, modifiers) }
                            onPhotoDoubleClicked: function(row) { window.handlePhotoDoubleClick(row) }
                        }
                    }

                    BusyIndicator {
                        anchors.centerIn: parent
                        running: App.scanning
                        visible: App.scanning
                        width: 56
                        height: 56
                    }

                    // 缩略图解码进度浮条：普通照片先生成，RAW 大文件在后台慢慢补齐
                    Rectangle {
                        id: decodeProgressPill
                        visible: App.pendingImageTasks > 0 && !App.scanning
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        anchors.leftMargin: 18
                        anchors.bottomMargin: 18
                        width: decodeProgressRow.implicitWidth + 24
                        height: 34
                        radius: 17
                        color: theme.surface
                        border.width: 1
                        border.color: theme.borderStrong
                        opacity: 0.96

                        RowLayout {
                            id: decodeProgressRow
                            anchors.centerIn: parent
                            spacing: 8
                            BusyIndicator {
                                Layout.preferredWidth: 16
                                Layout.preferredHeight: 16
                                running: decodeProgressPill.visible
                            }
                            Label {
                                text: qsTr("正在生成缩略图 · 剩余 %1 张").arg(App.pendingImageTasks)
                                color: theme.textSub
                                font.pixelSize: 11
                            }
                        }
                    }

                    // 空状态 / 拖拽引导
                    Item {
                        anchors.fill: parent
                        visible: App.photos.count === 0 && !App.scanning

                        ColumnLayout {
                            anchors.centerIn: parent
                            width: Math.min(parent.width - 80, 620)
                            spacing: 10

                            Image {
                                Layout.alignment: Qt.AlignHCenter
                                source: "qrc:/images/AppIcon.png"
                                Layout.preferredWidth: 76
                                Layout.preferredHeight: 76
                                fillMode: Image.PreserveAspectFit
                                opacity: 0.95
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: App.currentFolder === ""
                                      ? qsTr("把照片文件夹拖进窗口")
                                      : qsTr("这个文件夹里没有支持的照片")
                                color: theme.text
                                font.pixelSize: 20
                                font.bold: true
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: App.currentFolder === ""
                                      ? qsTr("点击下方按钮选择照片文件夹")
                                      : qsTr("换一个文件夹，或把照片 / 文件夹拖进来")
                                color: theme.textSub
                                font.pixelSize: 12
                            }
                            Button {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.preferredWidth: 160
                                Layout.preferredHeight: 40
                                text: qsTr("选择照片文件夹")
                                onClicked: nativeFolderDialog.open()
                                background: Rectangle {
                                    radius: 10
                                    // 强调色统一为纯色：同一个颜色只表示一件事（color.md）
                                    color: parent.hovered ? theme.accentHover : theme.accent
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: theme.onAccent
                                    font.pixelSize: 13
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }

                    // 筛选后为空
                    Item {
                        anchors.fill: parent
                        visible: App.photos.count > 0 && App.filtered.count === 0 && !App.scanning
                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 8
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: qsTr("没有符合当前筛选条件的照片")
                                color: theme.textSub
                                font.pixelSize: 14
                            }
                            Button {
                                Layout.alignment: Qt.AlignHCenter
                                text: qsTr("重置筛选")
                                onClicked: filterBar.resetAll()
                                background: Rectangle { radius: 8; color: theme.surfaceLight }
                                contentItem: Text {
                                    text: parent.text
                                    color: theme.text
                                    font.pixelSize: 12
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    padding: 10
                                }
                            }
                        }
                    }

                    // 选中后的批量操作浮条
                    Rectangle {
                        id: selectionBar
                        visible: App.photos.selectedCount > 0 && !App.review.active
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 18
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: selectionRow.implicitWidth + 28
                        height: 52
                        radius: 26
                        color: theme.surface
                        border.width: 1
                        border.color: theme.borderStrong

                        RowLayout {
                            id: selectionRow
                            anchors.centerIn: parent
                            spacing: 6

                            Label {
                                text: qsTr("已选 %1 张").arg(App.photos.selectedCount)
                                color: theme.text
                                font.pixelSize: 12
                                font.bold: true
                                leftPadding: 6
                                rightPadding: 6
                            }

                            Button {
                                text: qsTr("评级")
                                Layout.preferredHeight: 34
                                onClicked: ratingMenu.open()
                                background: Rectangle {
                                    radius: 17
                                    color: parent.hovered ? theme.surfaceHover : theme.surfaceLight
                                }
                                contentItem: Row {
                                    spacing: 6
                                    leftPadding: 12
                                    rightPadding: 12
                                    PixoraIcon { name: "star-filled"; size: 12; anchors.verticalCenter: parent.verticalCenter }
                                    Text {
                                        text: qsTr("评级")
                                        color: theme.text
                                        font.pixelSize: 11
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                PixoraMenu {
                                    id: ratingMenu
                                    PixoraMenuItem { text: qsTr("5 星"); onTriggered: App.photos.setRatingForSelection(5) }
                                    PixoraMenuItem { text: qsTr("4 星"); onTriggered: App.photos.setRatingForSelection(4) }
                                    PixoraMenuItem { text: qsTr("3 星"); onTriggered: App.photos.setRatingForSelection(3) }
                                    PixoraMenuItem { text: qsTr("2 星"); onTriggered: App.photos.setRatingForSelection(2) }
                                    PixoraMenuItem { text: qsTr("1 星"); onTriggered: App.photos.setRatingForSelection(1) }
                                    PixoraMenuSeparator {}
                                    PixoraMenuItem { text: qsTr("取消评级"); onTriggered: App.photos.setRatingForSelection(0) }
                                }
                            }

                            Button {
                                text: qsTr("颜色")
                                Layout.preferredHeight: 34
                                onClicked: labelMenu.open()
                                background: Rectangle {
                                    radius: 17
                                    color: parent.hovered ? theme.surfaceHover : theme.surfaceLight
                                }
                                contentItem: Row {
                                    spacing: 6
                                    leftPadding: 12
                                    rightPadding: 12
                                    // 颜色入口标识：三个纯色点，不用渐变（渐变会让「一个颜色=一件事」失效）
                                    Row {
                                        spacing: 2
                                        anchors.verticalCenter: parent.verticalCenter
                                        Repeater {
                                            model: [1, 3, 5]
                                            delegate: Rectangle {
                                                required property int modelData
                                                width: 5; height: 5; radius: 2.5
                                                color: theme.labelColors[modelData]
                                            }
                                        }
                                    }
                                    Text {
                                        text: qsTr("颜色")
                                        color: theme.text
                                        font.pixelSize: 11
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                PixoraMenu {
                                    id: labelMenu
                                    PixoraColorMenuItem { text: qsTr("红色"); dotColor: theme.labelColors[1]; onTriggered: App.photos.setColorForSelection(1) }
                                    PixoraColorMenuItem { text: qsTr("橙色"); dotColor: theme.labelColors[2]; onTriggered: App.photos.setColorForSelection(2) }
                                    PixoraColorMenuItem { text: qsTr("黄色"); dotColor: theme.labelColors[3]; onTriggered: App.photos.setColorForSelection(3) }
                                    PixoraColorMenuItem { text: qsTr("绿色"); dotColor: theme.labelColors[4]; onTriggered: App.photos.setColorForSelection(4) }
                                    PixoraColorMenuItem { text: qsTr("蓝色"); dotColor: theme.labelColors[5]; onTriggered: App.photos.setColorForSelection(5) }
                                    PixoraColorMenuItem { text: qsTr("紫色"); dotColor: theme.labelColors[6]; onTriggered: App.photos.setColorForSelection(6) }
                                    PixoraMenuSeparator {}
                                    PixoraMenuItem { text: qsTr("清除标签"); onTriggered: App.photos.setColorForSelection(0) }
                                }
                            }

                            Button {
                                text: qsTr("导出")
                                Layout.preferredHeight: theme.controlHeightLarge
                                onClicked: window.openExport()
                                background: Rectangle {
                                    radius: theme.radius
                                    color: parent.hovered ? theme.surfaceHover : theme.surfaceLight
                                }
                                contentItem: Row {
                                    spacing: 6
                                    leftPadding: 12
                                    rightPadding: 12
                                    PixoraGlyph {
                                        glyph: filterBar.icons.exportIcon
                                        color: theme.textSub
                                        width: 13; height: 13
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: qsTr("导出")
                                        color: theme.text
                                        font.pixelSize: theme.fontBody
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("把选中的照片复制到指定文件夹")
                            }

                            Button {
                                text: qsTr("分类整理")
                                Layout.preferredHeight: theme.controlHeightLarge
                                onClicked: window.openOrganize()
                                background: Rectangle {
                                    radius: 17
                                    color: parent.hovered ? theme.surfaceHover : theme.surfaceLight
                                }
                                contentItem: Row {
                                    spacing: 6
                                    leftPadding: 12
                                    rightPadding: 12
                                    PixoraIcon { name: "folder-open"; size: 12; anchors.verticalCenter: parent.verticalCenter; opacity: 0.8 }
                                    Text {
                                        text: qsTr("分类整理")
                                        color: theme.text
                                        font.pixelSize: 11
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                            }

                            Button {
                                text: qsTr("开始审阅")
                                Layout.preferredHeight: 34
                                onClicked: window.enterReview()
                                background: Rectangle {
                                    radius: 17
                                    // 强调色统一为纯色：同一个颜色只表示一件事（color.md）
                                    color: parent.hovered ? theme.accentHover : theme.accent
                                }
                                contentItem: Row {
                                    spacing: 6
                                    leftPadding: 14
                                    rightPadding: 14
                                    PixoraIcon { name: "play-white"; size: 11; anchors.verticalCenter: parent.verticalCenter }
                                    Text {
                                        text: qsTr("开始审阅")
                                        color: theme.onAccent
                                        font.pixelSize: 11
                                        font.bold: true
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                            }

                            Button {
                                Layout.preferredHeight: 34
                                implicitWidth: 34
                                onClicked: App.photos.clearSelection()
                                background: Rectangle {
                                    radius: 17
                                    color: parent.hovered ? theme.surfaceHover : "transparent"
                                }
                                contentItem: PixoraIcon { name: "close"; size: 13; opacity: 0.7 }
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("取消选择")
                            }
                        }
                    }
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: theme.border }

            Rectangle {
                Layout.preferredWidth: theme.previewWidth
                Layout.fillHeight: true
                color: theme.surface
                PreviewPane {
                    anchors.fill: parent
                    photo: window.currentPhoto
                }
            }
        }

        // ------------------------------------------------------------------
        // 状态栏
        // ------------------------------------------------------------------
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: theme.statusHeight
            color: theme.surface

            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: theme.border }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 14
                Label {
                    Layout.fillWidth: true
                    text: App.status
                    color: theme.textMuted
                    font.pixelSize: 10
                    elide: Text.ElideRight
                }
                Label {
                    text: App.platform + " · Pixora " + AppVersion
                    color: theme.textMuted
                    font.pixelSize: 10
                }
            }
        }
    }

    // ------------------------------------------------------------------
    // 审阅模式覆盖层
    // ------------------------------------------------------------------
    Rectangle {
        id: reviewOverlay
        anchors.fill: parent
        visible: App.review.active
        z: 100
        // 覆盖层必须吞掉鼠标事件：Rectangle 本身不接收 hover，
        // 否则左上角主界面的「打开文件夹」Button 仍能收到 ToolTip（Windows 实测）。
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            z: -1
        }
        ReviewMode {
            anchors.fill: parent
            onExited: {
                App.review.exit()
                window.currentPhoto = window.lastSelectedRow >= 0
                                     ? App.photos.photoAt(window.lastSelectedRow) : ({})
            }
            Connections {
                target: App.review
                function onReviewConfirmed(result) {
                    resultDialog.resultData = result
                    resultDialog.open()
                }
            }
        }
    }

    ResultDialog {
        id: resultDialog
        onActionRequested: function(action) {
            if (action === "kept") {
                App.review.close()
                App.photos.selectByReviewState(1)
                App.filtered.setReviewState(1)
            } else if (action === "rejected") {
                App.review.close()
                App.photos.selectByReviewState(2)
                App.filtered.setReviewState(2)
            } else if (action === "organize") {
                App.review.close()
                window.openOrganize()
            } else if (action === "rate") {
                App.review.close()
                App.photos.selectByReviewState(1)
            } else if (action === "label") {
                App.review.close()
                App.photos.selectByReviewState(1)
            } else if (action === "continue") {
                App.review.resume()
            } else if (action === "home") {
                App.review.close()
            }
        }
    }

    OrganizeDialog {
        id: organizeDialog
        onExecuteRequested: function(rule, dir, move, policy) {
            App.organize(rule, dir, move, policy)
        }
    }

    ExportDialog {
        id: exportDialog
        onExportRequested: function(dir, move, policy) {
            App.exportPhotos(dir, move, policy)
        }
    }

    // 系统原生文件夹选择器（macOS NSOpenPanel）：用户亲自选择即授予该目录访问权，
    // 可避免自带路径输入框直接读取「桌面 / 文稿 / 下载」时反复触发 TCC 权限请求。
    FolderDialog {
        id: nativeFolderDialog
        title: qsTr("选择照片文件夹")
        onAccepted: {
            window.currentPhoto = ({})
            window.lastSelectedRow = -1
            App.openFolder(selectedFolder.toString())
        }
    }

    // ------------------------------------------------------------------
    // 设置（统一弹窗：审阅模式 / 协同处理 / 关于与更新）
    // ------------------------------------------------------------------
    Dialog {
        id: settingsDialog
        modal: true
        width: 800
        height: 580
        anchors.centerIn: parent
        padding: 0
        header: PixoraDialogHeader {
            titleText: qsTr("设置")
            onCloseRequested: settingsDialog.close()
        }
        property var ui: PixoraTheme {}
        property var icons: PixoraIcons {}
        property int activeTab: 0
        function openTab(i) { activeTab = i; open() }

        background: Rectangle {
            color: "#141416"
            radius: 18
            border.width: 1
            border.color: "#3C3C42"
        }

        contentItem: RowLayout {
            spacing: 0

            // ===== 左：导航栏 =====
            Rectangle {
                Layout.preferredWidth: 224
                Layout.fillHeight: true
                color: "#0B0B0C"
                radius: 18
                // 只保留左侧圆角视觉：右上角用同色方块盖住
                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 18
                    color: "#0B0B0C"
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 6

                    RowLayout {
                        Layout.bottomMargin: 18
                        spacing: 10
                        Image {
                            source: "qrc:/images/AppIcon.png"
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            fillMode: Image.PreserveAspectFit
                        }
                        ColumnLayout {
                            spacing: 0
                            Label {
                                text: qsTr("城淵镜系列")
                                color: theme.accent
                                font.pixelSize: 9
                                font.bold: true
                                font.letterSpacing: 1.2
                            }
                            Label {
                                text: "Pixora"
                                color: "#F2F2F3"
                                font.pixelSize: 15
                                font.bold: true
                            }
                            Label {
                                text: "v" + AppVersion
                                color: "#8A8A90"
                                font.pixelSize: 11
                            }
                        }
                    }

                    Repeater {
                        model: [
                            { icon: "play",  title: qsTr("审阅模式"),
                              desc: qsTr("末尾行为") },
                            { icon: "grid",  title: qsTr("协同处理"),
                              desc: qsTr("JPG + RAW") },
                            { icon: "info",  title: qsTr("关于与更新"),
                              desc: qsTr("版本 · 更新") },
                            { icon: "settings", title: qsTr("外观"),
                              desc: qsTr("主题色") }
                        ]
                        delegate: Rectangle {
                            id: navItem
                            property bool active: settingsDialog.activeTab === index
                            Layout.fillWidth: true
                            Layout.preferredHeight: 52
                            radius: 10
                            color: navItem.active ? "#1D2740" : (navHover.containsMouse ? "#151C2A" : "transparent")

                            Rectangle {
                                visible: navItem.active
                                width: 3
                                height: 24
                                radius: 2
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                color: theme.accent
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 12
                                spacing: 10
                                PixoraIcon {
                                    name: modelData.icon
                                    size: 15
                                    opacity: navItem.active ? 1.0 : 0.5
                                }
                                ColumnLayout {
                                    spacing: 1
                                    Label {
                                        text: modelData.title
                                        color: navItem.active ? "#F2F2F3" : "#A6A6AB"
                                        font.pixelSize: 13
                                        font.bold: navItem.active
                                    }
                                    Label {
                                        text: modelData.desc
                                        color: "#8A8A90"
                                        font.pixelSize: 10
                                    }
                                }
                            }

                            MouseArea {
                                id: navHover
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: settingsDialog.activeTab = index
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    Label {
                        Layout.leftMargin: 4
                        text: qsTr("原始文件永不修改")
                        color: "#4E5768"
                        font.pixelSize: 10
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                Layout.topMargin: 20
                Layout.bottomMargin: 20
                color: "#26262A"
            }

            // ===== 右：内容区 =====
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 28
                currentIndex: settingsDialog.activeTab

                // ---------- 审阅模式 ----------
                ColumnLayout {
                    spacing: 14

                    Label {
                        text: qsTr("审阅模式")
                        color: theme.accent
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1.2
                    }
                    Label {
                        text: qsTr("标记方式")
                        color: "#F2F2F3"
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("标记方式（可多选）：关闭的方式在审阅中完全不响应。")
                        color: "#A6A6AB"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: [
                                { key: "rightClick", title: qsTr("右键菜单"), desc: qsTr("点击右键选星级/颜色") },
                                { key: "numberPad", title: qsTr("数字键盘"), desc: qsTr("0–5 评级，字母标色") },
                                { key: "bottomBar", title: qsTr("底部工具栏"), desc: qsTr("Dock 工作台，点击星/色标记") }
                            ]
                            delegate: Rectangle {
                                id: methodCard
                                property bool checked: App.reviewMarkMethods.indexOf(modelData.key) >= 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: 62
                                radius: theme.radiusLg
                                color: methodCard.checked ? "#1D2740"
                                     : methodMouse.containsMouse ? "#171E2C" : "#141416"
                                border.width: 1
                                border.color: methodCard.checked ? theme.accent
                                             : methodMouse.containsMouse ? "#333E56" : "#26262A"

                                Rectangle {
                                    width: 16; height: 16; radius: 8
                                    anchors.left: parent.left
                                    anchors.leftMargin: 12
                                    anchors.top: parent.top
                                    anchors.topMargin: 12
                                    color: methodCard.checked ? theme.accent : "transparent"
                                    border.width: 1
                                    border.color: methodCard.checked ? theme.accent : "#3C3C42"
                                    PixoraGlyph {
                                        anchors.centerIn: parent
                                        width: 10; height: 10
                                        glyph: settingsDialog.icons.check
                                        color: theme.onAccent
                                        visible: methodCard.checked
                                    }
                                }
                                Label {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 35
                                    anchors.right: parent.right
                                    anchors.rightMargin: 10
                                    anchors.top: parent.top
                                    anchors.topMargin: 9
                                    text: modelData.title
                                    color: "#F2F2F3"
                                    font.pixelSize: 12
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Label {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 35
                                    anchors.right: parent.right
                                    anchors.rightMargin: 10
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 8
                                    text: modelData.desc
                                    color: "#8A8A90"
                                    font.pixelSize: 10
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                }
                                MouseArea {
                                    id: methodMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: App.toggleReviewMarkMethod(modelData.key)
                                }
                            }
                        }
                    }

                    Label {
                        Layout.topMargin: 6
                        text: qsTr("到达最后一个文件后")
                        color: "#F2F2F3"
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("到达末尾后不再强制停留，按你的习惯继续。")
                        color: "#A6A6AB"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Repeater {
                        model: [
                            { action: 0, title: qsTr("在文件中循环"),
                              desc: qsTr("回到当前文件夹的第一张照片，继续审阅。") },
                            { action: 1, title: qsTr("切换到下一个文件夹"),
                              desc: qsTr("自动打开同级目录中下一个包含照片的文件夹，并继续审阅。") }
                        ]
                        delegate: Rectangle {
                            id: reviewCard
                            property bool selected: App.reviewEndAction === modelData.action
                            property bool hovered: cardHover.containsMouse
                            Layout.fillWidth: true
                            Layout.preferredHeight: 68
                            radius: 12
                            color: reviewCard.selected ? "#26262A"
                                 : reviewCard.hovered ? "#171E2C" : "#141416"
                            border.width: 1
                            border.color: reviewCard.selected ? theme.accent
                                         : reviewCard.hovered ? "#333E56" : "#26262A"

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Rectangle {
                                    width: 18; height: 18; radius: 9
                                    color: reviewCard.selected ? theme.accent : "transparent"
                                    border.width: 1
                                    border.color: reviewCard.selected ? theme.accent : "#3C3C42"
                                    Rectangle {
                                        visible: reviewCard.selected
                                        width: 6; height: 6; radius: 3
                                        anchors.centerIn: parent
                                        color: theme.onAccent
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label {
                                        text: modelData.title
                                        color: "#F2F2F3"
                                        font.pixelSize: 13
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.desc
                                        color: "#A6A6AB"
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }

                            MouseArea {
                                id: cardHover
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: App.reviewEndAction = modelData.action
                            }
                        }
                    }
                    Item { Layout.fillHeight: true }
                }

                // ---------- 协同处理 ----------
                ColumnLayout {
                    spacing: 14

                    Label {
                        text: qsTr("协同处理")
                        color: theme.accent
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1.2
                    }
                    Label {
                        text: qsTr("同名 JPG 与 RAW 视为同一张")
                        color: "#F2F2F3"
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("开启后列表只显示一张（优先 JPG），复制或移动时 RAW 自动同步处理。")
                        color: "#A6A6AB"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Repeater {
                        model: [
                            { value: false, title: qsTr("关闭"),
                              desc: qsTr("JPG 与 RAW 各自独立显示与管理。") },
                            { value: true, title: qsTr("开启"),
                              desc: qsTr("同名 JPG + RAW 成组；预览、评级、整理都以一张照片为单位。") }
                        ]
                        delegate: Rectangle {
                            id: pairCard
                            property bool selected: App.pairProcessing === modelData.value
                            property bool hovered: pairHover.containsMouse
                            Layout.fillWidth: true
                            Layout.preferredHeight: 68
                            radius: 12
                            color: pairCard.selected ? "#26262A"
                                 : pairCard.hovered ? "#171E2C" : "#141416"
                            border.width: 1
                            border.color: pairCard.selected ? theme.accent
                                         : pairCard.hovered ? "#333E56" : "#26262A"

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Rectangle {
                                    width: 18; height: 18; radius: 9
                                    color: pairCard.selected ? theme.accent : "transparent"
                                    border.width: 1
                                    border.color: pairCard.selected ? theme.accent : "#3C3C42"
                                    Rectangle {
                                        visible: pairCard.selected
                                        width: 6; height: 6; radius: 3
                                        anchors.centerIn: parent
                                        color: theme.onAccent
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label {
                                        text: modelData.title
                                        color: "#F2F2F3"
                                        font.pixelSize: 13
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.desc
                                        color: "#A6A6AB"
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }

                            MouseArea {
                                id: pairHover
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: App.pairProcessing = modelData.value
                            }
                        }
                    }

                    // 合并审阅后，星级写入与导出/整理作用于哪些文件
                    Label {
                        visible: App.pairProcessing
                        text: qsTr("星标 / 导出作用文件")
                        color: theme.accent
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1.2
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: App.pairProcessing
                        text: qsTr("成组后一张缩略图对应两份文件。选择星级写入和导出时带上哪些文件。")
                        color: "#A6A6AB"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Repeater {
                        model: [
                            { value: 0, title: qsTr("一起处理（默认）"),
                              desc: qsTr("星标同时写入 JPG 与 RAW；导出、整理同时带上两份文件。") },
                            { value: 1, title: qsTr("仅 JPG"),
                              desc: qsTr("星标只写 JPG；导出、整理只处理 JPG，RAW 留在原文件夹。") },
                            { value: 2, title: qsTr("仅 RAW"),
                              desc: qsTr("星标只写 RAW 的 XMP 边车；导出、整理只处理 RAW，JPG 留在原文件夹。") }
                        ]
                        delegate: Rectangle {
                            id: targetCard
                            visible: App.pairProcessing
                            property bool selected: App.pairTarget === modelData.value
                            property bool hovered: targetHover.containsMouse
                            Layout.fillWidth: true
                            Layout.preferredHeight: 62
                            radius: 12
                            color: targetCard.selected ? "#26262A"
                                 : targetCard.hovered ? "#171E2C" : "#141416"
                            border.width: 1
                            border.color: targetCard.selected ? theme.accent
                                         : targetCard.hovered ? "#333E56" : "#26262A"

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 12
                                Rectangle {
                                    width: 18; height: 18; radius: 9
                                    color: targetCard.selected ? theme.accent : "transparent"
                                    border.width: 1
                                    border.color: targetCard.selected ? theme.accent : "#3C3C42"
                                    Rectangle {
                                        visible: targetCard.selected
                                        width: 6; height: 6; radius: 3
                                        anchors.centerIn: parent
                                        color: theme.onAccent
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label {
                                        text: modelData.title
                                        color: "#F2F2F3"
                                        font.pixelSize: 13
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.desc
                                        color: "#A6A6AB"
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }

                            MouseArea {
                                id: targetHover
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: App.pairTarget = modelData.value
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        radius: 10
                        color: "#131A26"
                        border.width: 1
                        border.color: "#1C1C1F"
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8
                            PixoraIcon { name: "info"; size: 13; opacity: 0.5 }
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("切换后会自动重新加载当前文件夹；RAW 像素数据始终不动，仅按所选范围写 XMP 星标。")
                                color: "#7C879C"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                    Item { Layout.fillHeight: true }
                }

                // ---------- 关于与更新 ----------
                ColumnLayout {
                    spacing: 14

                    Label {
                        text: qsTr("关于与更新")
                        color: theme.accent
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1.2
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        Image {
                            source: "qrc:/images/AppIcon.png"
                            Layout.preferredWidth: 56
                            Layout.preferredHeight: 56
                            fillMode: Image.PreserveAspectFit
                        }
                        ColumnLayout {
                            spacing: 3
                            Label {
                                text: qsTr("城淵镜系列")
                                color: theme.accent
                                font.pixelSize: 10
                                font.bold: true
                                font.letterSpacing: 1.5
                            }
                            Label {
                                text: "Pixora " + AppVersion
                                color: "#F2F2F3"
                                font.pixelSize: 20
                                font.bold: true
                            }
                            Label {
                                text: qsTr("专业照片审阅 · 评级 · 整理")
                                color: "#A6A6AB"
                                font.pixelSize: 12
                            }
                        }
                    }

                    Image {
                        source: "qrc:/images/BrandMark.png"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 110
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#26262A" }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 12
                        color: "#141416"
                        border.width: 1
                        border.color: "#26262A"

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    text: qsTr("软件更新")
                                    color: "#F2F2F3"
                                    font.pixelSize: 13
                                    font.bold: true
                                }
                                Item { Layout.fillWidth: true }
                                Rectangle {
                                    visible: App.updater.updateAvailable
                                    width: 62; height: 20; radius: 10
                                    color: "#243A5E"
                                    Text {
                                        anchors.centerIn: parent
                                        text: qsTr("有新版本")
                                        color: "#8FB0FF"
                                        font.pixelSize: 10
                                    }
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                text: App.updater.status
                                color: App.updater.updateAvailable ? "#8FB0FF" : "#A6A6AB"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }

                            // 主题化进度条（Basic 默认样式是浅色，与深色弹窗不搭）
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 4
                                radius: 2
                                color: "#26262A"
                                visible: App.updater.busy && App.updater.totalBytes > 0
                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    anchors.left: parent.left
                                    width: parent.width
                                         * (App.updater.totalBytes > 0
                                            ? App.updater.downloadedBytes / App.updater.totalBytes : 0)
                                    radius: 2
                                    // 强调色统一为纯色：同一个颜色只表示一件事（color.md）
                                    color: parent.hovered ? theme.accentHover : theme.accent
                                }
                            }

                            ScrollView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                visible: App.updater.updateAvailable && App.updater.releaseNotes.length > 0
                                clip: true
                                TextArea {
                                    readOnly: true
                                    text: App.updater.releaseNotes
                                    color: "#A6A6AB"
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                    background: null
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Button {
                                    Layout.preferredHeight: 34
                                    Layout.preferredWidth: 116
                                    text: qsTr("检查更新")
                                    enabled: !App.updater.busy
                                    onClicked: App.updater.check()
                                    background: Rectangle {
                                        radius: 9
                                        color: parent.enabled
                                               ? (parent.hovered ? "#26262A" : "#1C1C1F") : "#141416"
                                        border.width: 1
                                        border.color: parent.enabled ? "#3C3C42" : "#1C1C1F"
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: parent.enabled ? "#A6A6AB" : "#8A8A90"
                                        font.pixelSize: 12
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                                Button {
                                    Layout.preferredHeight: 34
                                    Layout.fillWidth: true
                                    text: App.updater.hotUpdateReady ? qsTr("重启并完成更新")
                                          : App.updater.updateAvailable ? qsTr("立即更新")
                                          : qsTr("打开发布页")
                                    enabled: !App.updater.busy
                                    onClicked: {
                                        if (App.updater.hotUpdateReady) App.updater.restartToUpdate()
                                        else if (App.updater.updateAvailable) App.updater.downloadAndInstall()
                                        else App.updater.openReleasePage()
                                    }
                                    background: Rectangle {
                                        radius: theme.radius
                                        color: (App.updater.hotUpdateReady || App.updater.updateAvailable)
                                               ? (parent.hovered ? theme.accentHover : theme.accent)
                                               : (parent.hovered ? theme.surfaceHover : theme.surfaceLight)
                                        border.width: 1
                                        border.color: (App.updater.hotUpdateReady || App.updater.updateAvailable)
                                                      ? "transparent" : theme.borderStrong
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: (App.updater.hotUpdateReady || App.updater.updateAvailable)
                                               ? theme.onAccent : theme.textSub
                                        font.pixelSize: 12
                                        font.bold: App.updater.hotUpdateReady || App.updater.updateAvailable
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                    }

                }
                // ---------- 外观 ----------
                ColumnLayout {
                    spacing: 14

                    Label {
                        text: qsTr("外观")
                        color: theme.accent
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1.2
                    }
                    Label {
                        text: qsTr("主题色")
                        color: "#F2F2F3"
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Label {
                        text: qsTr("只改变选中与焦点等强调色，中性灰底板保持不变，避免界面色相干扰照片判断。")
                        color: theme.textSub
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    GridLayout {
                        columns: 5
                        rowSpacing: 10
                        columnSpacing: 10
                        Layout.fillWidth: true
                        Layout.topMargin: 6

                        Repeater {
                            model: [
                                { name: qsTr("冷蓝"), color: "#7AA2FF" },
                                { name: qsTr("青碧"), color: "#4CC9B0" },
                                { name: qsTr("琥珀"), color: "#E5A93B" },
                                { name: qsTr("紫藤"), color: "#A98BFF" },
                                { name: qsTr("玫瑰"), color: "#F2779B" },
                                { name: qsTr("松绿"), color: "#57B87B" },
                                { name: qsTr("天青"), color: "#5BA9E8" },
                                { name: qsTr("珊瑚"), color: "#F08A5D" },
                                { name: qsTr("石墨"), color: "#A6A6AB" },
                                { name: qsTr("靛蓝"), color: "#6C7AE8" }
                            ]
                            delegate: Rectangle {
                                Layout.preferredWidth: 96
                                Layout.preferredHeight: 62
                                radius: theme.radius
                                color: theme.surfaceLight
                                border.width: 1
                                border.color: App.themeAccent === modelData.color ? theme.accent : theme.border
                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.top: parent.top
                                    anchors.topMargin: 10
                                    width: 30; height: 30; radius: 15
                                    color: modelData.color
                                }
                                Label {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 6
                                    text: modelData.name
                                    color: theme.textSub
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: App.themeAccent = modelData.color
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        spacing: 8
                        Label {
                            text: qsTr("自定义")
                            color: theme.textSub
                            font.pixelSize: 12
                        }
                        TextField {
                            id: accentField
                            Layout.preferredWidth: 140
                            text: App.themeAccent
                            color: theme.text
                            font.pixelSize: 12
                            onAccepted: App.themeAccent = text.trimmed()
                            background: Rectangle {
                                radius: theme.radiusSm
                                color: theme.bg
                                border.width: 1
                                border.color: accentField.activeFocus ? theme.accent : theme.borderStrong
                            }
                        }
                        Rectangle {
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: theme.controlHeight
                            radius: theme.radiusSm
                            color: applyAccentMouse.containsMouse ? theme.accentHover : theme.accent
                            Label {
                                anchors.centerIn: parent
                                text: qsTr("应用")
                                color: theme.onAccent
                                font.pixelSize: 12
                                font.bold: true
                            }
                            MouseArea {
                                id: applyAccentMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: App.themeAccent = accentField.text.trimmed()
                            }
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }
        }
    }

    Dialog {
        id: historyDialog
        title: qsTr("操作历史")
        width: 640
        height: 440
        anchors.centerIn: parent
        padding: 0
        header: PixoraDialogHeader {
            titleText: qsTr("操作历史")
            onCloseRequested: historyDialog.close()
        }
        property var ui: PixoraTheme {}
        background: Rectangle {
            color: "#141416"
            radius: 18
            border.width: 1
            border.color: "#3C3C42"
        }
        ListView {
            anchors.fill: parent
            anchors.margins: 14
            clip: true
            model: App.organizeHistory(50)
            delegate: Item {
                width: ListView.view.width
                height: 42
                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Label {
                        text: model.modelData.kind + " · " + model.modelData.target
                        color: historyDialog.ui.text
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                        width: parent.width
                    }
                    Label {
                        text: model.modelData.createdAt + (model.modelData.success ? "" : " · 失败：" + model.modelData.error)
                        color: model.modelData.success ? historyDialog.ui.textSub : historyDialog.ui.danger
                        font.pixelSize: 10
                    }
                }
            }
        }
    }

    Dialog {
        id: reviewHelpDialog
        title: qsTr("审阅模式怎么用")
        width: 540
        height: 470
        anchors.centerIn: parent
        padding: 0
        header: PixoraDialogHeader {
            titleText: qsTr("审阅模式怎么用")
            onCloseRequested: reviewHelpDialog.close()
        }
        property var ui: PixoraTheme {}
        background: Rectangle {
            color: "#141416"
            radius: 18
            border.width: 1
            border.color: "#3C3C42"
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 22
            spacing: 12

            Label { text: qsTr("① 打开照片文件夹"); color: reviewHelpDialog.ui.text; font.pixelSize: 14; font.bold: true }
            Label {
                Layout.fillWidth: true
                text: qsTr("点击左上角「打开文件夹」，或直接把文件夹 / 照片拖进窗口。")
                color: reviewHelpDialog.ui.textSub; font.pixelSize: 12; wrapMode: Text.WordWrap
            }
            Label { text: qsTr("② 进入审阅模式"); color: reviewHelpDialog.ui.text; font.pixelSize: 14; font.bold: true }
            Label {
                Layout.fillWidth: true
                text: qsTr("选中照片后，点击右上角「审阅模式」按钮或左侧边栏的审阅入口；也可以直接按 R。未选中时会审阅当前文件夹全部照片。")
                color: reviewHelpDialog.ui.textSub; font.pixelSize: 12; wrapMode: Text.WordWrap
            }
            Label { text: qsTr("③ 键盘快速操作"); color: reviewHelpDialog.ui.text; font.pixelSize: 14; font.bold: true }
            Label {
                Layout.fillWidth: true
                text: qsTr("← → 上一张 / 下一张    ↑ 剔除    ↓ 保留\nEnter 确认审阅结果    Esc 退出并保留进度\n1–5 设置星级    0 取消星级")
                color: reviewHelpDialog.ui.textSub; font.pixelSize: 12; lineHeight: 1.4; wrapMode: Text.WordWrap
            }
            Label { text: qsTr("④ 到达最后一个文件后"); color: reviewHelpDialog.ui.text; font.pixelSize: 14; font.bold: true }
            Label {
                Layout.fillWidth: true
                text: qsTr("不会强制停在最后一张。可在「设置」中选「在文件中循环」或「切换到下一个文件夹」，按 ⌘, 打开设置。")
                color: reviewHelpDialog.ui.textSub; font.pixelSize: 12; wrapMode: Text.WordWrap
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: reviewHelpDialog.ui.border }
            Label {
                Layout.fillWidth: true
                text: qsTr("剔除只会改变审阅状态，不会删除或修改原始照片。")
                color: reviewHelpDialog.ui.success; font.pixelSize: 11; wrapMode: Text.WordWrap
            }
            Item { Layout.fillHeight: true }
        }
    }

    Popup {
        id: previewPopup
        anchors.centerIn: parent
        width: Math.min(window.width * 0.88, 1320)
        height: Math.min(window.height * 0.9, 920)
        modal: true
        padding: 0
        background: Rectangle { color: "#0A0C10"; radius: 12; border.width: 1; border.color: window.theme.border }

        Item {
            anchors.fill: parent
            anchors.margins: 26

            Image {
                id: popupLowRes
                anchors.fill: parent
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: true
                visible: App.thumbnailVersion >= 0
                         && App.thumbnailUrl(window.currentPhoto.photoId || "") !== ""
                         && popupImage.status !== Image.Ready
                source: App.thumbnailUrl(window.currentPhoto.photoId || "")
            }

            Image {
                id: popupImage
                anchors.fill: parent
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: true
                opacity: status === Image.Ready ? 1.0 : 0.0
                Behavior on opacity { NumberAnimation { duration: 160 } }
                source: {
                    const version = App.thumbnailVersion
                    return App.previewUrl(window.currentPhoto.photoId || "")
                }
            }
        }
        Button {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 10
            width: 32
            height: 32
            onClicked: previewPopup.close()
            z: 5
            background: Rectangle { radius: 16; color: window.theme.surfaceLight }
            contentItem: PixoraIcon { name: "close"; size: 13 }
        }
    }

    Dialog {
        id: errorDialog
        title: qsTr("提示")
        width: 440
        height: 190
        anchors.centerIn: parent
        padding: 0
        header: PixoraDialogHeader {
            titleText: qsTr("提示")
            onCloseRequested: errorDialog.close()
        }
        background: Rectangle {
            color: "#141416"
            radius: 18
            border.width: 1
            border.color: "#3C3C42"
        }
        Label {
            id: errorLabel
            anchors.centerIn: parent
            width: parent.width - 56
            color: window.theme.text
            font.pixelSize: 13
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
        }
    }

    Connections {
        target: App
        function onErrorOccurred(message) {
            errorLabel.text = message
            errorDialog.open()
        }
        function onCurrentFolderChanged() {
            window.currentPhoto = ({})
            window.lastSelectedRow = -1
        }
    }

    // ------------------------------------------------------------------
    // 拖拽导入
    // ------------------------------------------------------------------
    DropArea {
        id: dropArea
        anchors.fill: parent
        z: 200
        enabled: !App.review.active
        onEntered: function(drag) { window.dropActive = true }
        onExited: window.dropActive = false
        onDropped: function(drop) {
            window.dropActive = false
            const urls = drop.urls
            let paths = []
            for (let i = 0; i < urls.length; ++i) {
                let s = urls[i].toString()
                if (s.indexOf("file://") === 0) {
                    s = s.substring(7)
                    if (s.indexOf("localhost/") === 0) s = s.substring(9)
                    paths.push(decodeURIComponent(s))
                }
            }
            if (paths.length > 0) App.importDroppedPaths(paths)
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: window.dropActive
        z: 201
        color: "#CC0A0D14"
        border.width: 2
        border.color: window.theme.accent

        Column {
            anchors.centerIn: parent
            spacing: 10
            Image {
                anchors.horizontalCenter: parent.horizontalCenter
                source: "qrc:/images/AppIcon.png"
                width: 84; height: 84
                fillMode: Image.PreserveAspectFit
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("松开即可导入")
                color: window.theme.text
                font.pixelSize: 22
                font.bold: true
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("支持照片文件夹，或直接拖入照片文件")
                color: window.theme.textSub
                font.pixelSize: 12
            }
        }
    }

    // ------------------------------------------------------------------
    // 交互函数
    // ------------------------------------------------------------------
    readonly property bool ratingShortcutEnabled:
        !filterBar.searchFocused && !App.review.active
        && currentPhoto && (currentPhoto.photoId || "") !== ""

    function applyRatingShortcut(value) {
        const id = currentPhoto.photoId
        const row = App.photos.rowForId(id)
        if (row < 0) return
        App.photos.setRatingForRow(row, value)
        window.currentPhoto = App.photos.photoAt(row)
    }

    function handlePhotoClick(proxyRow, modifiers) {
        const info = App.filtered.photoAt(proxyRow)
        if (!info.photoId) return
        const sourceRow = info.sourceRow
        if (modifiers & Qt.ControlModifier || modifiers & Qt.ShiftModifier) {
            App.photos.toggleSelection(sourceRow)
            window.lastSelectedRow = sourceRow
        } else {
            // 再次点击已选中的图片：取消选中（保留预览）
            if (App.photos.isSelected(sourceRow)) {
                App.photos.clearSelection()
                window.lastSelectedRow = -1
            } else {
                App.photos.clearSelection()
                App.photos.toggleSelection(sourceRow)
                window.lastSelectedRow = sourceRow
            }
        }
        window.currentPhoto = App.photos.photoAt(sourceRow)
    }

    function handlePhotoDoubleClick(proxyRow) {
        const info = App.filtered.photoAt(proxyRow)
        if (!info.photoId) return
        const sourceRow = info.sourceRow
        window.lastSelectedRow = sourceRow
        window.currentPhoto = App.photos.photoAt(sourceRow)
        previewPopup.open()
    }

    function enterReview() {
        if (App.photos.selectedIds().length > 0) {
            App.enterReview(App.photos.selectedIds())
        } else if (App.photos.count > 0) {
            App.enterReviewAll()
        } else if (App.review.canResume) {
            App.resumeReview()
        } else {
            errorLabel.text = qsTr("请先打开一个照片文件夹")
            errorDialog.open()
        }
    }

    function openOrganize() {
        if (App.photos.selectedCount === 0) {
            errorLabel.text = qsTr("请先选择要整理的照片")
            errorDialog.open()
            return
        }
        organizeDialog.targetDir = App.currentFolder ? App.currentFolder + "/整理结果" : ""
        organizeDialog.open()
        organizeDialog.refreshPreview()
    }

    // 导出：数据源 = 已选中 → 否则当前筛选结果（AppController 内部判定）。
    // 默认目标放在当前文件夹下的「导出结果」，用户可改。
    function openSettingsReview() { settingsDialog.openTab(0) }

    function openExport() {
        if (App.filtered.count === 0) {
            errorLabel.text = qsTr("当前没有可导出的照片")
            errorDialog.open()
            return
        }
        exportDialog.openWith(App.currentFolder ? App.currentFolder + "/导出结果" : "")
    }

    // 全局快捷键
    Shortcut { sequence: "Ctrl+O"; onActivated: nativeFolderDialog.open() }
    Shortcut { sequence: "Ctrl+,"; onActivated: settingsDialog.open() }
    Shortcut { sequence: "Ctrl+F"; onActivated: filterBar.focusSearch() }
    Shortcut {
        sequence: "Ctrl+A"
        enabled: !filterBar.searchFocused && !App.review.active
        onActivated: App.photos.selectAll()
    }
    Shortcut {
        sequence: "Esc"
        enabled: !App.review.active && !filterBar.searchFocused
                 && App.photos.selectedCount > 0
        onActivated: {
            App.photos.clearSelection()
            window.currentPhoto = ({})
        }
    }
    Shortcut { sequence: "Ctrl+1"; onActivated: viewMode = 1 }
    Shortcut { sequence: "Ctrl+2"; onActivated: viewMode = 2 }
    Shortcut {
        sequence: "R"
        enabled: !filterBar.searchFocused && !App.review.active
        onActivated: window.enterReview()
    }

    // 数字键 1–5 标星、0 清除（主界面预览；审阅模式内另有独立处理）
    Shortcut { sequence: "1"; enabled: ratingShortcutEnabled; onActivated: applyRatingShortcut(1) }
    Shortcut { sequence: "2"; enabled: ratingShortcutEnabled; onActivated: applyRatingShortcut(2) }
    Shortcut { sequence: "3"; enabled: ratingShortcutEnabled; onActivated: applyRatingShortcut(3) }
    Shortcut { sequence: "4"; enabled: ratingShortcutEnabled; onActivated: applyRatingShortcut(4) }
    Shortcut { sequence: "5"; enabled: ratingShortcutEnabled; onActivated: applyRatingShortcut(5) }
    Shortcut { sequence: "0"; enabled: ratingShortcutEnabled; onActivated: applyRatingShortcut(0) }
}
