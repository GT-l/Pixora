import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2
import QtQuick.Dialogs 6.2
import QtQuick.Dialogs.quickimpl 6.2

// 分类整理弹窗：与全局深色主题一致的完整重绘版
Dialog {
    id: root
    title: qsTr("分类整理")
    modal: true
    width: 620
    height: 560
    anchors.centerIn: parent
    padding: 0
    standardButtons: Dialog.NoButton
    property var ui: PixoraTheme {}
    property var previewData: []
    property int selectedRule: 0
    property string targetDir: ""
    property bool moveFiles: false
    signal executeRequested(int rule, string dir, bool move, int policy)

    background: Rectangle {
        color: "#141416"
        radius: 18
        border.width: 1
        border.color: "#3C3C42"
    }

    // 标题栏（含关闭按钮）
    header: Rectangle {
        implicitHeight: 54
        color: "transparent"
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: "#26262A"
        }
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 22
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("分类整理")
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
            onClicked: root.close()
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

    footer: DialogButtonBox {
        alignment: Qt.AlignRight
        topPadding: 14
        bottomPadding: 16
        rightPadding: 20
        leftPadding: 20
        spacing: 10
        background: Rectangle { color: "transparent" }

        component FooterButton: Button {
            height: 34
            implicitWidth: Math.max(88, implicitContentWidth + 32)
            background: Rectangle {
                radius: 9
                color: parent.highlighted
                       ? (parent.hovered ? root.ui.accent : root.ui.accent)
                       : (parent.hovered ? "#26262A" : "#1C1C1F")
                border.width: parent.highlighted ? 0 : 1
                border.color: "#3C3C42"
            }
            contentItem: Text {
                text: parent.text
                color: parent.highlighted ? "#FFFFFF" : "#A6A6AB"
                font.pixelSize: 12
                font.bold: parent.highlighted
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }

        FooterButton {
            text: qsTr("刷新预览")
            onClicked: root.refreshPreview()
        }
        FooterButton {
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

    component FieldLabel: Label {
        color: root.ui.textSub
        font.pixelSize: 12
        font.bold: true
    }

    // 子弹窗标题栏：只有右上角叉号关闭（v1.4.8 起去掉底部「取消」按钮）
    component SubDialogHeader: Rectangle {
        id: subHeader
        property string titleText: ""
        signal closeRequested()
        implicitHeight: 46
        color: "transparent"
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: "#26262A"
        }
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            text: subHeader.titleText
            color: "#F2F2F3"
            font.pixelSize: 14
            font.bold: true
        }
        Button {
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            width: 28
            height: 28
            onClicked: subHeader.closeRequested()
            background: Rectangle {
                radius: 14
                color: parent.hovered ? "#26262A" : "transparent"
                border.width: 1
                border.color: parent.hovered ? "#3C3C42" : "transparent"
            }
            contentItem: PixoraIcon { name: "close"; size: 12; opacity: 0.85; anchors.centerIn: parent }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("关闭")
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 10

        FieldLabel { text: qsTr("分类规则") }
        PixoraComboBox {
            id: ruleCombo
            Layout.fillWidth: true
            model: [qsTr("按星级分类"), qsTr("按颜色标签分类"), qsTr("按审阅结果分类")]
            onCurrentIndexChanged: {
                root.selectedRule = currentIndex
                refreshPreview()
            }
        }

        FieldLabel { text: qsTr("目标文件夹（将在其中创建分类子文件夹）") }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            TextField {
                id: targetField
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                placeholderText: qsTr("选择目标文件夹路径")
                text: root.targetDir
                color: root.ui.text
                font.pixelSize: 12
                selectByMouse: true
                onTextChanged: root.targetDir = text
                background: Rectangle {
                    radius: 9
                    color: "#0B0B0C"
                    border.width: 1
                    border.color: targetField.activeFocus ? root.ui.accent : "#3C3C42"
                }
            }
            Button {
                Layout.preferredHeight: 34
                text: qsTr("浏览…")
                onClicked: folderDialog.open()
                background: Rectangle {
                    radius: 9
                    color: parent.hovered ? "#26262A" : "#1C1C1F"
                    border.width: 1
                    border.color: "#3C3C42"
                }
                contentItem: Text {
                    text: parent.text
                    color: "#A6A6AB"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 12
                    rightPadding: 12
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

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
                contentItem: Text {
                    text: moveCheck.text
                    color: root.ui.textSub
                    font.pixelSize: 12
                    leftPadding: 26
                    verticalAlignment: Text.AlignVCenter
                }
                indicator: Rectangle {
                    implicitWidth: 18
                    implicitHeight: 18
                    radius: 5
                    x: 0
                    y: parent.height / 2 - height / 2
                    color: moveCheck.checked ? root.ui.accent : "#0B0B0C"
                    border.width: 1
                    border.color: moveCheck.checked ? root.ui.accent : "#3C3C42"
                    PixoraIcon {
                        name: "check-white"
                        size: 11
                        anchors.centerIn: parent
                        visible: moveCheck.checked
                    }
                }
            }

            PixoraComboBox {
                id: policyCombo
                Layout.preferredWidth: 190
                currentIndex: 1
                model: [qsTr("跳过同名文件"), qsTr("自动重命名（推荐）"), qsTr("覆盖（不推荐）")]
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.ui.border }

        FieldLabel { text: qsTr("操作预览") }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.previewData
            delegate: Item {
                width: ListView.view.width
                height: 34
                Rectangle {
                    anchors.fill: parent
                    color: index % 2 === 0 ? "#141416" : "transparent"
                    radius: 6
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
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
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("选择分类目标文件夹")
        onAccepted: {
            root.targetDir = App.expandPath(folderDialog.selectedFolder.toString())
            targetField.text = root.targetDir
            refreshPreview()
        }
    }

    Dialog {
        id: confirmMoveDialog
        title: qsTr("确认移动文件")
        modal: true
        anchors.centerIn: parent
        width: 380
        height: 210
        padding: 0
        header: SubDialogHeader {
            titleText: qsTr("确认移动文件")
            onCloseRequested: confirmMoveDialog.reject()
        }
        background: Rectangle {
            color: "#141416"
            radius: 16
            border.width: 1
            border.color: "#3C3C42"
        }
        Label {
            anchors.centerIn: parent
            width: parent.width - 48
            text: qsTr("移动会改变原始文件位置，确定继续？\n（复制是默认且更安全的选择）")
            color: root.ui.text
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }
        footer: DialogButtonBox {
            alignment: Qt.AlignRight
            topPadding: 10
            bottomPadding: 14
            rightPadding: 18
            leftPadding: 18
            spacing: 10
            background: Rectangle { color: "transparent" }
            Button {
                height: 32
                implicitWidth: Math.max(80, implicitContentWidth + 28)
                text: qsTr("确定")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                background: Rectangle { radius: 8; color: parent.hovered ? root.ui.accent : root.ui.accent }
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
        onAccepted: root.moveFiles = true
        onRejected: { moveCheck.checked = false; root.moveFiles = false }
    }

    Dialog {
        id: confirmOverwriteDialog
        title: qsTr("确认覆盖同名文件")
        modal: true
        anchors.centerIn: parent
        width: 380
        height: 210
        padding: 0
        header: SubDialogHeader {
            titleText: qsTr("确认覆盖同名文件")
            onCloseRequested: confirmOverwriteDialog.reject()
        }
        background: Rectangle {
            color: "#141416"
            radius: 16
            border.width: 1
            border.color: "#3C3C42"
        }
        Label {
            anchors.centerIn: parent
            width: parent.width - 48
            text: qsTr("覆盖会永久替换目标文件，无法撤销。\n请再次确认。")
            color: root.ui.danger
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }
        footer: DialogButtonBox {
            alignment: Qt.AlignRight
            topPadding: 10
            bottomPadding: 14
            rightPadding: 18
            leftPadding: 18
            spacing: 10
            background: Rectangle { color: "transparent" }
            Button {
                height: 32
                implicitWidth: Math.max(80, implicitContentWidth + 28)
                text: qsTr("覆盖")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                background: Rectangle { radius: 8; color: parent.hovered ? "#FF6B6B" : "#FF6B6B" }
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
