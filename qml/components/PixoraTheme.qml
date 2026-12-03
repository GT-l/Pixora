import QtQuick 6.2

// 视觉主题常量。非单例：各组件按需实例化，避免 QML 模块注册依赖。
QtObject {
    readonly property color bg: "#16171B"
    readonly property color surface: "#1E2026"
    readonly property color surfaceLight: "#282B33"
    readonly property color border: "#343844"
    readonly property color text: "#EDEEF0"
    readonly property color textSub: "#9CA0AC"
    readonly property color accent: "#5B8CFF"
    readonly property color accentHover: "#6F9BFF"
    readonly property color danger: "#E5484D"
    readonly property color success: "#30A46C"

    readonly property int radius: 8
    readonly property int toolbarHeight: 52
    readonly property int statusHeight: 30
    readonly property int panelWidth: 210
    readonly property int previewWidth: 300

    readonly property color star: "#F5D90A"

    readonly property var labelColors: [
        "transparent", "#E5484D", "#F76B15", "#F5D90A", "#30A46C", "#0090FF", "#8E4EC6"
    ]
}
