import QtQuick 6.2

// 双图层淡入淡出图片。
// 支持低清占位（lowResSource）：切换照片时立即显示目标照片的低像素缩略图，
// 清晰图异步解码完成后淡入覆盖。
// B1「先立后破」：切换时保留旧图层画面，直到新图 Ready 后交叉淡入完成才清旧层——
// 任何时刻至少有一层可见画面，杜绝切换瞬间的空帧闪烁。
Item {
    id: root

    property string source: ""
    property string lowResSource: ""          // 低像素缩略图（可空）
    property bool clearOnSwitch: true         // true：新图就绪并淡入后清掉旧层（默认；先立后破）
    property int duration: 260
    property var fillMode: Image.PreserveAspectFit

    readonly property bool ready: currentImage.status === Image.Ready
    readonly property bool failed: currentImage.status === Image.Error
    readonly property bool busy: source !== "" && currentImage.status !== Image.Ready
                                              && currentImage.status !== Image.Error
    readonly property var currentImage: showingA ? imageA : imageB
    readonly property var incomingImage: showingA ? imageB : imageA
    // B2：低清占位图是否已就绪（外层据此决定是否显示骨架）
    readonly property bool lowResReady: lowResImage.status === Image.Ready
    // B2：切换等待期旧帧是否仍可见（有旧帧时外层不显示骨架）
    readonly property bool oldFrameVisible: {
        const out = showingA ? imageB : imageA
        return pendingSource !== "" && out.source !== "" && out.opacity > 0.05
    }

    property bool showingA: true
    property string pendingSource: ""

    // 低清占位层：位于清晰图层之下
    Image {
        id: lowResImage
        anchors.fill: parent
        fillMode: root.fillMode
        asynchronous: true
        cache: true
        smooth: true
        source: root.lowResSource
        visible: root.lowResSource !== ""
        opacity: root.clearOnSwitch && !root.ready && !root.failed ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }

    Image {
        id: imageA
        anchors.fill: parent
        fillMode: root.fillMode
        asynchronous: true
        cache: true
        smooth: true
        opacity: 1
        onStatusChanged: root.handleStatus(this)
        Behavior on opacity { NumberAnimation { duration: root.duration; easing.type: Easing.OutCubic } }
    }

    Image {
        id: imageB
        anchors.fill: parent
        fillMode: root.fillMode
        asynchronous: true
        cache: true
        smooth: true
        opacity: 0
        onStatusChanged: root.handleStatus(this)
        Behavior on opacity { NumberAnimation { duration: root.duration; easing.type: Easing.OutCubic } }
    }

    function currentSource() { return String(root.currentImage.source) }

    function setSource(path) {
        if (path === currentSource() && root.pendingSource === "") return

        if (path === "") {
            imageA.source = ""
            imageB.source = ""
            showingA = true
            imageA.opacity = 1
            imageB.opacity = 0
            pendingSource = ""
            return
        }

        pendingSource = path

        // B1 先立后破：不再立即清掉旧图（旧实现会闪空帧）。
        // 旧层保持可见，等待新图解码；Ready 后 commit() 交叉淡入，
        // releaseTimer 在淡入完成后清掉旧层——任何时刻至少有一层画面。
        const target = incomingImage
        target.source = path
        if (target.status === Image.Ready) commit()
    }

    function handleStatus(img) {
        if (pendingSource === "") return
        if (img !== incomingImage) return
        // 连按守卫：等待期间目标源又被切换时，本次就绪的不是最新目标，不提交
        if (String(img.source) !== pendingSource) return
        // 解码失败也切换过去，让外层展示明确的错误提示
        if (img.status === Image.Ready || img.status === Image.Error) commit()
    }

    function commit() {
        if (pendingSource === "") return
        const outgoing = currentImage
        const incoming = incomingImage
        incoming.opacity = 1
        outgoing.opacity = 0
        showingA = !showingA
        pendingSource = ""
        releaseTimer.restart()
    }

    onSourceChanged: setSource(source)
    Component.onCompleted: setSource(source)

    Timer {
        id: releaseTimer
        interval: root.duration + 80
        repeat: false
        onTriggered: {
            // 只释放已经完全淡出的旧图层，避免快速切换时误清当前图片
            const outgoing = root.showingA ? imageB : imageA
            if (root.pendingSource === "" && outgoing.opacity === 0)
                outgoing.source = ""
        }
    }
}
