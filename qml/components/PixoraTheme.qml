import QtQuick 6.2

// Pixora 视觉主题：深色、低饱和、蓝紫渐变强调色。
// 非单例：各组件按需实例化，避免 QML 模块注册依赖。
QtObject {
    readonly property color bg: "#0D0F14"
    readonly property color bgDeep: "#090B0F"
    readonly property color surface: "#141821"
    readonly property color surfaceLight: "#1C212D"
    readonly property color surfaceHover: "#232937"
    readonly property color card: "#171C26"
    readonly property color cardHover: "#1E2431"

    readonly property color border: "#262D3C"
    readonly property color borderStrong: "#364158"

    readonly property color text: "#EEF2FA"
    readonly property color textSub: "#96A2B8"
    readonly property color textMuted: "#667187"

    readonly property color accent: "#6C8CFF"
    readonly property color accentHover: "#84A0FF"
    readonly property color accentSoft: "#26345E"
    readonly property color accent2: "#9A6BFF"
    readonly property color danger: "#F87171"
    readonly property color success: "#34D399"
    readonly property color warning: "#FBBF24"

    readonly property color star: "#FBBF24"

    readonly property int radius: 10
    readonly property int radiusSm: 7
    readonly property int radiusLg: 16
    readonly property int radiusXl: 22

    readonly property int toolbarHeight: 64
    readonly property int filterHeight: 52
    readonly property int statusHeight: 30
    readonly property int panelWidth: 248
    readonly property int previewWidth: 320

    readonly property var labelColors: ["transparent", "#F87171", "#FB923C", "#FBBF24", "#34D399", "#38BDF8", "#A78BFA"]

    // RAW 格式判定：UI 角标与「缩略图未就绪时是否直读原文件」策略共用。
    // RAW 原文件用 QML Image 直读必定失败（Qt 无通用 RAW 解码器），
    // 必须等 image provider 从内嵌 JPEG 生成缩略图，否则界面会误报「无法解码」。
    function isRawFormat(format) {
        const f = String(format || "").toUpperCase()
        return ["DNG", "CR2", "CR3", "NEF", "ARW", "RAF", "ORF", "RW2", "CRW", "NRW", "PEF", "SRW"].indexOf(f) >= 0
    }
}
