import QtQuick 6.2
import QtQuick.Controls 6.2
import QtQuick.Layouts 6.2

// 筛选栏：两行结构（v1.5.0 重设计）。
//
// 为什么星级和颜色是平铺按钮组而不是下拉框：
//   pop-up-buttons.md › Best practices 明确 pop-up button 只适合「互斥选项」，
//   多选场景应改用 pull-down button；用户进一步要求平铺。
//   平铺有三个实际收益：一次点击即生效（不用先展开再选）、多档可同时点亮
//   （修掉「选多种星级只导出一档」的根因）、状态一眼可见。
//   因此：星级 = 5 星 + 未评级的多选 toggle；颜色 = 6 色点多选 toggle；
//   排序保留 pop-up（互斥，HIG 推荐场景）；状态用 segmented（互斥）。
//
// 无障碍：每个 toggle 的可点区域 24×24（≥ 桌面最小 20×20），
//   选中态同时改变形状（描边/实心）而非只靠颜色 —— accessibility.md
//   "Nothing is conveyed by color alone"；每个控件都有 ToolTip 文字标签。
Rectangle {
    id: root
    color: theme.bg
    property var theme: PixoraTheme {}
    property var icons: PixoraIcons {}

    // 1 = 列表, 2 = 缩略图
    property int viewMode: 2
    signal viewModeRequested(int mode)

    // 供 main.qml 在外部需要时调用（空状态里的「重置筛选」）
    function resetAll() {
        searchField.text = ""
        App.filtered.clear()
        App.filtered.setSortKey(0)
        App.filtered.setAscending(true)
        resetButton.justReset = true
        resetFeedback.restart()
    }

    // 供快捷键 Ctrl+F 与数字键守卫使用
    readonly property bool searchFocused: searchField.activeFocus
    function focusSearch() { searchField.forceActiveFocus() }

    implicitHeight: 76

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 8
        anchors.bottomMargin: 8
        spacing: 6

        // ---------------------------------------------------------------
        // 第一行：位置标题 + 搜索 + 排序 + 重置 + 视图切换
        // ---------------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 120
                spacing: 1
                Label {
                    Layout.fillWidth: true
                    text: App.currentFolder !== "" ? App.currentFolder : qsTr("尚未打开文件夹")
                    color: theme.text
                    font.pixelSize: theme.fontControl
                    font.bold: true
                    elide: Text.ElideMiddle
                }
                Label {
                    text: qsTr("%1 张照片 · 已选 %2 张")
                          .arg(App.filtered.count)
                          .arg(App.photos.selectedCount)
                    color: theme.textMuted
                    font.pixelSize: theme.fontCaption
                }
            }

            TextField {
                id: searchField
                Layout.preferredWidth: 170
                Layout.preferredHeight: theme.controlHeight
                placeholderText: qsTr("搜索文件名 / 路径")
                color: theme.text
                placeholderTextColor: theme.textMuted
                font.pixelSize: theme.fontBody
                selectByMouse: true
                leftPadding: 28
                rightPadding: 8
                onTextChanged: App.filtered.setSearchText(text)
                background: Rectangle {
                    radius: theme.radius
                    color: theme.surfaceLight
                    border.width: 1
                    border.color: searchField.activeFocus ? theme.accent : theme.border
                    PixoraGlyph {
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: root.icons.search
                        color: theme.textMuted
                        width: 13; height: 13
                    }
                }
            }

            // 排序：互斥选项 → pop-up button（HIG 推荐场景）
            PixoraComboBox {
                id: sortCombo
                Layout.preferredWidth: 92
                Layout.preferredHeight: theme.controlHeight
                model: [qsTr("文件名"), qsTr("大小"), qsTr("时间"), qsTr("尺寸"), qsTr("星级"), qsTr("拍摄")]
                onActivated: function(index) { App.filtered.setSortKey(index) }
                Connections {
                    target: App.filtered
                    function onSortChanged() {
                        if (sortCombo.currentIndex !== App.filtered.sortKey)
                            sortCombo.currentIndex = App.filtered.sortKey
                    }
                }
                ToolTip.visible: hovered
                ToolTip.text: qsTr("排序依据")
            }

            // 升序 / 降序
            Rectangle {
                Layout.preferredWidth: theme.controlHeight
                Layout.preferredHeight: theme.controlHeight
                radius: theme.radius
                color: sortDirMouse.containsMouse ? theme.surfaceHover : theme.surfaceLight
                border.width: 1
                border.color: theme.border
                PixoraGlyph {
                    anchors.centerIn: parent
                    glyph: App.filtered.ascending ? root.icons.arrowUp : root.icons.arrowDown
                    color: theme.textSub
                    width: 14; height: 14
                }
                MouseArea {
                    id: sortDirMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: App.filtered.setAscending(!App.filtered.ascending)
                }
                ToolTip.visible: sortDirMouse.containsMouse
                ToolTip.text: App.filtered.ascending ? qsTr("当前升序，点击改为降序")
                                                     : qsTr("当前降序，点击改为升序")
            }

            Button {
                id: resetButton
                property bool justReset: false
                readonly property bool hasAnythingToReset:
                    App.filtered.active || searchField.text !== ""
                    || App.filtered.sortKey !== 0 || !App.filtered.ascending

                text: justReset ? qsTr("已重置") : qsTr("重置筛选")
                Layout.preferredHeight: theme.controlHeight
                leftPadding: 10
                rightPadding: 10
                enabled: hasAnythingToReset || justReset
                onClicked: root.resetAll()
                Timer {
                    id: resetFeedback
                    interval: 1200
                    onTriggered: resetButton.justReset = false
                }
                background: Rectangle {
                    radius: theme.radius
                    color: resetButton.justReset
                           ? theme.accentSoft
                           : (resetButton.enabled && resetButton.hovered ? theme.surfaceHover : "transparent")
                    border.width: 1
                    border.color: resetButton.enabled ? theme.border : "transparent"
                }
                contentItem: Text {
                    text: resetButton.text
                    color: resetButton.justReset
                           ? theme.accent
                           : (resetButton.enabled ? theme.textSub : theme.textMuted)
                    font.pixelSize: theme.fontBody
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                ToolTip.visible: hovered
                ToolTip.text: qsTr("清除搜索、星级、颜色、状态筛选，并恢复默认排序")
            }

            // 视图切换：segmented control（互斥两项）
            Rectangle {
                Layout.preferredWidth: 62
                Layout.preferredHeight: theme.controlHeight
                radius: theme.radius
                color: theme.surfaceLight
                border.width: 1
                border.color: theme.border

                Row {
                    anchors.fill: parent
                    anchors.margins: 2
                    spacing: 2
                    Repeater {
                        model: [
                            { mode: 2, glyph: root.icons.grid, tip: qsTr("缩略图") },
                            { mode: 1, glyph: root.icons.list, tip: qsTr("列表") }
                        ]
                        delegate: Rectangle {
                            required property var modelData
                            width: 27
                            height: parent.height
                            radius: theme.radiusSm
                            color: root.viewMode === modelData.mode
                                   ? theme.accentSoft
                                   : (viewMouse.containsMouse ? theme.surfaceHover : "transparent")
                            PixoraGlyph {
                                anchors.centerIn: parent
                                glyph: modelData.glyph
                                color: root.viewMode === modelData.mode ? theme.accent : theme.textMuted
                                width: 14; height: 14
                            }
                            MouseArea {
                                id: viewMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: root.viewModeRequested(modelData.mode)
                            }
                            ToolTip.visible: viewMouse.containsMouse
                            ToolTip.text: modelData.tip
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------
        // 第二行：平铺的星级 / 颜色 / 状态筛选
        // ---------------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Label {
                text: qsTr("星级")
                color: theme.textMuted
                font.pixelSize: theme.fontCaption
            }

            // 5 星多选
            Row {
                spacing: 2
                Repeater {
                    model: 5
                    delegate: Rectangle {
                        required property int index
                        width: 24
                        height: 24
                        radius: theme.radiusSm
                        // v1.5.1：直接绑定 ratings Q_PROPERTY，NOTIFY filterChanged 会触发重算
                        // 避免 hasRating() 作为 Q_INVOKABLE 函数不参与 QML 绑定依赖
                        readonly property bool starSelected: App.filtered.ratings.indexOf(starRow.rating) >= 0
                        color: starSelected
                               ? theme.starSoft
                               : (starMouse.containsMouse ? theme.surfaceHover : "transparent")
                        // 选中态：实心琥珀星；未选中：空心描边星 —— 形状变化而非只靠颜色
                        PixoraGlyph {
                            anchors.centerIn: parent
                            glyph: root.icons.star
                            filled: starSelected
                            color: starSelected ? theme.star : theme.textMuted
                            width: 15; height: 15
                        }
                        MouseArea {
                            id: starMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: App.filtered.toggleRating(starRow.rating)
                        }
                        ToolTip.visible: starMouse.containsMouse
                        ToolTip.text: qsTr("%1 星（可多选）").arg(starRow.rating)
                        // Repeater 的整数 model 会遮蔽 delegate 的 model role，
                        // 必须在 delegate 层自己算出星级值（v1.4.5 踩过的坑）
                        QtObject {
                            id: starRow
                            readonly property int rating: index + 1
                        }
                    }
                }
            }

            // 未评级
            Rectangle {
                width: 54
                height: 24
                radius: theme.radiusSm
                readonly property bool unratedSelected: App.filtered.ratings.indexOf(0) >= 0
                color: unratedSelected
                       ? theme.accentSoft
                       : (unratedMouse.containsMouse ? theme.surfaceHover : "transparent")
                border.width: unratedSelected ? 1 : 0
                border.color: theme.accent
                Text {
                    anchors.centerIn: parent
                    text: qsTr("未评级")
                    color: parent.unratedSelected ? theme.accent : theme.textMuted
                    font.pixelSize: theme.fontCaption
                }
                MouseArea {
                    id: unratedMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: App.filtered.toggleRating(0)
                }
                ToolTip.visible: unratedMouse.containsMouse
                ToolTip.text: qsTr("未评级的照片（可与星级同时选中）")
            }

            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 16; color: theme.border }

            Label {
                text: qsTr("颜色")
                color: theme.textMuted
                font.pixelSize: theme.fontCaption
            }

            Row {
                spacing: 2
                Repeater {
                    model: 6
                    delegate: Rectangle {
                        required property int index
                        width: 24
                        height: 24
                        radius: theme.radiusSm
                        color: colorMouse.containsMouse ? theme.surfaceHover : "transparent"
                        // v1.5.1：直接绑定 colorLabels Q_PROPERTY
                        readonly property bool labelSelected: App.filtered.colorLabels.indexOf(colorRow.value) >= 0
                        Rectangle {
                            anchors.centerIn: parent
                            width: labelSelected ? 14 : 11
                            height: width
                            radius: width / 2
                            color: theme.labelColors[colorRow.value]
                            // 未选中也要有描边：深色底上纯色点对比度不可靠
                            border.width: labelSelected ? 0 : 1
                            border.color: Qt.rgba(1, 1, 1, 0.28)
                        }
                        // 选中态：外圈环 —— 形状变化，不靠颜色单独表达
                        Rectangle {
                            anchors.centerIn: parent
                            width: 20
                            height: 20
                            radius: 10
                            color: "transparent"
                            border.width: labelSelected ? 2 : 0
                            border.color: theme.text
                        }
                        MouseArea {
                            id: colorMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: App.filtered.toggleColorLabel(colorRow.value)
                        }
                        ToolTip.visible: colorMouse.containsMouse
                        ToolTip.text: qsTr("%1（可多选）").arg(theme.labelName(colorRow.value))
                        QtObject {
                            id: colorRow
                            readonly property int value: index + 1
                        }
                    }
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 16; color: theme.border }

            Label {
                text: qsTr("状态")
                color: theme.textMuted
                font.pixelSize: theme.fontCaption
            }

            // 状态：互斥四项 → segmented control
            Row {
                spacing: 2
                Repeater {
                    model: [
                        { label: qsTr("全部"), value: -1 },
                        { label: qsTr("待审"), value: 0 },
                        { label: qsTr("保留"), value: 1 },
                        { label: qsTr("剔除"), value: 2 }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        width: 46
                        height: 24
                        radius: theme.radiusSm
                        color: App.filtered.reviewState === modelData.value
                               ? theme.accentSoft
                               : (stateMouse.containsMouse ? theme.surfaceHover : "transparent")
                        border.width: App.filtered.reviewState === modelData.value ? 1 : 0
                        border.color: theme.accent
                        Text {
                            anchors.centerIn: parent
                            text: modelData.label
                            color: App.filtered.reviewState === modelData.value ? theme.accent : theme.textSub
                            font.pixelSize: theme.fontCaption
                        }
                        MouseArea {
                            id: stateMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: App.filtered.setReviewState(modelData.value)
                        }
                        ToolTip.visible: stateMouse.containsMouse
                        ToolTip.text: modelData.label
                    }
                }
            }

            Item { Layout.fillWidth: true }
        }
    }

    // 底部分隔线
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: theme.border
    }
}
