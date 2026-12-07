import QtQuick 6.2
import QtQuick.Shapes 6.2

// 矢量图标（Feather 风格 24×24 网格，1.8 线宽）。
//
// 为什么不用预渲染 PNG 图标：PNG 是白色位图，只能靠 opacity 表达层级，
// 无法按语义上色（星级要琥珀、危险操作要红），也无法随主题变色。
// HIG icons.md › Custom icons：自定义图标应为矢量并带标签。
// 这里用 Shape + PathSvg 实时渲染，颜色由调用方给，任意尺寸都清晰。
Item {
    id: root

    // Feather 图标路径（24×24 视口）
    property string path: ""
    // glyph 与 path 等价；推荐用 glyph: Icons.xxx
    property alias glyph: root.path
    property bool filled: false
    property color color: "#F2F2F3"
    property real strokeWidth: 1.8

    implicitWidth: 16
    implicitHeight: 16

    Shape {
        anchors.fill: parent
        // PathSvg 的坐标是 24 网格单位，等比缩放到实际尺寸
        transform: Scale {
            xScale: root.width / 24
            yScale: root.height / 24
        }
        ShapePath {
            fillColor: root.filled ? root.color : "transparent"
            strokeColor: root.color
            strokeWidth: root.filled ? 0 : root.strokeWidth
            joinStyle: ShapePath.RoundJoin
            capStyle: ShapePath.RoundCap
            PathSvg { path: root.path }
        }
    }
}
