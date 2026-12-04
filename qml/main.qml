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

    // ------------------------------------------------------------------
    // 深色菜单样式（与界面同一配色体系，避免系统栏/菜单割裂）
    // ------------------------------------------------------------------
    component PixoraMenu: Menu {
        width: 232
        padding: 7
        background: Rectangle {
            color: "#161B25"
            radius: 12
            border.width: 1
            border.color: "#323B52"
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
                   ? (pixMenuItem.highlighted ? "#F2F5FB" : "#BFC8DA")
                   : "#5E6779"
            font.pixelSize: 12
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 7
            color: pixMenuItem.highlighted && pixMenuItem.enabled ? "#26304A" : "transparent"
            // 悬停左侧强调条
            Rectangle {
                visible: pixMenuItem.highlighted && pixMenuItem.enabled
                width: 2
                height: parent.height - 12
                radius: 1
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 4
                color: "#6C8CFF"
            }
        }
    }
    // 弹窗底部按钮：统一深色主题（替代 Basic 风格的浅色默认按钮行）
    // 背景 transparent：跟随弹窗自身深色背景，消除底部白色条带
    component PixoraDialogFooter: DialogButtonBox {
        alignment: Qt.AlignRight
        topPadding: 14
        bottomPadding: 16
        rightPadding: 20
        leftPadding: 20
        spacing: 10
        background: Rectangle { color: "transparent" }
        delegate: Button {
            id: dlgButton
            height: 34
            implicitWidth: Math.max(88, implicitContentWidth + 32)
            background: Rectangle {
                radius: 9
                color: dlgButton.highlighted
                       ? (dlgButton.hovered ? "#7E9BFF" : "#6C8CFF")
                       : (dlgButton.hovered ? "#252D3E" : "#1B2230")
                border.width: dlgButton.highlighted ? 0 : 1
                border.color: "#2E3A52"
            }
            contentItem: Text {
                text: dlgButton.text
                color: dlgButton.highlighted ? "#FFFFFF" : "#D6DEEA"
                font.pixelSize: 12
                font.bold: dlgButton.highlighted
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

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
                color: "#232C3E"
            }
        }
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 22
            anchors.verticalCenter: parent.verticalCenter
            text: headerRoot.titleText
            color: "#EEF2FA"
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
                color: parent.hovered ? "#2A3346" : "transparent"
                border.width: 1
                border.color: parent.hovered ? "#3A465E" : "transparent"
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

    // 工具栏按钮：v1.4.5 恢复顶部工具栏时统一使用，风格与深色主题一致
    component ToolBarButton: Button {
        id: tbBtn
        implicitHeight: 34
        implicitWidth: 40
        property string iconName: ""
        background: Rectangle {
            radius: 8
            color: tbBtn.checked ? "#26345E" : (tbBtn.hovered ? theme.surfaceHover : "transparent")
        }
        contentItem: Row {
            spacing: 6
            leftPadding: 11
            rightPadding: 11
            PixoraIcon {
                visible: tbBtn.iconName !== ""
                name: tbBtn.iconName
                size: 14
                anchors.verticalCenter: parent.verticalCenter
                opacity: tbBtn.enabled ? 0.9 : 0.4
            }
            Label {
                text: tbBtn.text
                visible: text !== ""
                color: tbBtn.enabled ? (tbBtn.checked ? "#EEF2FA" : theme.text) : "#5E6779"
                font.pixelSize: 12
                anchors.verticalCenter: parent.verticalCenter
            }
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
        background: Rectangle {
            color: "#141821"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.border }
        }
        delegate: MenuBarItem {
            id: barItem
            height: 26
            leftPadding: 10
            rightPadding: 10
            contentItem: Text {
                text: barItem.text
                color: barItem.highlighted ? "#EEF2FA" : "#AEB8CC"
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

    // ------------------------------------------------------------------
    // 顶部工具栏（v1.4.5 恢复：v1.1.0 起被移除，操作分散在菜单/筛选栏/底部浮条）
    // 只放高频操作 + 视图切换；筛选条件仍由下方筛选栏承担，避免重复。
    // ------------------------------------------------------------------
    header: Rectangle {
        width: window.width
        height: 46
        color: theme.surface
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.border }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 4

            ToolBarButton {
                text: qsTr("打开文件夹")
                iconName: "folder-open"
                ToolTip.visible: hovered
                ToolTip.text: qsTr("打开照片文件夹")
                onClicked: nativeFolderDialog.open()
            }
            ToolBarButton {
                iconName: "refresh"
                ToolTip.visible: hovered
                ToolTip.text: qsTr("刷新当前文件夹")
                onClicked: App.refresh()
            }
            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 18; color: theme.border; Layout.alignment: Qt.AlignVCenter }

            ToolBarButton {
                iconName: "list"
                checkable: true
                checked: window.viewMode === 1
                ToolTip.visible: hovered
                ToolTip.text: qsTr("列表视图")
                onClicked: window.viewMode = 1
            }
            ToolBarButton {
                iconName: "grid"
                checkable: true
                checked: window.viewMode === 2
                ToolTip.visible: hovered
                ToolTip.text: qsTr("缩略图视图")
                onClicked: window.viewMode = 2
            }
            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 18; color: theme.border; Layout.alignment: Qt.AlignVCenter }

            ToolBarButton {
                text: qsTr("评级")
                iconName: "star-filled"
                enabled: App.photos.selectedCount > 0
                ToolTip.visible: hovered && !enabled
                ToolTip.text: qsTr("请先选择照片")
                onClicked: toolRatingMenu.open()
                Menu {
                    id: toolRatingMenu
                    PixoraMenuItem { text: qsTr("5 星"); onTriggered: App.photos.setRatingForSelection(5) }
                    PixoraMenuItem { text: qsTr("4 星"); onTriggered: App.photos.setRatingForSelection(4) }
                    PixoraMenuItem { text: qsTr("3 星"); onTriggered: App.photos.setRatingForSelection(3) }
                    PixoraMenuItem { text: qsTr("2 星"); onTriggered: App.photos.setRatingForSelection(2) }
                    PixoraMenuItem { text: qsTr("1 星"); onTriggered: App.photos.setRatingForSelection(1) }
                    PixoraMenuItem { text: qsTr("取消评级"); onTriggered: App.photos.setRatingForSelection(0) }
                }
            }
            ToolBarButton {
                text: qsTr("颜色")
                enabled: App.photos.selectedCount > 0
                onClicked: toolColorMenu.open()
                Menu {
                    id: toolColorMenu
                    PixoraMenuItem { text: qsTr("红色"); onTriggered: App.photos.setColorForSelection(1) }
                    PixoraMenuItem { text: qsTr("橙色"); onTriggered: App.photos.setColorForSelection(2) }
                    PixoraMenuItem { text: qsTr("黄色"); onTriggered: App.photos.setColorForSelection(3) }
                    PixoraMenuItem { text: qsTr("绿色"); onTriggered: App.photos.setColorForSelection(4) }
                    PixoraMenuItem { text: qsTr("蓝色"); onTriggered: App.photos.setColorForSelection(5) }
                    PixoraMenuItem { text: qsTr("紫色"); onTriggered: App.photos.setColorForSelection(6) }
                    PixoraMenuItem { text: qsTr("清除标签"); onTriggered: App.photos.setColorForSelection(0) }
                }
            }
            ToolBarButton {
                text: qsTr("分类整理")
                iconName: "folder-open"
                onClicked: window.openOrganize()
            }
            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 18; color: theme.border; Layout.alignment: Qt.AlignVCenter }

            ToolBarButton {
                text: qsTr("开始审阅")
                iconName: "play"
                onClicked: window.enterReview()
            }
            ToolBarButton {
                iconName: "history"
                ToolTip.visible: hovered
                ToolTip.text: qsTr("恢复上次审阅进度")
                onClicked: App.resumeReview()
            }

            Item { Layout.fillWidth: true }

            ToolBarButton {
                iconName: "settings"
                ToolTip.visible: hovered
                ToolTip.text: qsTr("设置")
                onClicked: settingsDialog.openTab(0)
            }
            ToolBarButton {
                iconName: "info"
                ToolTip.visible: hovered
                ToolTip.text: qsTr("关于 Pixora")
                onClicked: settingsDialog.openTab(2)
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

                        TextField {
                            id: searchField
                            Layout.preferredWidth: 190
                            Layout.preferredHeight: 32
                            placeholderText: qsTr("搜索文件名 / 路径")
                            color: theme.text
                            font.pixelSize: 12
                            selectByMouse: true
                            leftPadding: 30
                            rightPadding: 10
                            onTextChanged: App.filtered.setSearchText(text)
                            background: Rectangle {
                                radius: 16
                                color: theme.surfaceLight
                                border.width: 1
                                border.color: searchField.activeFocus ? theme.accent : theme.border
                                PixoraIcon {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    name: "search"
                                    size: 14
                                    opacity: 0.7
                                }
                            }
                        }

                        PixoraComboBox {
                            id: ratingFilter
                            Layout.preferredWidth: 96
                            model: [qsTr("全部星级"), "★", "★★", "★★★", "★★★★", "★★★★★"]
                            onActivated: function(index) { App.filtered.setMinRating(index) }
                            // 双向同步：筛选状态在别处被程序性修改时，下拉框显示跟随
                            Connections {
                                target: App.filtered
                                function onFilterChanged() {
                                    if (ratingFilter.currentIndex !== App.filtered.minRating)
                                        ratingFilter.currentIndex = App.filtered.minRating
                                }
                            }
                        }
                        PixoraComboBox {
                            id: colorFilter
                            Layout.preferredWidth: 88
                            model: [qsTr("全部颜色"), qsTr("红"), qsTr("橙"), qsTr("黄"), qsTr("绿"), qsTr("蓝"), qsTr("紫")]
                            onActivated: function(index) { App.filtered.setColorLabel(index) }
                            Connections {
                                target: App.filtered
                                function onFilterChanged() {
                                    if (colorFilter.currentIndex !== App.filtered.colorLabel)
                                        colorFilter.currentIndex = App.filtered.colorLabel
                                }
                            }
                        }
                        PixoraComboBox {
                            id: reviewStateFilter
                            Layout.preferredWidth: 88
                            model: [qsTr("全部状态"), qsTr("待审"), qsTr("保留"), qsTr("剔除")]
                            onActivated: function(index) { App.filtered.setReviewState(index - 1) }
                            Connections {
                                target: App.filtered
                                function onFilterChanged() {
                                    if (reviewStateFilter.currentIndex !== App.filtered.reviewState + 1)
                                        reviewStateFilter.currentIndex = App.filtered.reviewState + 1
                                }
                            }
                        }
                        PixoraComboBox {
                            id: sortCombo
                            Layout.preferredWidth: 94
                            model: [qsTr("文件名"), qsTr("大小"), qsTr("时间"), qsTr("尺寸"), qsTr("星级"), qsTr("拍摄")]
                            onActivated: function(index) { App.filtered.setSortKey(index) }
                            Connections {
                                target: App.filtered
                                function onSortChanged() {
                                    if (sortCombo.currentIndex !== App.filtered.sortKey)
                                        sortCombo.currentIndex = App.filtered.sortKey
                                }
                            }
                        }
                        Button {
                            text: qsTr("清除")
                            Layout.preferredHeight: 32
                            onClicked: {
                                searchField.text = ""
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

                        Rectangle {
                            Layout.preferredWidth: 66
                            Layout.preferredHeight: 30
                            radius: 8
                            color: theme.surfaceLight
                            border.width: 1
                            border.color: theme.border

                            Row {
                                anchors.fill: parent
                                anchors.margins: 2
                                spacing: 2
                                Button {
                                    width: 30; height: 24
                                    checkable: true
                                    checked: window.viewMode === 2
                                    onClicked: window.viewMode = 2
                                    background: Rectangle {
                                        radius: 6
                                        color: parent.checked ? theme.accentSoft : "transparent"
                                    }
                                    contentItem: PixoraIcon {
                                        name: "grid"; size: 14
                                        opacity: parent.checked ? 1.0 : 0.5
                                        anchors.centerIn: parent
                                    }
                                }
                                Button {
                                    width: 30; height: 24
                                    checkable: true
                                    checked: window.viewMode === 1
                                    onClicked: window.viewMode = 1
                                    background: Rectangle {
                                        radius: 6
                                        color: parent.checked ? theme.accentSoft : "transparent"
                                    }
                                    contentItem: PixoraIcon {
                                        name: "list"; size: 14
                                        opacity: parent.checked ? 1.0 : 0.5
                                        anchors.centerIn: parent
                                    }
                                }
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
                                Menu {
                                    id: ratingMenu
                                    PixoraMenuItem { text: qsTr("5 星"); onTriggered: App.photos.setRatingForSelection(5) }
                                    PixoraMenuItem { text: qsTr("4 星"); onTriggered: App.photos.setRatingForSelection(4) }
                                    PixoraMenuItem { text: qsTr("3 星"); onTriggered: App.photos.setRatingForSelection(3) }
                                    PixoraMenuItem { text: qsTr("2 星"); onTriggered: App.photos.setRatingForSelection(2) }
                                    PixoraMenuItem { text: qsTr("1 星"); onTriggered: App.photos.setRatingForSelection(1) }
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
                                    Rectangle {
                                        width: 11; height: 11; radius: 5.5
                                        anchors.verticalCenter: parent.verticalCenter
                                        gradient: Gradient {
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0.0; color: "#F87171" }
                                            GradientStop { position: 0.5; color: "#FBBF24" }
                                            GradientStop { position: 1.0; color: "#38BDF8" }
                                        }
                                    }
                                    Text {
                                        text: qsTr("颜色")
                                        color: theme.text
                                        font.pixelSize: 11
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                Menu {
                                    id: labelMenu
                                    PixoraMenuItem { text: qsTr("红色"); onTriggered: App.photos.setColorForSelection(1) }
                                    PixoraMenuItem { text: qsTr("橙色"); onTriggered: App.photos.setColorForSelection(2) }
                                    PixoraMenuItem { text: qsTr("黄色"); onTriggered: App.photos.setColorForSelection(3) }
                                    PixoraMenuItem { text: qsTr("绿色"); onTriggered: App.photos.setColorForSelection(4) }
                                    PixoraMenuItem { text: qsTr("蓝色"); onTriggered: App.photos.setColorForSelection(5) }
                                    PixoraMenuItem { text: qsTr("紫色"); onTriggered: App.photos.setColorForSelection(6) }
                                    PixoraMenuItem { text: qsTr("清除标签"); onTriggered: App.photos.setColorForSelection(0) }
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
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0.0; color: "#7C5CFF" }
                                        GradientStop { position: 1.0; color: "#22D3EE" }
                                    }
                                }
                                contentItem: Row {
                                    spacing: 6
                                    leftPadding: 14
                                    rightPadding: 14
                                    PixoraIcon { name: "play-white"; size: 11; anchors.verticalCenter: parent.verticalCenter }
                                    Text {
                                        text: qsTr("开始审阅")
                                        color: "#FFFFFF"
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
        footer: PixoraDialogFooter {
            Button {
                text: qsTr("关 闭")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        property var ui: PixoraTheme {}
        property int activeTab: 0
        function openTab(i) { activeTab = i; open() }

        background: Rectangle {
            color: "#121822"
            radius: 18
            border.width: 1
            border.color: "#2E3A52"
        }

        contentItem: RowLayout {
            spacing: 0

            // ===== 左：导航栏 =====
            Rectangle {
                Layout.preferredWidth: 224
                Layout.fillHeight: true
                color: "#0E1420"
                radius: 18
                // 只保留左侧圆角视觉：右上角用同色方块盖住
                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 18
                    color: "#0E1420"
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
                                text: "Pixora"
                                color: "#F2F5FB"
                                font.pixelSize: 15
                                font.bold: true
                            }
                            Label {
                                text: "v" + AppVersion
                                color: "#68748C"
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
                              desc: qsTr("版本 · 更新") }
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
                                color: "#6C8CFF"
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
                                        color: navItem.active ? "#F2F5FB" : "#AEB8CC"
                                        font.pixelSize: 13
                                        font.bold: navItem.active
                                    }
                                    Label {
                                        text: modelData.desc
                                        color: "#5E6779"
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
                color: "#232C3E"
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
                        color: "#6C8CFF"
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1.2
                    }
                    Label {
                        text: qsTr("到达最后一个文件后")
                        color: "#F2F5FB"
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("到达末尾后不再强制停留，按你的习惯继续。")
                        color: "#8B96AC"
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
                            color: reviewCard.selected ? "#1B2540"
                                 : reviewCard.hovered ? "#171E2C" : "#141A26"
                            border.width: 1
                            border.color: reviewCard.selected ? "#4F6FE0"
                                         : reviewCard.hovered ? "#333E56" : "#232C3E"

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Rectangle {
                                    width: 18; height: 18; radius: 9
                                    color: reviewCard.selected ? "#6C8CFF" : "transparent"
                                    border.width: 1
                                    border.color: reviewCard.selected ? "#6C8CFF" : "#3A465E"
                                    Rectangle {
                                        visible: reviewCard.selected
                                        width: 6; height: 6; radius: 3
                                        anchors.centerIn: parent
                                        color: "#FFFFFF"
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label {
                                        text: modelData.title
                                        color: "#E8EDF7"
                                        font.pixelSize: 13
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.desc
                                        color: "#8B96AC"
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
                        color: "#6C8CFF"
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1.2
                    }
                    Label {
                        text: qsTr("同名 JPG 与 RAW 视为同一张")
                        color: "#F2F5FB"
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("开启后列表只显示一张（优先 JPG），复制或移动时 RAW 自动同步处理。")
                        color: "#8B96AC"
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
                            color: pairCard.selected ? "#1B2540"
                                 : pairCard.hovered ? "#171E2C" : "#141A26"
                            border.width: 1
                            border.color: pairCard.selected ? "#4F6FE0"
                                         : pairCard.hovered ? "#333E56" : "#232C3E"

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Rectangle {
                                    width: 18; height: 18; radius: 9
                                    color: pairCard.selected ? "#6C8CFF" : "transparent"
                                    border.width: 1
                                    border.color: pairCard.selected ? "#6C8CFF" : "#3A465E"
                                    Rectangle {
                                        visible: pairCard.selected
                                        width: 6; height: 6; radius: 3
                                        anchors.centerIn: parent
                                        color: "#FFFFFF"
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label {
                                        text: modelData.title
                                        color: "#E8EDF7"
                                        font.pixelSize: 13
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.desc
                                        color: "#8B96AC"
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

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        radius: 10
                        color: "#131A26"
                        border.width: 1
                        border.color: "#20293A"
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8
                            PixoraIcon { name: "info"; size: 13; opacity: 0.5 }
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("切换后会自动重新加载当前文件夹；磁盘上的 RAW 文件始终原样保留。")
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
                        color: "#6C8CFF"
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
                                text: "Pixora " + AppVersion
                                color: "#F2F5FB"
                                font.pixelSize: 20
                                font.bold: true
                            }
                            Label {
                                text: qsTr("专业照片审阅 · 评级 · 整理")
                                color: "#8B96AC"
                                font.pixelSize: 12
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#232C3E" }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 12
                        color: "#141A26"
                        border.width: 1
                        border.color: "#232C3E"

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    text: qsTr("软件更新")
                                    color: "#E8EDF7"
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
                                color: App.updater.updateAvailable ? "#8FB0FF" : "#8B96AC"
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }

                            // 主题化进度条（Basic 默认样式是浅色，与深色弹窗不搭）
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 4
                                radius: 2
                                color: "#232C3E"
                                visible: App.updater.busy && App.updater.totalBytes > 0
                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    anchors.left: parent.left
                                    width: parent.width
                                         * (App.updater.totalBytes > 0
                                            ? App.updater.downloadedBytes / App.updater.totalBytes : 0)
                                    radius: 2
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0.0; color: "#6C8CFF" }
                                        GradientStop { position: 1.0; color: "#22D3EE" }
                                    }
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
                                    color: "#8B96AC"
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
                                               ? (parent.hovered ? "#252D3E" : "#1B2230") : "#141A26"
                                        border.width: 1
                                        border.color: parent.enabled ? "#2E3A52" : "#20293A"
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: parent.enabled ? "#D6DEEA" : "#5E6779"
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
                                        radius: 9
                                        gradient: (App.updater.hotUpdateReady || App.updater.updateAvailable)
                                                  ? grad : null
                                        color: (App.updater.hotUpdateReady || App.updater.updateAvailable)
                                               ? "#6C8CFF" : (parent.hovered ? "#252D3E" : "#1B2230")
                                        border.width: 1
                                        border.color: (App.updater.hotUpdateReady || App.updater.updateAvailable)
                                                      ? "transparent" : "#2E3A52"
                                        Gradient {
                                            id: grad
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0.0; color: "#7C5CFF" }
                                            GradientStop { position: 1.0; color: "#22D3EE" }
                                        }
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        color: (App.updater.hotUpdateReady || App.updater.updateAvailable)
                                               ? "#FFFFFF" : "#D6DEEA"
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
        footer: PixoraDialogFooter {
            Button {
                text: qsTr("关 闭")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        property var ui: PixoraTheme {}
        background: Rectangle {
            color: "#121822"
            radius: 18
            border.width: 1
            border.color: "#2E3A52"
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
        footer: PixoraDialogFooter {
            Button {
                text: qsTr("知道了")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        property var ui: PixoraTheme {}
        background: Rectangle {
            color: "#121822"
            radius: 18
            border.width: 1
            border.color: "#2E3A52"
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
        footer: PixoraDialogFooter {
            Button {
                text: qsTr("好")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        background: Rectangle {
            color: "#121822"
            radius: 18
            border.width: 1
            border.color: "#2E3A52"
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
        !searchField.activeFocus && !App.review.active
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

    // 全局快捷键
    Shortcut { sequence: "Ctrl+O"; onActivated: nativeFolderDialog.open() }
    Shortcut { sequence: "Ctrl+,"; onActivated: settingsDialog.open() }
    Shortcut { sequence: "Ctrl+F"; onActivated: searchField.forceActiveFocus() }
    Shortcut {
        sequence: "Ctrl+A"
        enabled: !searchField.activeFocus && !App.review.active
        onActivated: App.photos.selectAll()
    }
    Shortcut {
        sequence: "Esc"
        enabled: !App.review.active && !searchField.activeFocus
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
        enabled: !searchField.activeFocus && !App.review.active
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
