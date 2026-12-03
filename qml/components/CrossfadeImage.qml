import QtQuick 6.2

// 双图层淡入淡出图片。
// 支持低清占位（lowResSource）：切换照片时立即显示目标照片的低像素缩略图，
// 清晰图异步解码完成后淡入覆盖；旧图立即释放，不残留上一张。
Item {
    id: root

    property string source: ""
    property string lowResSource: ""          // 低像素缩略图（可空）
    property bool clearOnSwitch: false        // true：切换时立即清掉旧图，不保留
    property int duration: 260
    property var fillMode: Image.PreserveAspectFit

    readonly property bool ready: currentImage.status === Image.Ready
    readonly property bool failed: currentImage.status === Image.Error
    readonly property bool busy: source !== "" && currentImage.status !== Image.Ready
                                              && currentImage.status !== Image.Error
    readonly property var currentImage: showingA ? imageA : imageB
    readonly property var incomingImage: showingA ? imageB : imageA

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

        if (root.clearOnSwitch) {
            // 不保留上一张：旧图立即清空，由低清占位层接管等待期
            currentImage.opacity = 0
            currentImage.source = ""
        }

        const target = incomingImage
        target.source = path
        if (target.status === Image.Ready) commit()
    }

    function handleStatus(img) {
        if (pendingSource === "") return
        if (img !== incomingImage) return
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
