import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2
import QtQuick.Dialogs 6.2
import QtQuick.Dialogs.quickimpl 6.2

// 导出弹窗（v1.5.0 新增）。
//
// 解决的用户问题：旧版没有独立导出，「按星级导出」只能借道「分类整理」，
// 而分类整理的数据源是「已选中照片」，星级筛选又是单选下拉 → 用户选多种星级
// 实际只导出了一档。这里数据源明确写成「已选中 → 否则当前筛选结果」，
// 星级筛选也已是多选集合（见 FilterBar）。
//
// 约定（v1.4.8 用户要求）：只保留右上角叉号关闭，底部不放「取消/关闭」按钮行；
// 底部只有主操作「导出」，它不是关闭按钮。
Dialog {
    id: root
    title: qsTr("导出照片")
    modal: true
    width: 520
    height: 400
    anchors.centerIn: parent
    padding: 0
    standardButtons: Dialog.NoButton
    property var ui: PixoraTheme {}
    property var icons: PixoraIcons {}

    // 数据源与目标在打开时刷新
    property string targetDir: ""
    property int conflictPolicy: 0
    property bool moveFiles: false
    property var preview: ({})

    signal exportRequested(string dir, bool move, int policy)

    function refresh() {
        const p = App.exportPreview(root.targetDir)
        root.preview = (p && typeof p === "object") ? p : {}
    }

    function openWith(dir) {
        if (dir !== undefined) root.targetDir = dir
        root.refresh()
        open()
    }

    background: Rectangle {
        color: root.ui.surface
        radius: root.ui.radiusLg
        border.width: 1
        border.color: root.ui.borderStrong
    }

    header: Rectangle {
        implicitHeight: 52
        color: "transparent"
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: root.ui.border
        }
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("导出照片")
            color: root.ui.text
            font.pixelSize: root.ui.fontTitle
            font.bold: true
        }
        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            width: 28; height: 28
            radius: 14
            color: closeMouse.containsMouse ? root.ui.surfaceHover : "transparent"
            PixoraGlyph {
                anchors.centerIn: parent
                glyph: root.icons.close
                color: root.ui.textSub
                width: 12; height: 12
            }
            MouseArea {
                id: closeMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: root.close()
            }
            ToolTip.visible: closeMouse.containsMouse
            ToolTip.text: qsTr("关闭")
        }
    }

    footer: Item {
        implicitHeight: 60
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            anchors.topMargin: 12
            anchors.bottomMargin: 16

            Label {
                Layout.fillWidth: true
                text: root.preview && root.preview.conflicts > 0
                      ? qsTr("目标文件夹已有 %1 个同名文件").arg(root.preview.conflicts)
                      : ""
                color: root.ui.warning
                font.pixelSize: root.ui.fontBody
                elide: Text.ElideRight
            }

            // 主操作：唯一的 prominent 按钮，放在 trailing 侧（toolbars.md › Actions）
            Button {
                id: exportButton
                text: qsTr("导出 %1 张").arg(root.preview && root.preview.count ? root.preview.count : 0)
                enabled: root.targetDir !== "" && root.preview && root.preview.count > 0
                Layout.preferredHeight: root.ui.controlHeightLarge
                leftPadding: 18
                rightPadding: 18
                onClicked: {
                    root.exportRequested(root.targetDir, root.moveFiles, root.conflictPolicy)
                    root.close()
                }
                background: Rectangle {
                    radius: root.ui.radius
                    color: exportButton.enabled
                           ? (exportButton.hovered ? root.ui.accentHover : root.ui.accent)
                           : root.ui.surfaceLight
                }
                contentItem: Text {
                    text: exportButton.text
                    color: exportButton.enabled ? root.ui.onAccent : root.ui.textMuted
                    font.pixelSize: root.ui.fontControl
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                ToolTip.visible: hovered
                ToolTip.text: qsTr("把照片复制到目标文件夹（默认复制，不改动原文件）")
            }
        }
    }

    contentItem: Item {
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 10

        // 数据源：让用户一眼知道会导出什么（feedback.md › 反馈留在界面里）
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            radius: root.ui.radius
            color: root.ui.surfaceLight
            border.width: 1
            border.color: root.ui.border
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 2
                Label {
                    text: qsTr("导出范围：%1").arg(root.preview && root.preview.scopeText ? root.preview.scopeText : "")
                    color: root.ui.text
                    font.pixelSize: root.ui.fontControl
                }
                Label {
                    text: qsTr("共 %1 张照片").arg(root.preview && root.preview.count ? root.preview.count : 0)
                    color: root.ui.textSub
                    font.pixelSize: root.ui.fontBody
                }
            }
        }

        Label {
            text: qsTr("目标文件夹")
            color: root.ui.textSub
            font.pixelSize: root.ui.fontBody
            font.bold: true
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            TextField {
                id: targetField
                Layout.fillWidth: true
                Layout.preferredHeight: root.ui.controlHeightLarge
                placeholderText: qsTr("选择导出目标文件夹")
                placeholderTextColor: root.ui.textMuted
                text: root.targetDir
                color: root.ui.text
                font.pixelSize: root.ui.fontBody
                selectByMouse: true
                onTextChanged: {
                    root.targetDir = text
                    root.refresh()
                }
                background: Rectangle {
                    radius: root.ui.radius
                    color: root.ui.bg
                    border.width: 1
                    border.color: targetField.activeFocus ? root.ui.accent : root.ui.border
                }
            }
            Button {
                text: qsTr("浏览…")
                Layout.preferredHeight: root.ui.controlHeightLarge
                onClicked: folderDialog.open()
                background: Rectangle {
                    radius: root.ui.radius
                    color: parent.hovered ? root.ui.surfaceHover : root.ui.surfaceLight
                    border.width: 1
                    border.color: root.ui.border
                }
                contentItem: Text {
                    text: parent.text
                    color: root.ui.textSub
                    font.pixelSize: root.ui.fontBody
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
                text: qsTr("移动而非复制（会改变原文件位置）")
                checked: root.moveFiles
                onCheckedChanged: root.moveFiles = checked
                contentItem: Text {
                    text: moveCheck.text
                    color: moveCheck.checked ? root.ui.warning : root.ui.textSub
                    font.pixelSize: root.ui.fontBody
                    leftPadding: 26
                    verticalAlignment: Text.AlignVCenter
                }
                indicator: Rectangle {
                    implicitWidth: 18
                    implicitHeight: 18
                    radius: root.ui.radiusSm
                    x: 0
                    y: parent.height / 2 - height / 2
                    color: moveCheck.checked ? root.ui.accent : root.ui.bg
                    border.width: 1
                    border.color: moveCheck.checked ? root.ui.accent : root.ui.borderStrong
                    PixoraGlyph {
                        glyph: root.icons.check
                        color: root.ui.onAccent
                        width: 12; height: 12
                        anchors.centerIn: parent
                        visible: moveCheck.checked
                    }
                }
            }

            Item { Layout.fillWidth: true }

            PixoraComboBox {
                id: policyCombo
                Layout.preferredWidth: 170
                model: [qsTr("自动重命名"), qsTr("跳过同名文件"), qsTr("覆盖同名文件")]
                onActivated: function(index) { root.conflictPolicy = index }
                ToolTip.visible: hovered
                ToolTip.text: qsTr("目标已存在同名文件时的处理方式")
            }
        }
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("选择导出目标文件夹")
        onAccepted: {
            root.targetDir = folderDialog.selectedFolder.toString().replace(/^file:\/\//, "")
            targetField.text = root.targetDir
            root.refresh()
        }
    }
}
