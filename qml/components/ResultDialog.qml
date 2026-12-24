import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// 审阅完成结果弹窗：与全局深色主题一致的完整重绘版
Dialog {
    id: root
    title: qsTr("审阅完成")
    modal: true
    width: 520
    height: 500
    anchors.centerIn: parent
    padding: 0
    standardButtons: Dialog.NoButton
    property var ui: PixoraTheme {}
    property var resultData: ({})
    signal actionRequested(string action)
    onRejected: root.actionRequested("home")

    background: Rectangle {
        color: "#141416"
        radius: 18
        border.width: 1
        border.color: "#3C3C42"
    }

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
            text: qsTr("审阅完成")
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
            onClicked: { root.close(); root.actionRequested("home") }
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

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 22
        spacing: 12

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: 8
            Label { text: qsTr("总照片数量"); color: root.ui.textSub; font.pixelSize: 12 }
            Label { text: String(root.resultData.total || 0); color: root.ui.text; font.pixelSize: 12; font.bold: true }
            Label { text: qsTr("已保留"); color: root.ui.success; font.pixelSize: 12 }
            Label { text: String(root.resultData.kept || 0); color: root.ui.text; font.pixelSize: 12; font.bold: true }
            Label { text: qsTr("已剔除"); color: root.ui.danger; font.pixelSize: 12 }
            Label { text: String(root.resultData.rejected || 0); color: root.ui.text; font.pixelSize: 12; font.bold: true }
            Label { text: qsTr("待审阅"); color: root.ui.textSub; font.pixelSize: 12 }
            Label { text: String(root.resultData.pending || 0); color: root.ui.text; font.pixelSize: 12; font.bold: true }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.ui.border }

        Label { text: qsTr("下一步"); color: root.ui.textSub; font.pixelSize: 12; font.bold: true }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Button {
                id: actKept
                enabled: root.resultData.kept > 0
                opacity: enabled ? 1 : 0.45
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("kept")
                background: Rectangle {
                    radius: 10
                    color: actKept.hovered ? "#26262A" : "#1C1C1F"
                    border.width: 1
                    border.color: actKept.hovered ? "#3C3C42" : "#3C3C42"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    PixoraIcon { name: "check-white"; size: 12; opacity: 0.75; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("只查看已保留照片"); color: "#A6A6AB"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Button {
                id: actRejected
                enabled: root.resultData.rejected > 0
                opacity: enabled ? 1 : 0.45
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("rejected")
                background: Rectangle {
                    radius: 10
                    color: actRejected.hovered ? "#26262A" : "#1C1C1F"
                    border.width: 1
                    border.color: actRejected.hovered ? "#3C3C42" : "#3C3C42"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    PixoraIcon { name: "close-white"; size: 12; opacity: 0.75; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("只查看已剔除照片"); color: "#A6A6AB"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Button {
                id: actRate
                enabled: root.resultData.kept > 0
                opacity: enabled ? 1 : 0.45
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("rate")
                background: Rectangle {
                    radius: 10
                    color: actRate.hovered ? "#26262A" : "#1C1C1F"
                    border.width: 1
                    border.color: actRate.hovered ? "#3C3C42" : "#3C3C42"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    PixoraIcon { name: "star-filled"; size: 12; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("为已保留照片批量设置星级"); color: "#A6A6AB"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Button {
                id: actLabel
                enabled: root.resultData.kept > 0
                opacity: enabled ? 1 : 0.45
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("label")
                background: Rectangle {
                    radius: 10
                    color: actLabel.hovered ? "#26262A" : "#1C1C1F"
                    border.width: 1
                    border.color: actLabel.hovered ? "#3C3C42" : "#3C3C42"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    Rectangle {
                        width: 11; height: 11; radius: 5.5
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: "#FF6B6B" }
                            GradientStop { position: 0.5; color: "#F5A524" }
                            GradientStop { position: 1.0; color: "#38BDF8" }
                        }
                    }
                    Text { text: qsTr("为已保留照片添加颜色标签"); color: "#A6A6AB"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Button {
                id: actOrganize
                enabled: root.resultData.kept > 0
                opacity: enabled ? 1 : 0.45
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("organize")
                background: Rectangle {
                    radius: 10
                    color: actOrganize.hovered ? "#26262A" : "#1C1C1F"
                    border.width: 1
                    border.color: actOrganize.hovered ? "#3C3C42" : "#3C3C42"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    PixoraIcon { name: "folder-open"; size: 12; opacity: 0.75; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("对已保留照片执行分类整理"); color: "#A6A6AB"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }

        Item { Layout.fillHeight: true }

        // 主操作：继续审阅（关闭统一走右上角叉号，等价于「返回主界面」）
        Button {
            id: actContinue
            enabled: root.resultData.remaining > 0
            opacity: enabled ? 1 : 0.45
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            onClicked: root.actionRequested("continue")
            background: Rectangle {
                radius: 10
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: root.ui.accent }
                    GradientStop { position: 1.0; color: root.ui.accent }
                }
            }
            contentItem: Text {
                text: qsTr("继续审阅")
                color: "#FFFFFF"
                font.pixelSize: 12
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
