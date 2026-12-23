import QtQuick
import QtQuick.Layouts
import ImageConverter

// 元数据控制分区（专业模式显示）：细粒度保留或剥离 EXIF / GPS / ICC / XMP
ColumnLayout {
    id: root

    readonly property var caps: converterController.formatCapabilities(conversionSettings.targetFormat)

    spacing: 10
    Layout.fillWidth: true

    Text {
        text: qsTr("元数据控制")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.textMain
    }

    StyledSwitch {
        label: qsTr("保留 EXIF 信息")
        description: qsTr("相机型号、光圈、快门与拍摄时间")
        checked: conversionSettings.keepExif
        onToggled: function(state) {
            conversionSettings.keepExif = state
        }
    }

    StyledSwitch {
        label: qsTr("保留 GPS 位置")
        description: conversionSettings.keepExif
            ? qsTr("建议分享图片时关闭以保护隐私")
            : qsTr("需先开启「保留 EXIF 信息」")
        checked: conversionSettings.keepExif && conversionSettings.keepGps
        controlEnabled: conversionSettings.keepExif
        onToggled: function(state) {
            conversionSettings.keepGps = state
        }
    }

    StyledSwitch {
        label: qsTr("保留 ICC 配置文件")
        description: root.caps.icc ? "" : qsTr("%1 当前不写入 ICC 配置").arg(conversionSettings.targetFormatName)
        checked: root.caps.icc && conversionSettings.keepIcc
        controlEnabled: root.caps.icc
        onToggled: function(state) {
            conversionSettings.keepIcc = state
        }
    }

    StyledSwitch {
        label: qsTr("保留 XMP 元数据")
        checked: conversionSettings.keepXmp
        onToggled: function(state) {
            conversionSettings.keepXmp = state
        }
    }
}
