import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2
import QtQuick.Dialogs 6.2
import "components"

ApplicationWindow {
    id: window
    width: 1440
    height: 900
    minimumWidth: 980
    minimumHeight: 640
    visible: true
    title: qsTr("Pixora — 专业照片审阅与管理")
    color: theme.bg

    property var theme: PixoraTheme {}
    property int viewMode: 1   // 1=列表 2=缩略图
    property var currentPhoto: ({})
    property int lastSelectedRow: -1

    menuBar: MenuBar {
        Menu {
            title: qsTr("文件")
            MenuItem { text: qsTr("打开文件夹…"); shortcut: "Ctrl+O"; onTriggered: folderDialog.open() }
            MenuItem { text: qsTr("刷新"); onTriggered: App.refresh() }
            MenuSeparator {}
            MenuItem { text: qsTr("退出"); onTriggered: window.close() }
        }
        Menu {
            title: qsTr("视图")
            MenuItem { text: qsTr("列表视图"); onTriggered: viewMode = 1 }
            MenuItem { text: qsTr("缩略图视图"); onTriggered: viewMode = 2 }
            MenuSeparator {}
            MenuItem { text: qsTr("在文件管理器中显示"); onTriggered: App.revealInFileManager(currentPhoto.path || "") }
        }
        Menu {
            title: qsTr("审阅")
            MenuItem {
                text: qsTr("进入审阅模式（所选照片）")
                enabled: App.photos && App.photos.selectedIds().length > 0
                onTriggered: enterReview()
            }
            MenuItem { text: qsTr("审阅当前文件夹全部照片"); onTriggered: App.enterReviewAll() }
            MenuItem { text: qsTr("恢复上次审阅进度"); onTriggered: App.resumeReview() }
        }
        Menu {
            title: qsTr("整理")
            MenuItem { text: qsTr("按标记分类整理…"); onTriggered: openOrganize() }
            MenuItem { text: qsTr("查看操作历史"); onTriggered: historyDialog.open() }
        }
        Menu {
            title: qsTr("帮助")
            MenuItem { text: qsTr("关于 Pixora"); onTriggered: aboutDialog.open() }
        }
    }

    // 顶部工具栏
    Rectangle {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: theme.toolbarHeight
        color: theme.surface
        z: 5

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 8

            Button {
                text: qsTr("打开文件夹")
                highlighted: true
                onClicked: folderDialog.open()
            }
            ToolSeparator {}
            Button {
                text: qsTr("列表")
                checked: viewMode === 1
                checkable: true
                onClicked: viewMode = 1
            }
            Button {
                text: qsTr("缩略图")
                checked: viewMode === 2
                checkable: true
                onClicked: viewMode = 2
            }
            ToolSeparator {}

            TextField {
                id: searchField
                Layout.preferredWidth: 220
                placeholderText: qsTr("搜索文件名 / 路径…")
                onTextChanged: App.filtered.setSearchText(text)
            }
            ComboBox {
                id: ratingFilter
                model: [qsTr("全部星级"), "★", "★★", "★★★", "★★★★", "★★★★★"]
                onCurrentIndexChanged: App.filtered.setMinRating(currentIndex)
            }
            ComboBox {
                id: colorFilter
                model: [qsTr("全部颜色"), qsTr("红色"), qsTr("橙色"), qsTr("黄色"), qsTr("绿色"), qsTr("蓝色"), qsTr("紫色")]
                onCurrentIndexChanged: App.filtered.setColorLabel(currentIndex)
            }
            ComboBox {
                id: sortCombo
                model: [qsTr("文件名"), qsTr("文件大小"), qsTr("修改时间"), qsTr("尺寸"), qsTr("星级"), qsTr("拍摄时间")]
                onCurrentIndexChanged: App.filtered.setSortKey(currentIndex)
            }
            Button {
                text: qsTr("清除筛选")
                enabled: App.filtered.active
                onClicked: {
                    searchField.text = ""
                    ratingFilter.currentIndex = 0
                    colorFilter.currentIndex = 0
                    App.filtered.clear()
                }
            }

            Item { Layout.fillWidth: true }

            Button {
                text: qsTr("批量评级")
                enabled: App.photos.selectedIds().length > 0
                onClicked: ratingMenu.open()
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
                text: qsTr("颜色标签")
                enabled: App.photos.selectedIds().length > 0
                onClicked: labelMenu.open()
                Menu {
                    id: labelMenu
                    Repeater {
                        model: [qsTr("红色"), qsTr("橙色"), qsTr("黄色"), qsTr("绿色"), qsTr("蓝色"), qsTr("紫色"), qsTr("清除标签")]
                        MenuItem {
                            text: modelData
                            onTriggered: App.photos.setColorForSelection(index === 6 ? 0 : index + 1)
                        }
                    }
                }
            }
            Button {
                text: qsTr("分类整理")
                enabled: App.photos.selectedIds().length > 0
                onClicked: openOrganize()
            }

            Rectangle { width: 2; height: 30; color: theme.border }

            Button {
                id: reviewButton
                text: "▶ " + qsTr("审阅模式")
                highlighted: true
                enabled: App.review.canResume || App.photos.count > 0
                onClicked: enterReview()
                background: Rectangle {
                    radius: 6
                    color: reviewButton.hovered ? theme.accentHover : theme.accent
                }
                contentItem: Text {
                    text: reviewButton.text
                    color: "white"
                    font.bold: true
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }

    // 主体：左文件夹 / 中照片 / 右预览
    RowLayout {
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: statusBar.top
        spacing: 0

        Rectangle {
            Layout.preferredWidth: theme.panelWidth
            Layout.fillHeight: true
            color: theme.surface
            border.width: 0
            FolderPanel {
                anchors.fill: parent
                onFolderSelected: function(path) { App.navigateFolder(path) }
            }
        }

        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: theme.border }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: theme.bg
            StackLayout {
                anchors.fill: parent
                currentIndex: window.viewMode - 1
                PhotoList {
                    onPhotoClicked: function(row, modifiers) {
                        if (modifiers & Qt.ControlModifier || modifiers & Qt.ShiftModifier) {
                            App.photos.toggleSelection(row)
                        } else {
                            App.photos.clearSelection()
                            App.photos.toggleSelection(row)
                        }
                        window.currentPhoto = App.photos.photoAt(row)
                        window.lastSelectedRow = row
                    }
                    onPhotoDoubleClicked: function(row) {
                        window.currentPhoto = App.photos.photoAt(row)
                        previewPopup.open()
                    }
                }
                PhotoGrid {
                    onPhotoClicked: function(row, modifiers) {
                        if (modifiers & Qt.ControlModifier || modifiers & Qt.ShiftModifier) {
                            App.photos.toggleSelection(row)
                        } else {
                            App.photos.clearSelection()
                            App.photos.toggleSelection(row)
                        }
                        window.currentPhoto = App.photos.photoAt(row)
                        window.lastSelectedRow = row
                    }
                    onPhotoDoubleClicked: function(row) {
                        window.currentPhoto = App.photos.photoAt(row)
                        previewPopup.open()
                    }
                }
            }

            BusyIndicator {
                anchors.centerIn: parent
                running: App.scanning
                visible: App.scanning
                width: 64
                height: 64
            }
        }

        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: theme.border }

        Rectangle {
            Layout.preferredWidth: theme.previewWidth
            Layout.fillHeight: true
            PreviewPane {
                anchors.fill: parent
                photo: window.currentPhoto
            }
        }
    }

    // 底部状态栏
    Rectangle {
        id: statusBar
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: theme.statusHeight
        color: theme.surface
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            Label { text: App.status; color: theme.textSub; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
            Label { text: qsTr("已选 %1 张").arg(App.photos.selectedIds().length); color: theme.textSub; font.pixelSize: 11 }
            Label { text: App.platform + " · Pixora " + AppVersion; color: theme.textSub; font.pixelSize: 11 }
        }
    }

    // 审阅模式覆盖层
    Rectangle {
        id: reviewOverlay
        anchors.fill: parent
        visible: App.review.active
        z: 100
        ReviewMode {
            anchors.fill: parent
            onExited: {
                App.review.exit()
                window.currentPhoto = App.photos.photoAt(window.lastSelectedRow)
            }
            Connections {
                target: App.review
                function onReviewConfirmed(result) {
                    resultDialog.result = result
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
                openOrganize()
            } else if (action === "rate") {
                App.review.close()
                App.photos.selectByReviewState(1)
            } else if (action === "label") {
                App.review.close()
                App.photos.selectByReviewState(1)
            } else if (action === "continue") {
                App.review.resume()
            }
        }
    }

    OrganizeDialog {
        id: organizeDialog
        onExecuteRequested: function(rule, dir, move, policy) {
            App.organize(rule, dir, move, policy)
        }
    }

    Dialog {
        id: historyDialog
        title: qsTr("操作历史")
        width: 620
        height: 420
        anchors.centerIn: parent
        standardButtons: Dialog.Close
        property var theme: PixoraTheme {}
        ListView {
            anchors.fill: parent
            anchors.margins: 12
            model: App.organizeHistory(50)
            delegate: Item {
                width: ListView.view.width
                height: 40
                Column {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    Label {
                        text: model.modelData.kind + " · " + model.modelData.target
                        color: historyDialog.theme.text
                        font.pixelSize: 11
                    }
                    Label {
                        text: model.modelData.createdAt + (model.modelData.success ? "" : " · 失败：" + model.modelData.error)
                        color: model.modelData.success ? historyDialog.theme.textSub : historyDialog.theme.danger
                        font.pixelSize: 10
                    }
                }
            }
        }
    }

    Dialog {
        id: aboutDialog
        title: qsTr("关于 Pixora")
        width: 520
        height: 480
        anchors.centerIn: parent
        standardButtons: Dialog.Close
        property var theme: PixoraTheme {}

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10

            Label { text: "Pixora " + AppVersion; font.pixelSize: 22; font.bold: true; color: aboutDialog.theme.text }
            Label { text: qsTr("跨平台专业照片审阅与管理工具"); color: aboutDialog.theme.textSub; font.pixelSize: 12 }
            Label { text: qsTr("C++17 · Qt 6 · QML · SQLite"); color: aboutDialog.theme.textSub; font.pixelSize: 11 }
            Label { text: qsTr("原始照片永不修改；审阅剔除不会删除文件"); color: aboutDialog.theme.success; font.pixelSize: 11 }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: aboutDialog.theme.border }

            Label { text: qsTr("自动更新"); font.pixelSize: 14; font.bold: true; color: aboutDialog.theme.text }
            Label {
                Layout.fillWidth: true
                text: App.updater.status
                color: App.updater.updateAvailable ? aboutDialog.theme.accent : aboutDialog.theme.textSub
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
                    color: aboutDialog.theme.textSub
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
                    text: App.updater.updateAvailable ? qsTr("立即更新") : qsTr("打开发布页")
                    enabled: !App.updater.busy
                    highlighted: App.updater.updateAvailable
                    onClicked: {
                        if (App.updater.updateAvailable) App.updater.downloadAndInstall()
                        else App.updater.openReleasePage()
                    }
                }
            }
        }
    }

    Popup {
        id: previewPopup
        anchors.centerIn: parent
        width: Math.min(window.width * 0.86, 1280)
        height: Math.min(window.height * 0.88, 900)
        modal: true
        padding: 0
        background: Rectangle { color: "#0B0C0F"; radius: 8 }

        Image {
            anchors.fill: parent
            anchors.margins: 30
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            source: App.imageUrl(window.currentPhoto.path || "")
        }
        Button {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 8
            text: "✕"
            onClicked: previewPopup.close()
            z: 5
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("选择照片文件夹")
        onAccepted: {
            const p = selectedFolder.toString().replace(/^file:\/\//, "")
            App.openFolder(decodeURIComponent(p))
        }
    }

    Dialog {
        id: errorDialog
        title: qsTr("提示")
        width: 420
        height: 160
        anchors.centerIn: parent
        standardButtons: Dialog.Ok
        Label { id: errorLabel; anchors.centerIn: parent; color: window.theme.text; font.pixelSize: 13; wrapMode: Text.Wrap }
    }

    Connections {
        target: App
        function onErrorOccurred(message) {
            errorLabel.text = message
            errorDialog.open()
        }
    }

    function enterReview() {
        const ids = App.photos.selectedIds()
        if (ids.length > 0) {
            App.enterReview(ids)
        } else if (App.photos.count > 0) {
            App.enterReviewAll()
        } else {
            errorLabel.text = qsTr("请先打开照片文件夹")
            errorDialog.open()
        }
    }

    function openOrganize() {
        organizeDialog.targetDir = App.currentFolder ? App.currentFolder + "/整理结果" : ""
        organizeDialog.open()
        organizeDialog.refreshPreview()
    }

    // 全局快捷键
    Shortcut { sequence: "Ctrl+O"; onActivated: folderDialog.open() }
    Shortcut { sequence: "Ctrl+F"; onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+A"; onActivated: App.photos.selectAll() }
    Shortcut { sequence: "Ctrl+1"; onActivated: viewMode = 1 }
    Shortcut { sequence: "Ctrl+2"; onActivated: viewMode = 2 }
    Shortcut {
        sequence: "R"
        onActivated: {
            if (!App.review.active && App.photos.count > 0) enterReview()
        }
    }
}
