import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

Rectangle {
    id: root
    color: theme.surface
    property var theme: PixoraTheme {}
    signal folderSelected(string path)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            color: "transparent"
            Label {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 14
                text: qsTr("文件夹")
                color: root.theme.textSub
                font.pixelSize: 12
                font.bold: true
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: App.folders
            currentIndex: -1
            delegate: Item {
                width: ListView.view.width
                height: 34
                Rectangle {
                    anchors.fill: parent
                    color: mouseArea.containsMouse ? root.theme.surfaceLight : "transparent"
                }
                Rectangle {
                    width: 3
                    height: 20
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    color: root.theme.accent
                    visible: model.isRoot
                }
                Label {
                    anchors.left: parent.left
                    anchors.leftMargin: model.isRoot ? 14 : 24
                    anchors.verticalCenter: parent.verticalCenter
                    text: model.name
                    color: root.theme.text
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    width: parent.width - 70
                }
                Label {
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: model.photoCount > 0 ? model.photoCount : ""
                    color: root.theme.textSub
                    font.pixelSize: 11
                }
                MouseArea {
                    id: mouseArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        ListView.view.currentIndex = index
                        root.folderSelected(model.path)
                    }
                }
            }
        }
    }
}
