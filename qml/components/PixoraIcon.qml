import QtQuick 6.2

// 统一直线图标组件。
// 图标为预渲染 PNG（由 resources/icons/*.svg 生成），避免不同平台缺少 SVG 插件导致图标消失。
// 通过 opacity 表达层级，不依赖字体图标，跨平台显示一致。
Item {
    id: root

    property string name: ""
    property int size: 18
    readonly property string iconSource: name !== "" ? "qrc:/icons/" + name + ".png" : ""

    implicitWidth: size
    implicitHeight: size

    Image {
        anchors.fill: parent
        source: root.iconSource
        fillMode: Image.PreserveAspectFit
        smooth: true
        asynchronous: false
        sourceSize.width: root.size * 2
        sourceSize.height: root.size * 2
    }
}
