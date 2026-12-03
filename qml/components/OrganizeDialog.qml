import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2
import QtQuick.Dialogs 6.2
import QtQuick.Dialogs.quickimpl 6.2

Dialog {
    id: root
    title: qsTr("分类整理")
    modal: true
    width: 620
    height: 520
    anchors.centerIn: parent
    standardButtons: Dialog.NoButton
    property var ui: PixoraTheme {}
    property var previewData: []
    property int selectedRule: 0
    property string targetDir: ""
    property bool moveFiles: false
    signal executeRequested(int rule, string dir, bool move, int policy)

    component PixoraDialogFooter: DialogButtonBox {
        alignment: Qt.AlignRight
        topPadding: 12
        bottomPadding: 12
        rightPadding: 8
        leftPadding: 8
        spacing: 10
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
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 10

        Label { text: qsTr("分类规则"); color: root.ui.textSub; font.pixelSize: 12; font.bold: true }
        ComboBox {
            id: ruleCombo
            Layout.fillWidth: true
            model: [qsTr("按星级分类"), qsTr("按颜色标签分类"), qsTr("按审阅结果分类")]
            onCurrentIndexChanged: {
                root.selectedRule = currentIndex
                refreshPreview()
            }
        }

        Label { text: qsTr("目标文件夹（将在其中创建分类子文件夹）"); color: root.ui.textSub; font.pixelSize: 12; font.bold: true }
        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: targetField
                Layout.fillWidth: true
                placeholderText: qsTr("选择目标文件夹路径")
                text: root.targetDir
                onTextChanged: root.targetDir = text
            }
            Button {
                text: qsTr("浏览…")
                onClicked: folderDialog.open()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            CheckBox {
                id: moveCheck
                text: qsTr("移动文件（默认复制，移动需确认）")
                checked: false
                onCheckedChanged: {
                    if (checked) {
                        confirmMoveDialog.open()
                    } else {
                        root.moveFiles = false
                    }
                }
            }
            ComboBox {
                id: policyCombo
                Layout.fillWidth: true
                model: [qsTr("自动重命名（推荐）"), qsTr("跳过同名文件"), qsTr("覆盖（不推荐）")]
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.ui.border }

        Label { text: qsTr("操作预览"); color: root.ui.textSub; font.pixelSize: 12; font.bold: true }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.previewData
            delegate: Item {
                width: ListView.view.width
                height: 34
                RowLayout {
                    anchors.fill: parent
                    Label { Layout.fillWidth: true; text: model.modelData.category; color: root.ui.text; font.pixelSize: 12 }
                    Label { text: qsTr("%1 张").arg(model.modelData.count); color: root.ui.textSub; font.pixelSize: 11 }
                    Label {
                        text: model.modelData.conflicts > 0 ? qsTr("重名 %1").arg(model.modelData.conflicts) : ""
                        color: model.modelData.conflicts > 0 ? root.ui.danger : root.ui.textSub
                        font.pixelSize: 11
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Button { Layout.fillWidth: true; text: qsTr("取消"); onClicked: root.close() }
            Button {
                Layout.fillWidth: true
                text: qsTr("刷新预览")
                onClicked: refreshPreview()
            }
            Button {
                Layout.fillWidth: true
                text: qsTr("执行整理")
                highlighted: true
                enabled: root.targetDir !== ""
                onClicked: {
                    if (policyCombo.currentIndex === 2) {
                        confirmOverwriteDialog.open()
                    } else {
                        root.executeRequested(root.selectedRule, root.targetDir, root.moveFiles, policyCombo.currentIndex)
                        root.close()
                    }
                }
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("选择分类目标文件夹")
        onAccepted: {
            root.targetDir = folderDialog.selectedFolder.toString().replace(/^file:\/\//, "")
            targetField.text = root.targetDir
            refreshPreview()
        }
    }

    Dialog {
        id: confirmMoveDialog
        title: qsTr("确认移动文件")
        modal: true
        anchors.centerIn: parent
        width: 360
        height: 150
        Label {
            anchors.centerIn: parent
            text: qsTr("移动会改变原始文件位置，确定继续？\n（复制是默认且更安全的选择）")
            color: root.ui.text
            horizontalAlignment: Text.AlignHCenter
        }
        footer: PixoraDialogFooter { standardButtons: Dialog.Ok | Dialog.Cancel }
        onAccepted: root.moveFiles = true
        onRejected: { moveCheck.checked = false; root.moveFiles = false }
    }

    Dialog {
        id: confirmOverwriteDialog
        title: qsTr("确认覆盖同名文件")
        modal: true
        anchors.centerIn: parent
        width: 360
        height: 150
        Label {
            anchors.centerIn: parent
            text: qsTr("覆盖会永久替换目标文件，无法撤销。\n请再次确认。")
            color: root.ui.danger
            horizontalAlignment: Text.AlignHCenter
        }
        footer: PixoraDialogFooter { standardButtons: Dialog.Ok | Dialog.Cancel }
        onAccepted: {
            root.executeRequested(root.selectedRule, root.targetDir, root.moveFiles, 2)
            root.close()
        }
    }

    function refreshPreview() {
        const p = App.previewOrganize(root.selectedRule, root.targetDir)
        root.previewData = Array.isArray(p) ? p : (p && p.rows ? p.rows : [])
    }
}
