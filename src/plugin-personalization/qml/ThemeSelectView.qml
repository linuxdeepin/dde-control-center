// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.15
import QtQuick.Window 2.15
import QtQuick.Controls 2.3
import QtQuick.Layouts 1.15

import org.deepin.dcc 1.0
import org.deepin.dtk 1.0 as D

FocusScope {
    Accessible.id: "ThemeSelectView_FocusScope"
    id: root
    activeFocusOnTab: true

    property alias currentIndex: listview.currentIndex
    property alias count: listview.count

    function incrementCurrentIndex() {
        listview.incrementCurrentIndex()
    }

    function decrementCurrentIndex() {
        listview.decrementCurrentIndex()
    }

    // "More Wallpapers" opens the app store, so it is only there when the store is
    readonly property bool canDownloadTheme: dccData.worker.canDownloadTheme()
    readonly property int extraItemCount: canDownloadTheme ? 1 : 0

    property int focusedThemeIndex: 0
    // 记录上次的模型数量，用于判断是否真正需要重置焦点
    property int lastModelCount: dccData.model.globalThemeViewModel ? dccData.model.globalThemeViewModel.rowCount() : 0
    property bool hadLostFocus: false

    onActiveFocusChanged: {
        if (activeFocus) {
            if (hadLostFocus) {
                focusedThemeIndex = 0
                hadLostFocus = false
            }
        } else {
            hadLostFocus = true
        }
    }

    Keys.onLeftPressed: {
        if (focusedThemeIndex > 0) {
            focusedThemeIndex--
            var pageIndex = Math.floor(focusedThemeIndex / (listview.gridMaxColumns * listview.gridMaxRows))
            if (pageIndex !== listview.currentIndex) {
                listview.currentIndex = pageIndex
            }
        }
    }

    Keys.onRightPressed: {
        var totalCount = dccData.model.globalThemeViewModel.rowCount() + root.extraItemCount
        if (focusedThemeIndex < totalCount - 1) {
            focusedThemeIndex++
            var pageIndex = Math.floor(focusedThemeIndex / (listview.gridMaxColumns * listview.gridMaxRows))
            if (pageIndex !== listview.currentIndex) {
                listview.currentIndex = pageIndex
            }
        }
    }

    Keys.onUpPressed: {
        if (focusedThemeIndex >= listview.gridMaxColumns) {
            focusedThemeIndex -= listview.gridMaxColumns
        }
    }

    Keys.onDownPressed: {
        var totalCount = dccData.model.globalThemeViewModel.rowCount() + root.extraItemCount
        if (focusedThemeIndex + listview.gridMaxColumns < totalCount) {
            focusedThemeIndex += listview.gridMaxColumns
        }
    }

    Keys.onReturnPressed: activateCurrentItem()
    Keys.onEnterPressed: activateCurrentItem()
    Keys.onSpacePressed: activateCurrentItem()

    // IdRole value from ThemeViewModel::UserDataRole (Qt::UserRole + 0x101 = 0x201)
    readonly property int themeIdRole: 0x201

    function activateCurrentItem() {
        var totalThemes = dccData.model.globalThemeViewModel.rowCount()
        if (focusedThemeIndex < totalThemes) {
            var themeId = dccData.model.globalThemeViewModel.data(dccData.model.globalThemeViewModel.index(focusedThemeIndex, 0), themeIdRole)
            listview.selectTheme = themeId
            dccData.worker.setGlobalTheme(themeId)
        } else if (canDownloadTheme) {
            // "More Wallpapers" button
            dccData.worker.goDownloadTheme()
        }
    }

    // 使用Item容器，支持触控板手势和鼠标拖拽翻页
    // MouseArea处理wheel事件，ListView处理拖拽
    Item {
        Accessible.id: "ThemeSelectView_Item"
        anchors.fill: parent

        // ListView放在前面（底层），处理鼠标拖拽翻页
        ListView {
            id: listview
            Accessible.id: "ThemeSelectView_ListView"
            anchors.fill: parent

            // 启用交互性以支持鼠标拖拽翻页
            interactive: true
            focus: true

            // 132 = 130 + itemBorderWidth
            readonly property int itemWidth: 132
            readonly property int itemHeight: 100
            readonly property int itemBorderWidth: 2
            readonly property int itemSpacing: 18
            readonly property int imageRectH: 86
            readonly property int imageRectW: itemWidth

            property int gridMaxColumns: Math.floor(listview.width / (itemWidth + itemSpacing))
            property int gridMaxRows: 2

            property string selectTheme: ""
            // At least one page: the themes may be loaded after the page is created
            model: Math.max(1, Math.ceil((root.lastModelCount + root.extraItemCount) / (2 * gridMaxColumns)))
            spacing: 0
            clip: true
            orientation: ListView.Horizontal
            layoutDirection: Qt.LeftToRight
            snapMode: ListView.SnapOneItem
            boundsBehavior: Flickable.StopAtBounds
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightFollowsCurrentItem: true
            highlightMoveDuration: 200
            highlightMoveVelocity: -1

            Connections {
                target: dccData.model.globalThemeViewModel
                function onModelReset() {
                    var newCount = dccData.model.globalThemeViewModel.rowCount()
                    // 只有当模型数量真正发生变化时才重置焦点
                    if (newCount !== root.lastModelCount) {
                        listview.selectTheme = ""
                        root.focusedThemeIndex = 0
                        root.lastModelCount = newCount
                    }
                }
            }

            delegate: Item {
                width: listview.width
                height: listview.height
                D.SortFilterModel {
                    id: sortedModel
                    model: dccData.model.globalThemeViewModel
                    property int pageIndex: index
                    property int maxCount: listview.gridMaxColumns * listview.gridMaxRows
                    lessThan: function(left, right) {
                        return left.index < right.index
                    }
                    filterAcceptsItem: function(item) {
                        return item.index >= index * maxCount && item.index < (index + 1) * maxCount
                    }
                    onMaxCountChanged: {
                        sortedModel.update()
                    }

                    delegate: Rectangle {
                        Accessible.id: "ThemeSelectView_Card_" + model.id
                        Accessible.role: Accessible.ListItem
                        Accessible.checked: delegateRoot.isCurrent
                        id: delegateRoot
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        color: "transparent"
                        ToolTip.visible: mouseArea.containsMouse && model.toolTip !== ""
                        ToolTip.text: model.toolTip
                        ToolTip.delay: 300
                        property bool isCurrent: listview.selectTheme === "" ? model.checked : listview.selectTheme === model.id
                        property bool isFocused: root.activeFocus && root.focusedThemeIndex === model.index

                        ColumnLayout {
                            width: listview.itemWidth
                            height: listview.itemHeight
                            anchors.centerIn: parent

                            Rectangle {
                                Layout.preferredHeight: listview.imageRectH
                                Layout.preferredWidth: listview.imageRectW
                                border.width: 2
                                border.color: delegateRoot.isCurrent || delegateRoot.isFocused ? D.DTK.platformTheme.activeColor : "transparent"
                                color: "transparent"
                                radius: 8

                                Image {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    smooth: true
                                    source: model.pic
                                    sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                                    asynchronous: true
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                            }

                            Text {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                text: model.name
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                font: D.DTK.fontManager.t9
                                color: delegateRoot.isCurrent ? D.DTK.platformTheme.activeColor : this.palette.windowText
                            }
                        }
                        MouseArea {
                            id: mouseArea
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: {
                                root.focusedThemeIndex = model.index
                                listview.selectTheme = model.id
                                dccData.worker.setGlobalTheme(model.id)
                            }
                        }
                    }
                }
                GridLayout {
                    id: gridLayout
                    anchors.left: parent.left
                    property int contentCount: repeater.count + root.extraItemCount
                    width: contentCount < columns ? contentCount * (listview.itemWidth + listview.itemSpacing) : parent.width
                    height: contentCount <= columns ? parent.height / 2 : parent.height
                    rowSpacing: 0
                    columnSpacing: 0
                    rows: listview.gridMaxRows
                    columns: listview.gridMaxColumns
                    Repeater {
                        id: repeater
                        model: sortedModel
                    }

                    Rectangle {
                        Accessible.id: "ThemeSelectView_MoreWallpapers"
                        Accessible.role: Accessible.Button
                        Accessible.onPressAction: dccData.worker.goDownloadTheme()
                        id: moreWallpapersItem
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        visible: root.canDownloadTheme && index === listview.model - 1
                        color: "transparent"
                        property int itemGlobalIndex: root.lastModelCount
                        property bool isFocused: root.activeFocus && root.focusedThemeIndex === itemGlobalIndex

                        ColumnLayout {
                            width: listview.itemWidth
                            height: listview.itemHeight
                            anchors.centerIn: parent

                            Item {
                                Layout.preferredHeight: listview.imageRectH
                                Layout.preferredWidth: listview.imageRectW

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: listview.itemBorderWidth + 1
                                    color: "transparent"
                                    radius: 8
                                    border.width: moreWallpapersItem.isFocused ? 2 : 0
                                    border.color: moreWallpapersItem.isFocused ? D.DTK.platformTheme.activeColor : "transparent"

                                    Image {
                                        anchors.fill: parent
                                        anchors.margins: moreWallpapersItem.isFocused ? 2 : 0
                                        mipmap: true
                                        source: D.DTK.themeType === D.ApplicationHelper.LightType ?
                                            "qrc:/icons/download_more_light.png" : "qrc:/icons/download_more_dark.png"
                                    }
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                            }

                            Text {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                text: qsTr("More Wallpapers")
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: this.palette.windowText
                                font: D.DTK.fontManager.t9
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                dccData.worker.goDownloadTheme()
                            }
                        }
                    }
                }
            }
        }

        // MouseArea放在后面（上层），处理wheel事件
        // acceptedButtons: Qt.NoButton 让鼠标按钮事件穿透到ListView
        MouseArea {
            anchors.fill: parent
            scrollGestureEnabled: false
            acceptedButtons: Qt.NoButton

            onWheel: function(wheel) {
                // 使用angleDelta判断滚动方向（单位：1/8度）
                var xDelta = wheel.angleDelta.x / 8
                var yDelta = wheel.angleDelta.y / 8

                // 判断滚动方向：水平翻页，垂直传递给父组件
                if (Math.abs(xDelta) > Math.abs(yDelta)) {
                    // 水平滚动 - 双指左右滑动或鼠标滚轮，翻页
                    var toPage = (xDelta > 0) ? -1 : 1
                    if (toPage < 0 && listview.currentIndex > 0) {
                        listview.decrementCurrentIndex()
                    } else if (toPage > 0 && listview.currentIndex < listview.count - 1) {
                        listview.incrementCurrentIndex()
                    }
                    wheel.accepted = true  // 拦截事件
                } else {
                    // 垂直滚动 - 双指上下滑动或鼠标滚轮，传递给父组件
                    wheel.accepted = false  // 不拦截，让父组件处理
                }
            }
        }
    }
}
