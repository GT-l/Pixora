import QtQuick 6.2

// Pixora 视觉主题 —— 「暗房灯箱」方向（v1.5.0，apple-design skill 重设计）
//
// 设计论点（不是默认配色，是需求推导出来的）：
//   照片管理软件里唯一该亮的东西是照片本身。界面必须退到中性灰里，
//   这样用户判断照片色偏时不会被 UI 的色相带偏——这也是 Lightroom / Capture One
//   都坚持中性灰阶的原因。因此：
//     1. 所有界面底色是**中性灰**（R≈G≈B），不偏蓝紫（旧版 #0D0F14 / #141821 偏蓝）。
//     2. 强调色只做两件事：选中/焦点用冷蓝，星级与「保留」用琥珀。
//     3. 渐变只留给唯一的 signature 按钮（开始审阅），其余一律纯色。
//   依据：dark-mode.md › Dark Mode colors（"In rare cases, consider using only a dark
//   appearance... for an app that supports immersive media viewing"——照片审阅正属此类，
//   故本应用保持永久深色；v1.6 起仅允许用户换强调色，中性灰底板不变）。
//
// v1.6 主题色：accent 由 App.themeAccent 下发（QSettings ui/accent 持久化），
// 所有 PixoraTheme 实例共同绑定，切换后全窗口即时生效。
//
// 无障碍（accessibility.md › Contrast；颜色值实测，非估算）：
//   text      #F2F2F3 on bg #0B0B0C = 17.59:1
//   textSub   #A6A6AB on surface #141416 = 7.59:1
//   textMuted #8A8A90 on surface #141416 = 5.36:1   ← 旧版 #667187 只有 3.90:1，不达标
//   accent    #7AA2FF on surface #141416 = 7.39:1
//   star      #F5A524 on surface #141416 = 9.02:1
//   danger    #FF6B6B on surface #141416 = 6.63:1
//   小字（<18pt 非粗体）要求 ≥4.5:1，以上全部通过。
QtObject {
    // ---- 表面（中性灰阶，R≈G≈B，不带色相） ----
    readonly property color bg: "#0B0B0C"            // 内容区：灯箱底
    readonly property color bgDeep: "#070708"
    readonly property color surface: "#141416"        // 侧栏 / 检查器
    readonly property color surfaceLight: "#1C1C1F"   // 控件底
    readonly property color surfaceHover: "#26262A"
    readonly property color card: "#17171A"
    readonly property color cardHover: "#1F1F23"

    readonly property color border: "#2A2A2E"
    readonly property color borderStrong: "#3C3C42"

    // ---- 文字（三级标签色，全部 ≥4.5:1） ----
    readonly property color text: "#F2F2F3"
    readonly property color textSub: "#A6A6AB"
    readonly property color textMuted: "#8A8A90"

    // ---- 强调与信号（一个颜色只表示一件事） ----
    // 用户可选强调色；星级/危险/成功保持语义色，不随主题变化。
    property color accent: App.themeAccent            // 选中 / 焦点 / 链接
    readonly property color accentHover: Qt.lighter(accent, 1.22)
    readonly property color accentSoft: Qt.darker(accent, 3.2)   // 选中态底色
    readonly property color accent2: accent                       // 兼容旧引用
    readonly property color star: "#F5A524"           // 星级与「保留」
    readonly property color starSoft: "#3A2A0E"
    readonly property color danger: "#FF6B6B"
    readonly property color success: "#4ADE80"
    readonly property color warning: "#F5A524"

    // 强调色底上的文字：按相对亮度自动选深/浅，保证对比度
    function readableOn(c) {
        const lum = 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b
        return lum > 0.48 ? "#0B0B0C" : "#F2F2F3"
    }
    readonly property color onAccent: readableOn(accent)

    // ---- 尺寸（desktop 默认控件 28×28，最小 20×20 —— accessibility.md › Controls） ----
    readonly property int radius: 6          // 标准控件圆角（与工具栏圆角同心）
    readonly property int radiusSm: 4
    readonly property int radiusLg: 10
    readonly property int radiusXl: 14

    readonly property int controlHeight: 28
    readonly property int controlHeightLarge: 34
    readonly property int hitMinimum: 20      // 最小可点区域

    readonly property int toolbarHeight: 64
    readonly property int filterHeight: 52
    readonly property int statusHeight: 26
    readonly property int panelWidth: 248
    readonly property int previewWidth: 320

    // ---- 字号阶梯（desktop 默认 13pt，最小 10pt —— typography.md） ----
    readonly property int fontCaption: 10
    readonly property int fontBody: 11
    readonly property int fontControl: 12
    readonly property int fontTitle: 15
    readonly property int fontDisplay: 20

    readonly property var labelColors: ["transparent", "#FF6B6B", "#FF9F43", "#F5A524", "#4ADE80", "#5BB8FF", "#B48CFF"]

    // RAW 格式判定：UI 角标与「缩略图未就绪时是否直读原文件」策略共用。
    // RAW 原文件用 QML Image 直读必定失败（Qt 无通用 RAW 解码器），
    // 必须等 image provider 从内嵌 JPEG 生成缩略图，否则界面会误报「无法解码」。
    function isRawFormat(format) {
        const f = String(format || "").toUpperCase()
        return ["DNG", "CR2", "CR3", "NEF", "ARW", "RAF", "ORF", "RW2", "CRW", "NRW", "PEF", "SRW"].indexOf(f) >= 0
    }

    // 颜色标签名（与 PixoraTypes::colorLabelName 一致）
    function labelName(index) {
        const names = ["无标签", "红色", "橙色", "黄色", "绿色", "蓝色", "紫色"]
        return names[index] || names[0]
    }
}
