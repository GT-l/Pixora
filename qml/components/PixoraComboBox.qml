import QtQuick 6.2
import QtQuick.Controls 6.2

// 统一风格的筛选下拉框，避免 Basic 默认样式破坏整体视觉。
ComboBox {
    id: control
    property var theme: PixoraTheme {}

    implicitHeight: 32
    implicitWidth: 120
    font.pixelSize: 11
    leftPadding: 10
    rightPadding: 20

    background: Rectangle {
        radius: control.theme.radiusSm
        color: control.hovered || control.popup.visible ? control.theme.surfaceHover : control.theme.surfaceLight
        border.width: 1
        border.color: control.activeFocus ? control.theme.accent : control.theme.border
    }

    contentItem: Text {
        text: control.displayText
        color: control.theme.textSub
        font.pixelSize: 11
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: PixoraIcon {
        x: control.width - 20
        y: (control.height - height) / 2
        name: "chevron-down"
        size: 10
        opacity: 0.65
    }

    delegate: ItemDelegate {
        id: itemDelegate
        width: control.width
        height: 30
        highlighted: control.highlightedIndex === index

        contentItem: Text {
            text: modelData
            color: itemDelegate.highlighted ? control.theme.text : control.theme.textSub
            font.pixelSize: 11
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            leftPadding: 8
        }

        background: Rectangle {
            radius: 6
            color: itemDelegate.highlighted ? control.theme.accentSoft : "transparent"
        }
    }

    popup: Popup {
        y: control.height + 4
        width: control.width
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 320)
        padding: 4

        background: Rectangle {
            color: control.theme.surface
            radius: control.theme.radiusSm
            border.width: 1
            border.color: control.theme.borderStrong
        }

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}
        }
    }
}
