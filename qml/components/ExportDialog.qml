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
    height: hasselbladVisible ? 520 : 400
    anchors.centerIn: parent
    padding: 0
    standardButtons: Dialog.NoButton
    property var ui: PixoraTheme {}
    property var icons: PixoraIcons {}

    // 数据源与目标在打开时刷新
    property string targetDir: ""
    readonly property int conflictPolicy: policyCombo.currentIndex
    property bool moveFiles: false
    property var preview: ({})
    // 导出格式：0 原格式（逐字节保留哈苏色彩/ICC/16bit）；
    // 1 JPEG（嵌入原 ICC，8bit 有损）；2 其他 RAW/DNG（原样复制，需 Phocus 转换）
    property int formatMode: 0
    readonly property int hasselbladCount: (root.preview && root.preview.hasselbladCount) ? root.preview.hasselbladCount : 0
    readonly property bool hasselbladVisible: hasselbladCount > 0

    signal exportRequested(string dir, bool move, int policy, int formatMode)

    // 哈苏用户最容易在这里丢色：Phocus 的 HNCS 结果写在 16bit TIFF + Hasselblad
    // RGB / L*RGB ICC 里。只要范围里出现哈苏文件，就强制显示色彩提醒与格式选择。
    function formatHint() {
        if (root.formatMode === 1)
            return qsTr("JPEG 为 8bit 有损格式；Pixora 会把原始 ICC 嵌入导出文件以保留哈苏色彩定义，但 16bit 位深无法保留。")
        if (root.formatMode === 2)
            return qsTr("RAW/DNG 不做重新编码：文件原样复制。若需转换为 DNG 或其他 RAW，请用 Phocus 重新导出以保留 HNCS 色彩。")
        return qsTr("原格式逐字节复制：16bit 位深、内嵌 ICC 与 HNCS 渲染结果全部保留（推荐）。")
    }

    function refresh() {
        const p = App.exportPreview(root.targetDir, root.formatMode)
        root.preview = (p && typeof p === "object") ? p : {}
    }

    function doExport() {
        root.exportRequested(root.targetDir, root.moveFiles && root.formatMode !== 1,
                             root.conflictPolicy, root.formatMode)
        root.close()
    }

    function openWith(dir) {
        root.formatMode = 0
        root.moveFiles = false
        policyCombo.currentIndex = 1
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
                    if (root.conflictPolicy === 2) confirmOverwrite.open()
                    else root.doExport()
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

        // 哈苏色彩安全提醒：仅当导出范围含哈苏文件时出现，避免普通用户被干扰。
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 126
            radius: root.ui.radius
            color: Qt.darker(root.ui.warning, 3.4)
            border.width: 1
            border.color: root.ui.warning
            visible: root.hasselbladVisible
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 5
                Label {
                    text: qsTr("⚠ 检测到 %1 张哈苏照片（%2）").arg(root.hasselbladCount)
                          .arg(root.preview && root.preview.hasselbladFormats ? root.preview.hasselbladFormats : "")
                    color: root.ui.warning
                    font.pixelSize: root.ui.fontControl
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("哈苏色彩由 HNCS 渲染并写入内嵌 ICC（Hasselblad RGB / L*RGB）。请确认导出格式，避免 16bit 位深或广色域被静默丢弃。")
                    color: root.ui.text
                    font.pixelSize: root.ui.fontBody
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        text: qsTr("导出为")
                        color: root.ui.textSub
                        font.pixelSize: root.ui.fontBody
                    }
                    PixoraComboBox {
                        id: formatCombo
                        Layout.fillWidth: true
                        model: [qsTr("原格式（推荐，保留哈苏色）"),
                                qsTr("JPEG（嵌入 ICC，8bit 有损）"),
                                qsTr("其他 RAW / DNG（原样复制）")]
                        currentIndex: root.formatMode
                        onActivated: function(index) {
                            root.formatMode = index
                            if (index === 1) root.moveFiles = false
                            root.refresh()
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: root.formatHint()
                    color: root.ui.textSub
                    font.pixelSize: root.ui.fontBody
                    wrapMode: Text.Wrap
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
                enabled: root.formatMode !== 1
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
                currentIndex: 1
                model: [qsTr("跳过同名文件"), qsTr("自动重命名"), qsTr("覆盖同名文件")]
                ToolTip.visible: hovered
                ToolTip.text: qsTr("目标已存在同名文件时的处理方式")
            }
        }
        }
    }

    Dialog {
        id: confirmOverwrite
        width: 400
        anchors.centerIn: parent
        modal: true
        title: qsTr("确认覆盖同名文件？")
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Label {
            wrapMode: Text.Wrap
            text: qsTr("目标目录中的同名文件将被替换，操作无法撤销。")
        }
        onAccepted: root.doExport()
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("选择导出目标文件夹")
        onAccepted: {
            root.targetDir = App.expandPath(folderDialog.selectedFolder.toString())
            targetField.text = root.targetDir
            root.refresh()
        }
    }
}
