import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import ImageConverter

// JHImageConverter 移动端主界面：适配 Android 触摸操作、安全区域与竖屏布局（可在桌面端用 --mobile 参数预览）
ApplicationWindow {
    id: mobileWindow

    visible: true
    width: 390
    height: 844
    minimumWidth: 320
    minimumHeight: 568
    title: qsTr("JHImageConverter - 移动版")
    color: Theme.bgWindow

    // 当前底部导航标签索引：0=任务队列，1=转换设置
    property int currentTab: 0

    // 错误详情弹窗文本
    property string errorDialogTitle: ""
    property string errorDialogBody: ""

    // 拦截 Android 系统返回键：优先关闭弹窗或返回任务页，避免误触直接退出
    onClosing: function(close) {
        if (errorDialog.opened) {
            errorDialog.close()
            close.accepted = false
            return
        }
        if (converterController.isAndroid && mobileWindow.currentTab !== 0) {
            mobileWindow.currentTab = 0
            close.accepted = false
        }
    }

    // 顶部状态栏安全区衬底（与标题栏同色，适配 Android 15/16 Edge-to-Edge）
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: SafeArea.margins.top
        color: Theme.bgCard
    }

    // 底部导航手势条安全区衬底（与底部导航栏同色）
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: SafeArea.margins.bottom
        color: Theme.bgCard
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: SafeArea.margins.top
        anchors.bottomMargin: SafeArea.margins.bottom
        anchors.leftMargin: SafeArea.margins.left
        anchors.rightMargin: SafeArea.margins.right
        spacing: 0

        // 顶部简洁移动标题栏
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 56
            color: Theme.bgCard

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 14
                spacing: 10

                Image {
                    source: "qrc:/qt/qml/ImageConverter/resources/icons/app_icon.svg"
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    fillMode: Image.PreserveAspectFit
                    sourceSize.width: 56
                    sourceSize.height: 56
                }

                ColumnLayout {
                    spacing: 1
                    Layout.fillWidth: true

                    Text {
                        text: "JHImageConverter"
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: Theme.textMain
                        elide: Text.ElideRight
                    }

                    Text {
                        text: qsTr("v%1 · 输出 %2").arg(converterController.appVersion).arg(conversionSettings.targetFormatName)
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                }

                // 精简 / 专业模式快速切换胶囊（仅在「转换设置」标签页显示，保持任务页简洁）
                SegmentedToggle {
                    visible: mobileWindow.currentTab === 1
                    Layout.preferredWidth: 116
                    implicitHeight: 32
                    options: [qsTr("精简"), qsTr("专业")]
                    currentIndex: conversionSettings.proMode ? 1 : 0
                    onIndexChangedByUser: function(idx) {
                        conversionSettings.proMode = (idx === 1)
                    }
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.borderSubtle
            }
        }

        // 主内容区（双标签切换）
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: mobileWindow.currentTab

            // 标签 0：任务队列页
            Item {
                // 空态引导（大触摸按钮选图）
                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    spacing: 14
                    visible: taskModel.count === 0

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        width: 84
                        height: 84
                        radius: 24
                        color: Theme.bgDropZone
                        border.width: 1
                        border.color: Theme.borderDropZone

                        Text {
                            anchors.centerIn: parent
                            text: "+"
                            font.pixelSize: 38
                            font.weight: Font.Light
                            color: Theme.primary
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("添加要转换的图片")
                        font.family: Theme.fontFamily
                        font.pixelSize: 17
                        font.weight: Font.DemiBold
                        color: Theme.textMain
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        lineHeight: 1.4
                        text: {
                            var defs = [
                                { code: 1, name: "JPG" },
                                { code: 2, name: "PNG" },
                                { code: 3, name: "WebP" },
                                { code: 4, name: "AVIF" },
                                { code: 5, name: "HEIC" },
                                { code: 6, name: "JXL" },
                                { code: 7, name: "TIFF" },
                                { code: 8, name: "BMP" }
                            ]
                            var names = []
                            for (var i = 0; i < defs.length; ++i) {
                                if (converterController.isFormatSupported(defs[i].code)) {
                                    names.push(defs[i].name)
                                }
                            }
                            return qsTr("支持 %1\n批量选择后一键转存至相册").arg(names.join(" / "))
                        }
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        color: Theme.textMuted
                    }

                    StyledButton {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        Layout.preferredHeight: 46
                        variant: "primary"
                        cornerRadius: 10
                        fontSize: 15
                        text: qsTr("从相册 / 文件选择图片")
                        onClicked: fileDialog.open()
                    }
                }

                // 已有任务时展示工具栏 + 虚拟化列表
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0
                    visible: taskModel.count > 0

                    // 顶部快捷操作条
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 12
                        Layout.topMargin: 10
                        Layout.bottomMargin: 8
                        spacing: 6

                        Text {
                            text: qsTr("队列（%1）").arg(taskModel.count)
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSection
                            font.weight: Font.DemiBold
                            color: Theme.textMain
                            Layout.fillWidth: true
                        }

                        StyledButton {
                            text: qsTr("+ 添加")
                            variant: "secondary"
                            implicitHeight: 34
                            fontSize: Theme.fontCaption
                            onClicked: fileDialog.open()
                        }

                        StyledButton {
                            visible: taskModel.failedCount > 0 && !converterController.isRunning
                            text: qsTr("重试失败")
                            variant: "ghost"
                            implicitHeight: 34
                            fontSize: Theme.fontCaption
                            onClicked: {
                                if (taskModel.resetFailedTasks() > 0) {
                                    converterController.startBatchConvert()
                                }
                            }
                        }

                        StyledButton {
                            visible: taskModel.completedCount > 0 && !converterController.isRunning
                            text: qsTr("移除已完成")
                            variant: "ghost"
                            implicitHeight: 34
                            fontSize: Theme.fontCaption
                            onClicked: taskModel.clearCompleted()
                        }

                        StyledButton {
                            visible: !converterController.isRunning
                            text: qsTr("清空")
                            variant: "danger"
                            implicitHeight: 34
                            fontSize: Theme.fontCaption
                            onClicked: taskModel.clearAll()
                        }
                    }

                    ListView {
                        id: mobileTaskList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.leftMargin: 12
                        Layout.rightMargin: 12
                        spacing: 8
                        clip: true
                        bottomMargin: 12
                        model: taskModel

                        delegate: MobileTaskItem {
                            width: mobileTaskList.width
                            onErrorClicked: function(name, message) {
                                mobileWindow.errorDialogTitle = name
                                mobileWindow.errorDialogBody = message
                                errorDialog.open()
                            }
                        }
                    }
                }
            }

            // 标签 1：转换设置页（复用核心 sections/ 组件）
            Flickable {
                contentWidth: width
                contentHeight: settingsCol.implicitHeight + 40
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ColumnLayout {
                    id: settingsCol
                    width: parent.width - 24
                    x: 12
                    y: 12
                    spacing: 12

                    // 输出格式卡片
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: formatGrid.implicitHeight + 28
                        radius: Theme.radiusCard
                        color: Theme.bgCard
                        border.width: 1
                        border.color: Theme.borderSubtle

                        FormatGrid {
                            id: formatGrid
                            anchors.fill: parent
                            anchors.margins: 14
                        }
                    }

                    // 编码参数卡片
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: encoderSection.implicitHeight + 28
                        radius: Theme.radiusCard
                        color: Theme.bgCard
                        border.width: 1
                        border.color: Theme.borderSubtle

                        EncoderSection {
                            id: encoderSection
                            anchors.fill: parent
                            anchors.margins: 14
                        }
                    }

                    // 图像变换卡片（旋转、翻转、灰度图、透明边缘裁剪）
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: transformSection.implicitHeight + 28
                        radius: Theme.radiusCard
                        color: Theme.bgCard
                        border.width: 1
                        border.color: Theme.borderSubtle

                        TransformSection {
                            id: transformSection
                            anchors.fill: parent
                            anchors.margins: 14
                        }
                    }

                    // 尺寸与重采样卡片
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: resizeSection.implicitHeight + 28
                        radius: Theme.radiusCard
                        color: Theme.bgCard
                        border.width: 1
                        border.color: Theme.borderSubtle

                        ResizeSection {
                            id: resizeSection
                            anchors.fill: parent
                            anchors.margins: 14
                        }
                    }

                    // 色彩管理卡片（专业模式）
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: colorSection.implicitHeight + 28
                        radius: Theme.radiusCard
                        color: Theme.bgCard
                        border.width: 1
                        border.color: Theme.borderSubtle
                        visible: conversionSettings.proMode

                        ColorSection {
                            id: colorSection
                            anchors.fill: parent
                            anchors.margins: 14
                        }
                    }

                    // 元数据控制卡片
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: metadataSection.implicitHeight + 28
                        radius: Theme.radiusCard
                        color: Theme.bgCard
                        border.width: 1
                        border.color: Theme.borderSubtle

                        MetadataSection {
                            id: metadataSection
                            anchors.fill: parent
                            anchors.margins: 14
                        }
                    }

                    // 输出位置与通用偏好卡片
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: outputCol.implicitHeight + 28
                        radius: Theme.radiusCard
                        color: Theme.bgCard
                        border.width: 1
                        border.color: Theme.borderSubtle

                        ColumnLayout {
                            id: outputCol
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 10

                            Text {
                                text: qsTr("输出位置")
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSection
                                font.weight: Font.DemiBold
                                color: Theme.textMain
                            }

                            StyledSwitch {
                                label: converterController.isAndroid
                                    ? qsTr("保存到系统相册（Pictures/JHImageConverter）")
                                    : qsTr("输出到源文件目录")
                                checked: conversionSettings.outputToSourceDir
                                onToggled: function(state) {
                                    conversionSettings.outputToSourceDir = state
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                visible: !conversionSettings.outputToSourceDir

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 38
                                    radius: Theme.radiusControl
                                    color: Theme.bgWindow
                                    border.width: 1
                                    border.color: Theme.borderSubtle

                                    Text {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        text: conversionSettings.outputDir.length > 0
                                            ? conversionSettings.outputDir
                                            : qsTr("请选择输出目录…")
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontCaption
                                        color: conversionSettings.outputDir.length > 0 ? Theme.textMain : Theme.textMuted
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideMiddle
                                    }
                                }

                                StyledButton {
                                    text: qsTr("选择")
                                    variant: "secondary"
                                    implicitHeight: 38
                                    onClicked: outputDirDialog.open()
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                visible: conversionSettings.proMode && !(converterController.isAndroid && conversionSettings.outputToSourceDir)

                                Text {
                                    text: qsTr("重名处理")
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontBody
                                    color: Theme.textMain
                                    Layout.fillWidth: true
                                }

                                StyledComboBox {
                                    Layout.preferredWidth: 128
                                    model: [qsTr("自动重命名"), qsTr("覆盖原文件"), qsTr("跳过")]
                                    currentIndex: conversionSettings.conflictPolicy
                                    onActivated: function(idx) {
                                        conversionSettings.conflictPolicy = idx
                                    }
                                }
                            }

                            Text {
                                visible: conversionSettings.proMode && converterController.isAndroid && conversionSettings.outputToSourceDir
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: qsTr("保存到系统相册时，重名文件由 Android MediaStore 自动编号避免覆盖。")
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                                color: Theme.textMuted
                            }

                            StyledSwitch {
                                visible: conversionSettings.proMode
                                label: qsTr("仅在体积更小时保存")
                                description: qsTr("同格式且未改动像素时，若输出未变小则跳过")
                                checked: conversionSettings.onlyIfSmaller
                                onToggled: function(state) {
                                    conversionSettings.onlyIfSmaller = state
                                }
                            }

                            // 界面语言切换（与桌面端标题栏联动，实时热更新）
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Text {
                                    text: qsTr("界面语言")
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontBody
                                    color: Theme.textMain
                                    Layout.fillWidth: true
                                }

                                StyledComboBox {
                                    Layout.preferredWidth: 128
                                    model: languageManager.availableLanguages
                                    textRole: "label"
                                    currentIndex: {
                                        var langs = languageManager.availableLanguages
                                        for (var i = 0; i < langs.length; ++i) {
                                            if (langs[i].code === languageManager.currentLanguage) {
                                                return i
                                            }
                                        }
                                        return 0
                                    }
                                    onActivated: function(idx) {
                                        var langs = languageManager.availableLanguages
                                        if (idx >= 0 && idx < langs.length) {
                                            languageManager.setLanguage(langs[idx].code)
                                        }
                                    }
                                }
                            }

                            StyledButton {
                                Layout.fillWidth: true
                                Layout.topMargin: 4
                                implicitHeight: 38
                                variant: "ghost"
                                text: qsTr("恢复默认设置")
                                onClicked: conversionSettings.resetDefaults()
                            }
                        }
                    }
                }
            }
        }

        // 轻量状态提示条
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 26
            color: Theme.bgSubtle
            visible: converterController.statusMessage.length > 0

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 8

                Rectangle {
                    width: 6
                    height: 6
                    radius: 3
                    color: converterController.isScanning ? Theme.warningText : Theme.primary
                }

                Text {
                    text: converterController.statusMessage
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    color: Theme.textMuted
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
            }
        }

        // 常驻底部转换操作栏
        MobileOutputBar {
            Layout.fillWidth: true
            showQuickFormatBar: mobileWindow.currentTab === 0
        }

        // 底部导航切换栏（任务 / 设置）
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 54
            color: Theme.bgCard

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.borderSubtle
            }

            RowLayout {
                anchors.fill: parent
                spacing: 0

                // Tab 0：任务
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: "transparent"

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 3

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            width: 24
                            height: 3
                            radius: 2
                            color: mobileWindow.currentTab === 0 ? Theme.primary : "transparent"
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: taskModel.count > 0 ? qsTr("任务 (%1)").arg(taskModel.count) : qsTr("任务")
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: mobileWindow.currentTab === 0 ? Font.DemiBold : Font.Normal
                            color: mobileWindow.currentTab === 0 ? Theme.primaryText : Theme.textMuted
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: mobileWindow.currentTab = 0
                    }
                }

                // Tab 1：设置
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: "transparent"

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 3

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            width: 24
                            height: 3
                            radius: 2
                            color: mobileWindow.currentTab === 1 ? Theme.primary : "transparent"
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("转换设置")
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: mobileWindow.currentTab === 1 ? Font.DemiBold : Font.Normal
                            color: mobileWindow.currentTab === 1 ? Theme.primaryText : Theme.textMuted
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: mobileWindow.currentTab = 1
                    }
                }
            }
        }
    }

    // 多选图片对话框（Android 上调用系统相册/文件选择器）
    FileDialog {
        id: fileDialog
        title: qsTr("选择要转换的图片")
        fileMode: FileDialog.OpenFiles
        nameFilters: converterController.nameFilters()
        onAccepted: {
            converterController.addUrls(selectedFiles)
            mobileWindow.currentTab = 0
        }
    }

    // 自定义输出目录对话框
    FolderDialog {
        id: outputDirDialog
        title: qsTr("选择输出目录")
        onAccepted: converterController.setOutputDirFromUrl(selectedFolder)
    }

    // 错误详情对话框（替代桌面端 Hover ToolTip）
    Dialog {
        id: errorDialog
        anchors.centerIn: parent
        width: Math.min(mobileWindow.width - 40, 360)
        modal: true
        standardButtons: Dialog.Ok
        title: mobileWindow.errorDialogTitle

        Text {
            width: parent.width
            text: mobileWindow.errorDialogBody
            wrapMode: Text.Wrap
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textSecondary
        }
    }
}
