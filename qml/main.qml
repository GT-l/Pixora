import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2
import QtQuick.Dialogs 6.3
import "components"

ApplicationWindow {
    id: window
    width: 1480
    height: 940
    minimumWidth: 1180
    minimumHeight: 680
    visible: true
    title: qsTr("Pixora — 专业照片审阅与管理")
    color: theme.bg

    property var theme: PixoraTheme {}
    property int viewMode: 2   // 1=列表 2=缩略图
    property var currentPhoto: ({})
    property int lastSelectedRow: -1
    property bool dropActive: false

    // ------------------------------------------------------------------
    // 菜单
    // ------------------------------------------------------------------
    menuBar: MenuBar {
        Menu {
            title: qsTr("文件")
            MenuItem {
                text: qsTr("打开文件夹…")
                icon.source: "qrc:/icons/folder-open.png"
                icon.color: window.theme.textSub
                onTriggered: nativeFolderDialog.open()
            }
            MenuItem {
                text: qsTr("导入文件夹（输入路径）…")
                icon.source: "qrc:/icons/folder.png"
                icon.color: window.theme.textSub
                onTriggered: folderDialog.open()
            }
            MenuItem {
                text: qsTr("刷新")
                icon.source: "qrc:/icons/refresh.png"
                icon.color: window.theme.textSub
                onTriggered: App.refresh()
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("设置…")
                icon.source: "qrc:/icons/settings.png"
                icon.color: window.theme.textSub
                onTriggered: settingsDialog.open()
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("退出")
                icon.source: "qrc:/icons/close.png"
                icon.color: window.theme.textSub
                onTriggered: window.close()
            }
        }
        Menu {
            title: qsTr("视图")
            MenuItem {
                text: qsTr("缩略图视图")
                icon.source: "qrc:/icons/grid.png"
                icon.color: window.theme.textSub
                onTriggered: viewMode = 2
            }
            MenuItem {
                text: qsTr("列表视图")
                icon.source: "qrc:/icons/list.png"
                icon.color: window.theme.textSub
                onTriggered: viewMode = 1
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("在文件管理器中显示")
                icon.source: "qrc:/icons/reveal.png"
                icon.color: window.theme.textSub
                onTriggered: App.revealInFileManager(currentPhoto.path || "")
            }
        }
        Menu {
            title: qsTr("审阅")
            MenuItem {
                text: qsTr("进入审阅模式（所选照片）")
                icon.source: "qrc:/icons/play.png"
                icon.color: window.theme.textSub
                enabled: App.photos.selectedCount > 0
                onTriggered: enterReview()
            }
            MenuItem {
                text: qsTr("审阅当前文件夹全部照片")
                icon.source: "qrc:/icons/play.png"
                icon.color: window.theme.textSub
                onTriggered: App.enterReviewAll()
            }
            MenuItem {
                text: qsTr("恢复上次审阅进度")
                icon.source: "qrc:/icons/history.png"
                icon.color: window.theme.textSub
                onTriggered: App.resumeReview()
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("审阅设置…")
                icon.source: "qrc:/icons/settings.png"
                icon.color: window.theme.textSub
                onTriggered: settingsDialog.open()
            }
            MenuItem {
                text: qsTr("审阅模式怎么用？")
                icon.source: "qrc:/icons/help.png"
                icon.color: window.theme.textSub
                onTriggered: reviewHelpDialog.open()
            }
        }
        Menu {
            title: qsTr("整理")
            MenuItem { text: qsTr("按标记分类整理…"); onTriggered: openOrganize() }
            MenuItem {
                text: qsTr("查看操作历史")
                icon.source: "qrc:/icons/history.png"
                icon.color: window.theme.textSub
                onTriggered: historyDialog.open()
            }
        }
        Menu {
            title: qsTr("帮助")
            MenuItem {
                text: qsTr("审阅模式说明")
                icon.source: "qrc:/icons/help.png"
                icon.color: window.theme.textSub
                onTriggered: reviewHelpDialog.open()
            }
            MenuItem {
                text: qsTr("关于 Pixora")
                icon.source: "qrc:/icons/info.png"
                icon.color: window.theme.textSub
                onTriggered: aboutDialog.open()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ------------------------------------------------------------------
        // 顶部品牌栏
        // ------------------------------------------------------------------
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: theme.toolbarHeight
            color: theme.surface

            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#171B25" }
                GradientStop { position: 0.55; color: "#141821" }
                GradientStop { position: 1.0; color: "#121722" }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                spacing: 12

                Image {
                    source: "qrc:/images/AppIcon.png"
                    Layout.preferredWidth: 38
                    Layout.preferredHeight: 38
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }

                ColumnLayout {
                    spacing: 0
                    Label {
                        text: "Pixora"
                        color: theme.text
                        font.pixelSize: 19
                        font.bold: true
                        font.letterSpacing: 0.4
                    }
                    Label {
                        text: qsTr("照片审阅 · 评级 · 整理")
                        color: theme.textMuted
                        font.pixelSize: 10
                    }
                }

                Item { Layout.fillWidth: true }

                // 搜索
                TextField {
                    id: searchField
                    Layout.preferredWidth: 230
                    Layout.preferredHeight: 34
                    placeholderText: qsTr("搜索文件名 / 路径")
                    color: theme.text
                    font.pixelSize: 12
                    selectByMouse: true
                    leftPadding: 32
                    rightPadding: 12
                    onTextChanged: App.filtered.setSearchText(text)
                    background: Rectangle {
                        radius: 17
                        color: theme.bg
                        border.width: 1
                        border.color: searchField.activeFocus ? theme.accent : theme.border
                        PixoraIcon {
                            anchors.left: parent.left
                            anchors.leftMargin: 11
                            anchors.verticalCenter: parent.verticalCenter
                            name: "search"
                            size: 15
                            opacity: 0.75
                        }
                    }
                }

                // 视图切换
                Rectangle {
                    Layout.preferredWidth: 72
                    Layout.preferredHeight: 34
                    radius: 9
                    color: theme.bg
                    border.width: 1
                    border.color: theme.border

                    Row {
                        anchors.fill: parent
                        anchors.margins: 3
                        spacing: 2

                        Button {
                            width: 31
                            height: 28
                            checkable: true
                            checked: window.viewMode === 2
                            onClicked: window.viewMode = 2
                            background: Rectangle {
                                radius: 7
                                color: parent.checked ? theme.surfaceHover : "transparent"
                            }
                            contentItem: PixoraIcon {
                                name: "grid"
                                size: 15
                                opacity: parent.checked ? 1.0 : 0.5
                            }
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("缩略图视图")
                        }
                        Button {
                            width: 31
                            height: 28
                            checkable: true
                            checked: window.viewMode === 1
                            onClicked: window.viewMode = 1
                            background: Rectangle {
                                radius: 7
                                color: parent.checked ? theme.surfaceHover : "transparent"
                            }
                            contentItem: PixoraIcon {
                                name: "list"
                                size: 15
                                opacity: parent.checked ? 1.0 : 0.5
                            }
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("列表视图")
                        }
                    }
                }

                Button {
                    id: openFolderButton
                    text: qsTr("打开文件夹")
                    Layout.preferredHeight: 34
                    onClicked: nativeFolderDialog.open()
                    background: Rectangle {
                        radius: 9
                        color: openFolderButton.hovered ? theme.surfaceHover : theme.surfaceLight
                        border.width: 1
                        border.color: openFolderButton.hovered ? theme.borderStrong : theme.border
                    }
                    contentItem: Item {
                        implicitWidth: openFolderRow.implicitWidth
                        implicitHeight: openFolderRow.implicitHeight
                        Row {
                            id: openFolderRow
                            anchors.centerIn: parent
                            spacing: 6
                            PixoraIcon { name: "folder-open"; size: 15; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                text: openFolderButton.text
                                color: theme.text
                                font.pixelSize: 12
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                    }
                }

                Button {
                    id: settingsButton
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                    onClicked: settingsDialog.open()
                    background: Rectangle {
                        radius: 9
                        color: settingsButton.hovered ? theme.surfaceHover : "transparent"
                        border.width: 1
                        border.color: settingsButton.hovered ? theme.borderStrong : theme.border
                    }
                    contentItem: PixoraIcon { name: "settings"; size: 16; opacity: settingsButton.hovered ? 1.0 : 0.75 }
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("设置（⌘,）")
                }

                // 核心功能入口：始终可见
                Button {
                    id: reviewCta
                    Layout.preferredHeight: 36
                    onClicked: window.enterReview()
                    background: Rectangle {
                        radius: 10
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: reviewCta.hovered ? "#8A6BFF" : "#7C5CFF" }
                            GradientStop { position: 0.55; color: reviewCta.hovered ? "#74A0FF" : "#5B8CFF" }
                            GradientStop { position: 1.0; color: reviewCta.hovered ? "#3BE0F5" : "#22D3EE" }
                        }
                    }
                    contentItem: Row {
                        spacing: 7
                        anchors.centerIn: parent
                        PixoraIcon { name: "play-white"; size: 12; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: qsTr("审阅模式"); color: "#FFFFFF"; font.pixelSize: 12; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
                    }
                    ToolTip.visible: hovered
                    ToolTip.text: App.photos.selectedCount > 0
                                  ? qsTr("审阅所选 %1 张照片（快捷键 R）").arg(App.photos.selectedCount)
                                  : qsTr("审阅当前文件夹全部照片（快捷键 R）")
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: theme.border
            }
        }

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
                    onReviewRequested: window.enterReview()
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: theme.border }

            // 中间列表 / 网格
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: theme.filterHeight
                    color: theme.bg

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 8

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                Layout.fillWidth: true
                                text: App.currentFolder !== "" ? App.currentFolder : qsTr("尚未打开文件夹")
                                color: theme.text
                                font.pixelSize: 12
                                font.bold: true
                                elide: Text.ElideMiddle
                            }
                            Label {
                                text: qsTr("%1 张照片 · 已选 %2 张")
                                      .arg(App.filtered.count)
                                      .arg(App.photos.selectedCount)
                                color: theme.textMuted
                                font.pixelSize: 10
                            }
                        }

                        PixoraComboBox {
                            id: ratingFilter
                            Layout.preferredWidth: 96
                            model: [qsTr("全部星级"), "★", "★★", "★★★", "★★★★", "★★★★★"]
                            onActivated: function(index) { App.filtered.setMinRating(index) }
                        }
                        PixoraComboBox {
                            id: colorFilter
                            Layout.preferredWidth: 88
                            model: [qsTr("全部颜色"), qsTr("红"), qsTr("橙"), qsTr("黄"), qsTr("绿"), qsTr("蓝"), qsTr("紫")]
                            onActivated: function(index) { App.filtered.setColorLabel(index) }
                        }
                        PixoraComboBox {
                            id: reviewStateFilter
                            Layout.preferredWidth: 88
                            model: [qsTr("全部状态"), qsTr("待审"), qsTr("保留"), qsTr("剔除")]
                            onActivated: function(index) { App.filtered.setReviewState(index - 1) }
                        }
                        PixoraComboBox {
                            id: sortCombo
                            Layout.preferredWidth: 94
                            model: [qsTr("文件名"), qsTr("大小"), qsTr("时间"), qsTr("尺寸"), qsTr("星级"), qsTr("拍摄")]
                            onActivated: function(index) { App.filtered.setSortKey(index) }
                        }
                        Button {
                            text: qsTr("清除")
                            Layout.preferredHeight: 32
                            enabled: App.filtered.active
                            onClicked: {
                                searchField.text = ""
                                ratingFilter.currentIndex = 0
                                colorFilter.currentIndex = 0
                                reviewStateFilter.currentIndex = 0
                                sortCombo.currentIndex = 0
                                App.filtered.clear()
                            }
                            background: Rectangle {
                                radius: theme.radiusSm
                                color: parent.hovered ? theme.surfaceHover : "transparent"
                                border.width: 1
                                border.color: parent.enabled ? theme.border : "transparent"
                            }
                            contentItem: Text {
                                text: parent.text
                                color: parent.enabled ? theme.textSub : theme.textMuted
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
                        width: parent.width
                        height: 1
                        color: theme.border
                    }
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
                                      ? qsTr("也可以点击下方按钮，或直接在路径栏粘贴任意磁盘上的文件夹路径。")
                                      : qsTr("换一个文件夹，或把照片 / 文件夹直接拖到这里。")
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
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0.0; color: "#7C5CFF" }
                                        GradientStop { position: 1.0; color: "#22D3EE" }
                                    }
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: "#FFFFFF"
                                    font.pixelSize: 13
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                            Row {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.topMargin: 6
                                spacing: 6
                                Repeater {
                                    model: ["JPEG", "PNG", "HEIC", "TIFF", "WEBP", "RAW"]
                                    Rectangle {
                                        width: 58; height: 22; radius: 11
                                        color: theme.surfaceLight
                                        border.width: 1
                                        border.color: theme.border
                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData
                                            color: theme.textMuted
                                            font.pixelSize: 9
                                        }
                                    }
                                }
                            }
                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.topMargin: 12
                                Layout.preferredWidth: 430
                                Layout.preferredHeight: 62
                                radius: theme.radius
                                color: theme.surface
                                border.width: 1
                                border.color: theme.border
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 10
                                    PixoraIcon { name: "play"; size: 13 }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Label {
                                            text: qsTr("打开照片后，点击右上角「审阅模式」或按 R")
                                            color: theme.text
                                            font.pixelSize: 11
                                            font.bold: true
                                        }
                                        Label {
                                            text: qsTr("← → 切换 · ↑ 剔除 · ↓ 保留 · Enter 确认 · Esc 退出")
                                            color: theme.textMuted
                                            font.pixelSize: 10
                                        }
                                    }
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
                                text: qsTr("清除筛选")
                                onClicked: {
                                    searchField.text = ""
                                    ratingFilter.currentIndex = 0
                                    colorFilter.currentIndex = 0
                                    reviewStateFilter.currentIndex = 0
                                    App.filtered.clear()
                                }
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
                                contentItem: Text {
                                    text: parent.text
                                    color: theme.text
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    leftPadding: 12
                                    rightPadding: 12
                                }
                                Menu {
                                    id: ratingMenu
                                    MenuItem { text: qsTr("5 星"); onTriggered: App.photos.setRatingForSelection(5) }
                                    MenuItem { text: qsTr("4 星"); onTriggered: App.photos.setRatingForSelection(4) }
                                    MenuItem { text: qsTr("3 星"); onTriggered: App.photos.setRatingForSelection(3) }
                                    MenuItem { text: qsTr("2 星"); onTriggered: App.photos.setRatingForSelection(2) }
                                    MenuItem { text: qsTr("1 星"); onTriggered: App.photos.setRatingForSelection(1) }
                                    MenuItem { text: qsTr("取消评级"); onTriggered: App.photos.setRatingForSelection(0) }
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
                                contentItem: Text {
                                    text: parent.text
                                    color: theme.text
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    leftPadding: 12
                                    rightPadding: 12
                                }
                                Menu {
                                    id: labelMenu
                                    MenuItem { text: qsTr("红色"); onTriggered: App.photos.setColorForSelection(1) }
                                    MenuItem { text: qsTr("橙色"); onTriggered: App.photos.setColorForSelection(2) }
                                    MenuItem { text: qsTr("黄色"); onTriggered: App.photos.setColorForSelection(3) }
                                    MenuItem { text: qsTr("绿色"); onTriggered: App.photos.setColorForSelection(4) }
                                    MenuItem { text: qsTr("蓝色"); onTriggered: App.photos.setColorForSelection(5) }
                                    MenuItem { text: qsTr("紫色"); onTriggered: App.photos.setColorForSelection(6) }
                                    MenuItem { text: qsTr("清除标签"); onTriggered: App.photos.setColorForSelection(0) }
                                }
                            }

                            Button {
                                text: qsTr("分类整理")
                                Layout.preferredHeight: 34
                                onClicked: window.openOrganize()
                                background: Rectangle {
                                    radius: 17
                                    color: parent.hovered ? theme.surfaceHover : theme.surfaceLight
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: theme.text
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    leftPadding: 12
                                    rightPadding: 12
                                }
                            }

                            Button {
                                text: qsTr("开始审阅")
                                Layout.preferredHeight: 34
                                onClicked: window.enterReview()
                                background: Rectangle {
                                    radius: 17
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0.0; color: "#7C5CFF" }
                                        GradientStop { position: 1.0; color: "#22D3EE" }
                                    }
                                }
                                contentItem: Text {
                                    text: parent.text
                                    color: "#FFFFFF"
                                    font.pixelSize: 11
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    leftPadding: 14
                                    rightPadding: 14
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
                    text: qsTr("已选 %1 张").arg(App.photos.selectedCount)
                    color: theme.textMuted
                    font.pixelSize: 10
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

    OpenFolderDialog {
        id: folderDialog
        onFolderAccepted: function(path) {
            window.currentPhoto = ({})
            window.lastSelectedRow = -1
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

    Dialog {
        id: settingsDialog
        title: qsTr("设置")
        width: 560
        height: 380
        anchors.centerIn: parent
        standardButtons: Dialog.Close
        property var ui: PixoraTheme {}

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10

            Label { text: qsTr("审阅模式"); color: settingsDialog.ui.textMuted; font.pixelSize: 10; font.bold: true }
            Label { text: qsTr("到达最后一个文件后"); color: settingsDialog.ui.text; font.pixelSize: 16; font.bold: true }
            Label {
                Layout.fillWidth: true
                text: qsTr("不再强制停留在最后一张。选择你希望审阅继续的方式：")
                color: settingsDialog.ui.textSub
                font.pixelSize: 11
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
                    id: optionCard
                    property bool selected: App.reviewEndAction === modelData.action
                    Layout.fillWidth: true
                    Layout.preferredHeight: 70
                    radius: settingsDialog.ui.radius
                    color: selected ? settingsDialog.ui.accentSoft : settingsDialog.ui.surfaceLight
                    border.width: 1
                    border.color: selected ? settingsDialog.ui.accent : settingsDialog.ui.border

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 12

                        Rectangle {
                            width: 20; height: 20; radius: 10
                            color: optionCard.selected ? settingsDialog.ui.accent : "transparent"
                            border.width: 1
                            border.color: optionCard.selected ? settingsDialog.ui.accent : settingsDialog.ui.borderStrong
                            PixoraIcon {
                                visible: optionCard.selected
                                name: "check-white"
                                size: 12
                                anchors.centerIn: parent
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label { text: modelData.title; color: settingsDialog.ui.text; font.pixelSize: 13; font.bold: true }
                            Label {
                                Layout.fillWidth: true
                                text: modelData.desc
                                color: settingsDialog.ui.textSub
                                font.pixelSize: 10
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: App.reviewEndAction = modelData.action
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                Layout.topMargin: 4
                text: qsTr("设置会立即保存，下次启动仍然生效。")
                color: settingsDialog.ui.textMuted
                font.pixelSize: 10
            }
            Item { Layout.fillHeight: true }
        }
    }

    Dialog {
        id: historyDialog
        title: qsTr("操作历史")
        width: 640
        height: 440
        anchors.centerIn: parent
        standardButtons: Dialog.Close
        property var ui: PixoraTheme {}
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
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Label {
                        text: model.modelData.kind + " · " + model.modelData.target
                        color: historyDialog.ui.text
                        font.pixelSize: 11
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
        standardButtons: Dialog.Close
        property var ui: PixoraTheme {}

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

    Dialog {
        id: aboutDialog
        title: qsTr("关于 Pixora")
        width: 540
        height: 500
        anchors.centerIn: parent
        standardButtons: Dialog.Close
        property var ui: PixoraTheme {}

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 14
                Image {
                    source: "qrc:/images/AppIcon.png"
                    Layout.preferredWidth: 58
                    Layout.preferredHeight: 58
                    fillMode: Image.PreserveAspectFit
                }
                ColumnLayout {
                    spacing: 2
                    Label { text: "Pixora " + AppVersion; font.pixelSize: 22; font.bold: true; color: aboutDialog.ui.text }
                    Label { text: qsTr("跨平台专业照片审阅与管理工具"); color: aboutDialog.ui.textSub; font.pixelSize: 12 }
                    Label { text: qsTr("C++17 · Qt 6 · QML · SQLite"); color: aboutDialog.ui.textMuted; font.pixelSize: 10 }
                }
            }

            Label { text: qsTr("原始照片永不修改；审阅剔除不会删除文件"); color: aboutDialog.ui.success; font.pixelSize: 11 }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: aboutDialog.ui.border }

            Label { text: qsTr("自动更新"); font.pixelSize: 14; font.bold: true; color: aboutDialog.ui.text }
            Label {
                Layout.fillWidth: true
                text: App.updater.status
                color: App.updater.updateAvailable ? aboutDialog.ui.accent : aboutDialog.ui.textSub
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            ProgressBar {
                Layout.fillWidth: true
                visible: App.updater.busy && App.updater.totalBytes > 0
                value: App.updater.totalBytes > 0 ? App.updater.downloadedBytes / App.updater.totalBytes : 0
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: App.updater.updateAvailable && App.updater.releaseNotes.length > 0
                TextArea {
                    readOnly: true
                    text: App.updater.releaseNotes
                    color: aboutDialog.ui.textSub
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }

            Item { Layout.fillHeight: true; visible: !App.updater.updateAvailable }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Button {
                    Layout.fillWidth: true
                    text: qsTr("检查更新")
                    enabled: !App.updater.busy
                    onClicked: App.updater.check()
                }
                Button {
                    Layout.fillWidth: true
                    // 三态：热更新就绪 → 重启并完成更新；有新版本 → 立即更新；否则 → 打开发布页
                    text: App.updater.hotUpdateReady ? qsTr("重启并完成更新")
                          : App.updater.updateAvailable ? qsTr("立即更新")
                          : qsTr("打开发布页")
                    enabled: !App.updater.busy
                    highlighted: App.updater.hotUpdateReady || App.updater.updateAvailable
                    onClicked: {
                        if (App.updater.hotUpdateReady) App.updater.restartToUpdate()
                        else if (App.updater.updateAvailable) App.updater.downloadAndInstall()
                        else App.updater.openReleasePage()
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: App.updater.updateAvailable && !App.updater.hotUpdateReady && !App.updater.hotUpdateSupported
                text: qsTr("当前运行环境不支持自动替换，更新包将打开安装器，请手动完成安装")
                color: aboutDialog.ui.textSub
                font.pixelSize: 10
                wrapMode: Text.WordWrap
            }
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

        Image {
            anchors.fill: parent
            anchors.margins: 26
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            source: App.imageUrl(window.currentPhoto.path || "")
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
        height: 170
        anchors.centerIn: parent
        standardButtons: Dialog.Ok
        Label {
            id: errorLabel
            anchors.centerIn: parent
            width: parent.width - 40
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
    function handlePhotoClick(proxyRow, modifiers) {
        const info = App.filtered.photoAt(proxyRow)
        if (!info.photoId) return
        const sourceRow = info.sourceRow
        if (modifiers & Qt.ControlModifier || modifiers & Qt.ShiftModifier) {
            App.photos.toggleSelection(sourceRow)
        } else {
            App.photos.clearSelection()
            App.photos.toggleSelection(sourceRow)
        }
        window.lastSelectedRow = sourceRow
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

    // 全局快捷键
    Shortcut { sequence: "Ctrl+O"; onActivated: nativeFolderDialog.open() }
    Shortcut { sequence: "Ctrl+,"; onActivated: settingsDialog.open() }
    Shortcut { sequence: "Ctrl+F"; onActivated: searchField.forceActiveFocus() }
    Shortcut {
        sequence: "Ctrl+A"
        enabled: !searchField.activeFocus && !App.review.active
        onActivated: App.photos.selectAll()
    }
    Shortcut { sequence: "Ctrl+1"; onActivated: viewMode = 1 }
    Shortcut { sequence: "Ctrl+2"; onActivated: viewMode = 2 }
    Shortcut {
        sequence: "R"
        enabled: !searchField.activeFocus && !App.review.active
        onActivated: window.enterReview()
    }
}
