import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// 审阅完成结果弹窗：与全局深色主题一致的完整重绘版
Dialog {
    id: root
    title: qsTr("审阅完成")
    modal: true
    width: 520
    height: 430
    anchors.centerIn: parent
    padding: 0
    standardButtons: Dialog.NoButton
    property var ui: PixoraTheme {}
    property var resultData: ({})
    signal actionRequested(string action)

    background: Rectangle {
        color: "#121822"
        radius: 18
        border.width: 1
        border.color: "#2E3A52"
    }

    header: Rectangle {
        implicitHeight: 54
        color: "transparent"
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: "#232C3E"
        }
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 22
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("审阅完成")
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
            onClicked: root.close()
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

    footer: DialogButtonBox {
        alignment: Qt.AlignRight
        topPadding: 14
        bottomPadding: 16
        rightPadding: 20
        leftPadding: 20
        spacing: 10
        background: Rectangle { color: "transparent" }
        Button {
            height: 34
            implicitWidth: Math.max(96, implicitContentWidth + 32)
            text: qsTr("返回主界面")
            onClicked: { root.close(); root.actionRequested("home") }
            background: Rectangle {
                radius: 9
                color: parent.hovered ? "#252D3E" : "#1B2230"
                border.width: 1
                border.color: "#2E3A52"
            }
            contentItem: Text {
                text: parent.text
                color: "#D6DEEA"
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
        Button {
            height: 34
            implicitWidth: Math.max(96, implicitContentWidth + 32)
            text: qsTr("继续审阅")
            onClicked: { root.close(); root.actionRequested("continue") }
            background: Rectangle {
                radius: 9
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#7C5CFF" }
                    GradientStop { position: 1.0; color: "#22D3EE" }
                }
            }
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
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("kept")
                background: Rectangle {
                    radius: 10
                    color: actKept.hovered ? "#232C3E" : "#1A2130"
                    border.width: 1
                    border.color: actKept.hovered ? "#3A465E" : "#2E3A52"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    PixoraIcon { name: "check-white"; size: 12; opacity: 0.75; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("只查看已保留照片"); color: "#D6DEEA"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Button {
                id: actRejected
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("rejected")
                background: Rectangle {
                    radius: 10
                    color: actRejected.hovered ? "#232C3E" : "#1A2130"
                    border.width: 1
                    border.color: actRejected.hovered ? "#3A465E" : "#2E3A52"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    PixoraIcon { name: "close-white"; size: 12; opacity: 0.75; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("只查看已剔除照片"); color: "#D6DEEA"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Button {
                id: actRate
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("rate")
                background: Rectangle {
                    radius: 10
                    color: actRate.hovered ? "#232C3E" : "#1A2130"
                    border.width: 1
                    border.color: actRate.hovered ? "#3A465E" : "#2E3A52"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    PixoraIcon { name: "star-filled"; size: 12; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("为已保留照片批量设置星级"); color: "#D6DEEA"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Button {
                id: actLabel
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("label")
                background: Rectangle {
                    radius: 10
                    color: actLabel.hovered ? "#232C3E" : "#1A2130"
                    border.width: 1
                    border.color: actLabel.hovered ? "#3A465E" : "#2E3A52"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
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
                    Text { text: qsTr("为已保留照片添加颜色标签"); color: "#D6DEEA"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Button {
                id: actOrganize
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                onClicked: root.actionRequested("organize")
                background: Rectangle {
                    radius: 10
                    color: actOrganize.hovered ? "#232C3E" : "#1A2130"
                    border.width: 1
                    border.color: actOrganize.hovered ? "#3A465E" : "#2E3A52"
                }
                contentItem: Row {
                    spacing: 8
                    leftPadding: 14
                    PixoraIcon { name: "folder-open"; size: 12; opacity: 0.75; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("对已保留照片执行分类整理"); color: "#D6DEEA"; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }

        Item { Layout.fillHeight: true }
    }
}
