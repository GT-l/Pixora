import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// 审阅底部工作台：程序坞式浮层。
// 左侧五颗星标记当前照片星级，右侧六个色点标记颜色标签。
// 红线：展示当前照片必须绑定 App.review.currentPhoto（NOTIFY 驱动），
// 不能在 onCompleted / 信号里做函数快照，否则改星后不刷新（v1.4.4 教训）。
Rectangle {
    id: dock
    property var theme: PixoraTheme {}
    property var icons: PixoraIcons {}
    property bool hasPhoto: !!(App.review.currentPhoto && App.review.currentPhoto.photoId)
    property int currentRating: hasPhoto ? (App.review.currentPhoto.rating || 0) : 0
    property int currentColor: hasPhoto ? (App.review.currentPhoto.colorLabel || 0) : 0

    // 内容实际占位（逐个算清，别再拍脑袋）：
    //   左右边距 18+18=36；星级标签≈22；五星 5*42+4*4=226；分隔线 1；
    //   颜色标签≈22；六色点 6*30+5*8=220；RowLayout 5 处间距 12*5=60
    //   = 587，再加 13px 安全余量 → 600。
    // 内容按 naturalWidth 固定布局，再整体等比缩放到 dock 实际宽度，
    // 窄窗口下也不会出现内部组件越界（v1.5.3 用户实测 520 溢出）。
    readonly property int naturalWidth: 600
    readonly property int naturalHeight: 70
    readonly property real fitScale: width / naturalWidth

    signal ratingClicked(int rating)
    signal colorClicked(int color)

    width: Math.min(naturalWidth, (parent ? parent.width : naturalWidth) - 24)
    height: naturalHeight * fitScale
    radius: 20 * fitScale
    color: "#141416"
    border.width: 1
    border.color: theme.borderStrong
    opacity: hasPhoto ? 1.0 : 0.45

    Item {
        anchors.centerIn: parent
        width: dock.naturalWidth
        height: dock.naturalHeight
        scale: dock.fitScale

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            spacing: 12

            Label {
                text: qsTr("星级")
                color: theme.textMuted
                font.pixelSize: 11
            }

            Row {
                spacing: 4
                Repeater {
                    model: 5
                    Rectangle {
                        width: 42
                        height: 42
                        radius: 10
                        color: starMouse.containsMouse ? theme.surfaceHover : "transparent"
                        border.width: 1
                        border.color: starMouse.containsMouse ? theme.borderStrong : "transparent"
                        PixoraGlyph {
                            anchors.centerIn: parent
                            width: 25
                            height: 25
                            glyph: dock.icons.star
                            filled: index < dock.currentRating
                            color: index < dock.currentRating ? theme.star : theme.textMuted
                        }
                        MouseArea {
                            id: starMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            enabled: dock.hasPhoto
                            onClicked: dock.ratingClicked(index + 1)
                        }
                        ToolTip.visible: starMouse.containsMouse && dock.hasPhoto
                        ToolTip.text: qsTr("%1 星").arg(index + 1)
                    }
                }
            }

            Rectangle { width: 1; height: 34; color: theme.border }

            Label {
                text: qsTr("颜色")
                color: theme.textMuted
                font.pixelSize: 11
            }

            Row {
                spacing: 8
                Repeater {
                    model: 6
                    Rectangle {
                        width: 30
                        height: 30
                        radius: 15
                        color: theme.labelColors[index + 1]
                        border.width: dock.currentColor === index + 1 ? 3 : (colorMouse.containsMouse ? 2 : 1)
                        border.color: dock.currentColor === index + 1 ? theme.text : theme.borderStrong
                        MouseArea {
                            id: colorMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            enabled: dock.hasPhoto
                            onClicked: dock.colorClicked(index + 1)
                        }
                        ToolTip.visible: colorMouse.containsMouse && dock.hasPhoto
                        ToolTip.text: theme.labelName(index + 1)
                    }
                }
            }

            Item { Layout.fillWidth: true }
        }
    }
}
