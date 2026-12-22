pragma Singleton
import QtQuick

// 清新自然薄荷绿主题配色与尺寸令牌
QtObject {
    // 核心背景与卡片色
    readonly property color bgWindow: "#F4F9F6"
    readonly property color bgCard: "#FFFFFF"
    readonly property color bgDropZone: "#EDF7F1"
    readonly property color bgDropZoneHover: "#E1F3E9"
    readonly property color bgSubtle: "#F8FBFA"

    // 品牌主色（薄荷绿）
    readonly property color primary: "#12B886"
    readonly property color primaryHover: "#0CA678"
    readonly property color primaryPressed: "#099268"
    readonly property color primarySoft: "#E6FCF5"
    readonly property color primaryText: "#087F5B"

    // 状态语义色
    readonly property color warningSoft: "#FFF9DB"
    readonly property color warningText: "#D97706"
    readonly property color dangerSoft: "#FFF5F5"
    readonly property color dangerText: "#E03131"
    readonly property color infoSoft: "#E7F5FF"
    readonly property color infoText: "#1971C2"

    // 文字色
    readonly property color textMain: "#1F2937"
    readonly property color textSecondary: "#4B5563"
    readonly property color textMuted: "#6B7280"
    readonly property color textOnPrimary: "#FFFFFF"

    // 边框色
    readonly property color borderDropZone: "#A7DFC0"
    readonly property color borderSubtle: "#E5ECE8"
    readonly property color borderStrong: "#D1DDD6"

    // 字体与字号（Windows 使用微软雅黑，Android 等其他平台自动回退至系统默认无衬线字体）
    readonly property string fontFamily: Qt.platform.os === "windows" ? "Microsoft YaHei UI" : ""
    readonly property int fontTitle: 14
    readonly property int fontSection: 13
    readonly property int fontBody: 12
    readonly property int fontCaption: 11

    // 圆角与间距令牌
    readonly property int radiusCard: 8
    readonly property int radiusControl: 5
    readonly property int radiusBadge: 4
    readonly property int radiusButton: 6
    readonly property int spacingUnit: 8
}
