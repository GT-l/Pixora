import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

Dialog {
    id: root
    title: qsTr("审阅完成")
    modal: true
    width: 520
    height: 400
    anchors.centerIn: parent
    standardButtons: Dialog.NoButton
    property var ui: PixoraTheme {}
    property var resultData: ({})
    signal actionRequested(string action)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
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
                Layout.fillWidth: true
                text: qsTr("只查看已保留照片")
                onClicked: root.actionRequested("kept")
            }
            Button {
                Layout.fillWidth: true
                text: qsTr("只查看已剔除照片")
                onClicked: root.actionRequested("rejected")
            }
            Button {
                Layout.fillWidth: true
                text: qsTr("为已保留照片批量设置星级")
                onClicked: root.actionRequested("rate")
            }
            Button {
                Layout.fillWidth: true
                text: qsTr("为已保留照片添加颜色标签")
                onClicked: root.actionRequested("label")
            }
            Button {
                Layout.fillWidth: true
                text: qsTr("对已保留照片执行分类整理")
                onClicked: root.actionRequested("organize")
            }
        }

        Item { Layout.fillHeight: true }

        RowLayout {
            Layout.fillWidth: true
            Button {
                Layout.fillWidth: true
                text: qsTr("返回主界面")
                onClicked: { root.close(); root.actionRequested("home") }
            }
            Button {
                Layout.fillWidth: true
                text: qsTr("继续审阅")
                highlighted: true
                onClicked: { root.close(); root.actionRequested("continue") }
            }
        }
    }
}
