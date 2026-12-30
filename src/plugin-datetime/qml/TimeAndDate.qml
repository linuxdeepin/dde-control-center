// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls 2.0
import QtQuick.Layouts 1.15
import QtQml.Models 2.11
import org.deepin.dcc 1.0
import org.deepin.dtk 1.0 as D
import org.deepin.dtk.private 1.0 as P
import org.deepin.dtk.style 1.0 as DS

import ZoneInfoModel 1.0

// 时间和日期
DccObject {
    DccObject {
        accessibleId: "DatetimeDateTimeContent"
        id: dateTimeContent
        name: "dateTimeContent"
        parentName: "datetime"
        weight: 10
        pageType: DccObject.Item
        page: ColumnLayout {
            FontLoader {
                id: webFont
                source: "qrc:/builtin-font/resource/Outfit-Light.ttf"
            }

            Label {
                id: timeLabel
                height: contentHeight
                Layout.leftMargin: 14
                Layout.topMargin: 10
                leftPadding: 0
                rightPadding: 0
                horizontalAlignment: Text.AlignLeft
                font {
                    pointSize: 32
                    family: webFont.font.family
                }
                text: dccData.currentTime
            }
            Label {
                id: dateLabel
                height: contentHeight
                Layout.leftMargin: 18
                leftPadding: 0
                rightPadding: 0
                horizontalAlignment: Text.AlignLeft
                font {
                    pointSize: 16
                    family: webFont.font.family
                }
                text: dccData.currentDate
            }
            Timer {
                interval: 500
                running: dateTimeContent.visible
                repeat: true
                onTriggered: {
                    dccData.updateCurrentTime()
                }
                onRunningChanged: {
                    if (running) {
                        dccData.updateCurrentTime()
                    }
                }
            }
        }
    }

    // 时间同步
    DccObject {
        name: "dateTimeGroup"
        parentName: "datetime"
        weight: 12
        pageType: DccObject.Item
        page: DccGroupView {}

        onParentItemChanged: item => {
            if (item) {
                item.topPadding = 10
                item.bottomPadding = 5
            }
        }

        DccObject {
            accessibleId: "DatetimeNtpSettings"
            id: ntpSettings
            property bool ntpOn: dccData.ntpEnabled
            name: "ntpSettings"
            parentName: "dateTimeGroup"
            displayName: qsTr("Auto sync time")
            weight: 10
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            page: Switch {
                Accessible.id: "TimeAndDate_Switch"
                checked: ntpSettings.ntpOn
                onCheckedChanged: {
                    dccData.ntpEnabled = checked
                }
            }
        }

        DccObject {
            accessibleId: "DatetimeDateAndTimeSettings"
            id: dateAndTimeSettings
            name: "dateAndTimeSettings"
            parentName: "dateTimeGroup"
            displayName: dccData.ntpEnabled ? qsTr("Ntp server") : qsTr("System date and time")
            weight: 12
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            property bool showCustom: false
            property string customAddr

            DccObject {
                id: dateTimeConfirm
                name: "confirm"
                parentName: "root/system/datetime/dateTimeGroup/dateAndTimeSettings"
                pageType: DccObject.Item
                canSearch: false
                page: Button {
                    property var dialog: null
                    Accessible.id: "DateTimeSettingDialog_Button_2"
                    text: qsTranslate("DateTimeSettingDialog", "Confirm")
                    font: D.DTK.fontManager.t6
                    highlighted: true
                    onClicked: {
                        if (dialog && visible && enabled
                                && dateTimeConfirm.visibleToApp && dateTimeConfirm.enabledToApp)
                            dialog.submit()
                    }
                }
            }

            page: Item {
                implicitWidth: dccData.ntpEnabled ? comboBox.implicitWidth : settingsButton.implicitWidth
                implicitHeight: dccData.ntpEnabled ? comboBox.implicitHeight : settingsButton.implicitHeight

                ComboBox {
                    id: comboBox
                    Accessible.id: "TimeAndDate_ComboBox"
                    property var serverList: dccData.ntpServerList
                    flat: true
                    padding: 10
                    rightPadding: padding + 6
                    visible: dccData.ntpEnabled
                    popup.implicitWidth: 220

                    anchors.fill: parent
                    hoverEnabled: true
                    model: serverList
                    popup.popupType: Popup.Window

                    // 以模型中的服务器地址为准同步界面状态，保证鉴权取消后界面正确回退
                    function syncFromModel() {
                        let index = serverList.indexOf(dccData.ntpServerAddress)
                        dateAndTimeSettings.showCustom = (index < 0)
                        if (index < 0) {
                            dateAndTimeSettings.customAddr = dccData.ntpServerAddress
                        } else {
                            dateAndTimeSettings.customAddr = ""
                        }
                        if (dccData.ntpServerAddress.length > 0)
                            dccData.previousServerAddress = dccData.ntpServerAddress
                        comboBox.currentIndex = index < 0 ? serverList.length - 1 : index
                    }

                    onActivated: function (index) {
                        if (dccData.ntpServerAddress.length > 0)
                            dccData.previousServerAddress = dccData.ntpServerAddress

                        dateAndTimeSettings.showCustom = (serverList[index] === qsTr("Customize"))
                        if (dateAndTimeSettings.showCustom) {
                            let savedCustomServer = dccData.getCustomNtpServer()
                            if (savedCustomServer.length > 0) {
                                dateAndTimeSettings.customAddr = savedCustomServer
                                dccData.ntpServerAddress = savedCustomServer
                            } else if (dateAndTimeSettings.customAddr.length > 0) {
                                dccData.ntpServerAddress = dateAndTimeSettings.customAddr
                            }
                            return
                        }

                        dccData.ntpServerAddress = serverList[index]
                    }

                    Component.onCompleted: {
                        let text = qsTr("Customize")
                        if (!comboBox.serverList.includes(text))
                            comboBox.serverList.push(text)

                        if (dccData.ntpServerAddress.length === 0 && dccData.previousServerAddress.length > 0) {
                            dccData.ntpServerAddress = dccData.previousServerAddress
                        }

                        syncFromModel()

                        if (!dateAndTimeSettings.showCustom) {
                            let savedCustomServer = dccData.getCustomNtpServer()
                            if (savedCustomServer.length > 0) {
                                dateAndTimeSettings.customAddr = savedCustomServer
                            }
                        }
                    }

                    Connections {
                        target: dccData
                        function onNtpServerAddressChanged() {
                            comboBox.syncFromModel()
                        }
                    }
                }

                Button {
                    id: settingsButton
                    Accessible.id: "TimeAndDate_Button"
                    visible: !dccData.ntpEnabled
                    anchors.fill: parent
                    property bool needShowDialog: false
                    text: qsTr("Settings")
                    implicitWidth: 60
                    implicitHeight: 30

                    Loader {
                        id: loader
                        active: settingsButton.needShowDialog
                        sourceComponent: DateTimeSettingDialog {
                            confirmAction: dateTimeConfirm
                            modificationAllowed: dateAndTimeSettings.visibleToApp
                                                 && dateAndTimeSettings.enabledToApp
                                                 && settingsButton.visible && settingsButton.enabled
                                                 && !dccData.ntpEnabled
                            onClosing: {
                                settingsButton.needShowDialog = false
                            }
                        }
                        onLoaded: {
                            item.show()
                        }
                    }

                    onClicked: {
                        settingsButton.needShowDialog = true
                    }
                }
            }
            onDeactive: {
                if (dateAndTimeSettings.showCustom &&
                        dateAndTimeSettings.customAddr.length === 0) {
                    dateAndTimeSettings.showCustom = false
                    if (dccData.previousServerAddress.length > 0) {
                        dccData.ntpServerAddress = dccData.previousServerAddress
                    }
                }
            }
        }
        DccObject {
            accessibleId: "DatetimeCustomNTPServer"
            id: customNTPServer
            name: "customNTPServer"
            parentName: "dateTimeGroup"
            displayName: qsTr("Server address")
            visible: dccData.ntpEnabled && dateAndTimeSettings.showCustom
            weight: 13
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            page: Item {
                id: item
                implicitHeight: 40
                implicitWidth: 300
                D.LineEdit {
                    Accessible.id: "TimeAndDate_LineEdit"
                    id: addr
                    implicitWidth: 200
                    text: dateAndTimeSettings.customAddr
                    placeholderText: qsTr("Required")
                    alertText: qsTr("The ntp server address cannot be empty")
                    alertDuration: 3000
                    horizontalAlignment: background.visible ? TextInput.AlignLeft : TextInput.AlignRight
                    anchors{
                        rightMargin: 5
                        right: editBtn.left
                        verticalCenter: parent.verticalCenter
                    }
                    rightPadding: (!addr.readOnly && addr.text.length > 0 ? addr.clearButton.width : 5)
                    onReadOnlyChanged: {
                        addr.background.visible = !addr.readOnly
                        addr.clearButton.visible = !addr.readOnly && text.length > 0
                        addr.focus = !addr.readOnly
                    }
                    onTextChanged: {
                        if (addr.showAlert && addr.text.length > 0) {
                            addr.showAlert = false
                        }
                    }
                    Component.onCompleted: {
                        Qt.callLater( function(){ addr.forceActiveFocus() } )
                        addr.readOnly = text.length > 0
                    }
                }
                D.IconButton {
                    Accessible.id: "TimeAndDate_IconButton_1"
                    id: editBtn
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    hoverEnabled: true
                    background: Rectangle {
                        anchors.fill: parent
                        property D.Palette pressedColor: D.Palette {
                            normal: Qt.rgba(0, 0, 0, 0.2)
                            normalDark: Qt.rgba(1, 1, 1, 0.25)
                        }
                        property D.Palette hoveredColor: D.Palette {
                            normal: Qt.rgba(0, 0, 0, 0.1)
                            normalDark: Qt.rgba(1, 1, 1, 0.1)
                        }
                        radius: DS.Style.control.radius
                        color: parent.pressed ? D.ColorSelector.pressedColor : (parent.hovered ? D.ColorSelector.hoveredColor : "transparent")
                        border {
                            color: parent.palette.highlight
                            width: parent.visualFocus ? DS.Style.control.focusBorderWidth : 0
                        }
                    }
                    icon {
                        name: addr.readOnly ? "dcc-edit" : "inactive"
                        width: 16
                        height: 16
                    }
                    onClicked: {
                        if (addr.text.length === 0) {
                            addr.showAlert = true
                            return
                        }

                        addr.showAlert = false

                        if (!addr.readOnly) {
                            dccData.ntpServerAddress = addr.text
                        }

                        addr.readOnly = !addr.readOnly
                    }
                }
            }
        }
        DccObject {
            accessibleId: "Datetime12_24h"
            visible: false // 暂时隐藏，会导致逻辑很复杂
            name: "12/24h"
            parentName: "dateTimeGroup"
            displayName: qsTr("Use 24-hour format")
            weight: 14
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            page: Switch {
                Accessible.id: "TimeAndDate_Switch_2"
                checked: dccData.use24HourFormat
                onCheckedChanged: {
                    dccData.use24HourFormat = checked
                }
            }
        }
    }

    // 系统时区
    DccObject {
        id: timezoneGroup
        name: "timezoneGroup"
        parentName: "datetime"
        weight: 20
        pageType: DccObject.Item
        page: DccGroupView {
            id: view
        }

        DccRepeater {
            id: userTimezoneRepeater
            model: dccData.userTimezoneModel()
            delegate: ItemZoneComp {
                name: "userTimezoneItem" + index
                parentName: "timezoneGroup"
                displayName: model.display
                description: model.description
                weight: 20 + 10 * (index + 1)
                shift: model.shift
                zoneId: model.zoneId
            }
        }

        onParentItemChanged: item => { if (item) item.topPadding = 5 }

        DccObject {
            accessibleId: "DatetimeSystemTimezone"
            id: systemTimezone
            name: "systemTimezone"
            parentName: "timezoneGroup"
            displayName: qsTr("system time zone")
            weight: 12
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor

            onParentItemChanged: item => {
                if (item) {
                    item.rightPadding = DS.Style.comboBox.spacing
                }
            }

            page: Item {
                id: systemTimezoneItem
                implicitWidth: zoneButton.implicitWidth
                implicitHeight: zoneButton.implicitHeight
                property var model: dccData.zoneSearchModel()
                property var currentIndex: dccData.currentTimeZoneIndex
                property string saveZoneId: ""

                Button {
                    id: zoneButton
                    Accessible.id: "TimeAndDate_Button_2"
                    flat: true
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    topPadding: 0
                    bottomPadding: 0
                    leftPadding: DS.Style.comboBox.padding
                    rightPadding: DS.Style.comboBox.padding

                    background: P.ButtonPanel {
                        button: zoneButton
                        implicitWidth: zoneButton.implicitContentWidth + zoneButton.leftPadding + zoneButton.rightPadding
                        implicitHeight: 30
                        color1: DS.Style.comboBox.flatBackground
                        color2: DS.Style.comboBox.flatBackground
                        outsideBorderColor: null
                    }

                    contentItem: RowLayout {
                        spacing: 4

                        Label {
                            id: timezoneLabel
                            Layout.alignment: Qt.AlignVCenter
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: Text.AlignRight
                            text: dccData.timeZoneDispalyName
                        }

                        D.DciIcon {
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: DS.Style.comboBox.iconSize
                            Layout.preferredHeight: DS.Style.comboBox.iconSize
                            sourceSize {
                                width: DS.Style.comboBox.iconSize
                                height: DS.Style.comboBox.iconSize
                            }
                            name: "arrow_ordinary_down"
                            palette: D.DTK.makeIconPalette(zoneButton.palette)
                            mode: zoneButton.D.ColorSelector.controlState
                            theme: zoneButton.D.ColorSelector.controlTheme
                            fallbackToQIcon: false
                        }
                    }

                    Component.onCompleted: {
                        if (dccData.currentTimeZoneIndex >= 0) {
                            let model = dccData.zoneSearchModel()
                            systemTimezoneItem.saveZoneId = model.data(model.index(systemTimezoneItem.currentIndex, 0), ZoneInfoModel.ZoneIdRole)
                        }
                    }

                    Connections {
                        target: dccData
                        function onCurrentTimeZoneIndexChanged() {
                            if (dccData.currentTimeZoneIndex >= 0) {
                                let model = dccData.zoneSearchModel()
                                systemTimezoneItem.saveZoneId = model.data(model.index(systemTimezoneItem.currentIndex, 0), ZoneInfoModel.ZoneIdRole)
                            }
                        }
                    }

                    SearchableListViewPopup {
                        id: timezoneWindow
                        highlightedIndex: systemTimezoneItem.currentIndex
                        maxVisibleItems: 13

                        delegateModel: DelegateModel {
                            model: systemTimezoneItem.model
                            delegate: D.MenuItem {
                                Accessible.id: "TimeAndDate_MenuItem_" + index
                                useIndicatorPadding: true
                                width: timezoneWindow.viewWidth
                                text: model.display
                                font: D.DTK.fontManager.t6
                                highlighted: ListView.isCurrentItem
                                hoverEnabled: true
                                checkable: true
                                autoExclusive: true
                                checked: model.zoneId === systemTimezoneItem.saveZoneId

                                contentItem: RowLayout {
                                    spacing: 8
                                    Item {
                                        Layout.preferredWidth: parent.parent.useIndicatorPadding ? 20 : 0
                                        Layout.preferredHeight: parent.height
                                        visible: parent.parent.useIndicatorPadding
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        Layout.alignment: Qt.AlignVCenter
                                        text: parent.parent.text
                                        font: D.DTK.fontManager.t6
                                        color: parent.parent.palette.windowText
                                        elide: Text.ElideRight
                                        horizontalAlignment: Text.AlignLeft
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                                onHoveredChanged: {
                                    if (hovered && !ListView.view.keyboardScrolling) {
                                        timezoneWindow.setViewIndex(index)
                                    }
                                }
                                onCheckedChanged: {
                                    if (checked && model.zoneId != systemTimezoneItem.saveZoneId) {
                                        let zoneId = model.zoneId
                                        systemTimezoneItem.saveZoneId = zoneId
                                        dccData.setSystemTimeZone(zoneId)
                                        timezoneWindow.close()
                                    }
                                }
                            }
                        }

                        onSearchTextChanged: {
                            let delegateModel = dccData.zoneSearchModel()
                            delegateModel.setFilterWildcard(timezoneWindow.searchText)
                        }
                    }

                    onClicked: {
                        if (!timezoneWindow.isVisible()) {
                            // 保持当前选中项可见，但居中显示
                            timezoneWindow.highlightedIndex = systemTimezoneItem.currentIndex
                            timezoneWindow.show()
                            timezoneWindow.setPositionByItem(zoneButton)
                        }
                    }
                }
            }
        }

        DccObject {
            accessibleId: "DatetimeTimezoneList"
            name: "timezoneList"
            parentName: "timezoneGroup"
            displayName: qsTr("Timezone list")
            weight: 12
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            page: DccRowView {}
            DccObject {
                id: addTimezone
                name: "addTimezone"
                parentName: "root/system/datetime/timezoneGroup/timezoneList"
                pageType: DccObject.Item
                canSearch: false
                page: Button {
                    id: addButton
                    Accessible.id: "TimeAndDate_Button_3"
                    text: qsTr("Add")
                    implicitHeight: 30
                    implicitWidth: 60

                    SearchableListViewPopup {
                        id: timezoneListWindow
                        delegateModel: DelegateModel {
                            model: dccData.zoneSearchModel()
                            delegate: D.MenuItem {
                                Accessible.id: "TimeAndDate_MenuItem_2_" + index
                                useIndicatorPadding: true
                                width: timezoneListWindow.viewWidth
                                text: model.display
                                font: D.DTK.fontManager.t6
                                highlighted: ListView.isCurrentItem
                                hoverEnabled: true

                                contentItem: RowLayout {
                                    spacing: 8
                                    Item {
                                        Layout.preferredWidth: parent.parent.useIndicatorPadding ? 20 : 0
                                        Layout.preferredHeight: parent.height
                                        visible: parent.parent.useIndicatorPadding
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        Layout.alignment: Qt.AlignVCenter
                                        text: parent.parent.text
                                        font: D.DTK.fontManager.t6
                                        color: parent.parent.palette.windowText
                                        elide: Text.ElideRight
                                        horizontalAlignment: Text.AlignLeft
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                                onHoveredChanged: {
                                    if (hovered && !ListView.view.keyboardScrolling) {
                                        timezoneListWindow.setViewIndex(index)
                                    }
                                }
                                onClicked: {
                                    if (!addTimezone.visibleToApp || !addTimezone.enabledToApp
                                            || !addButton.visible || !addButton.enabled)
                                        return
                                    let zoneId = model.zoneId
                                    if (!dccData.hasUserTimeZone(zoneId)) {
                                        dccData.addUserTimeZoneById(zoneId)
                                    }
                                    timezoneListWindow.close()
                                }
                            }
                        }
                        maxVisibleItems: 13
                        onSearchTextChanged: {
                            let delegateModel = dccData.zoneSearchModel()
                            delegateModel.setFilterWildcard(searchText);
                        }
                    }

                    onClicked: {
                        if (visible && enabled && addTimezone.visibleToApp && addTimezone.enabledToApp
                                && !timezoneListWindow.isVisible()) {
                            timezoneListWindow.setPositionByItem(parent)
                            timezoneListWindow.highlightedIndex = 0
                            timezoneListWindow.show()
                        }
                    }
                }
            }
        }
    }

    // 任务栏时间显示秒数
    DccObject {
        visible: dccData.showSecondsAvailable
        name: "traySecondsGroup"
        parentName: "datetime"
        weight: 30
        pageType: DccObject.Item
        page: DccGroupView {}

        onParentItemChanged: item => {
            if (item) {
                item.topPadding = 10
                item.bottomPadding = 5
            }
        }

        DccObject {
            accessibleId: "DatetimeShowSeconds"
            id: showSecondsSettings
            property bool secondsOn: dccData.showSeconds
            name: "showSeconds"
            parentName: "traySecondsGroup"
            displayName: qsTr("Show seconds in the dock clock")
            weight: 10
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            page: Switch {
                Accessible.id: "TimeAndDate_Switch_3"
                enabled: dccData.showSecondsEnabled
                checked: showSecondsSettings.secondsOn
                onCheckedChanged: {
                    dccData.showSeconds = checked
                }
            }
        }
    }

    component ItemZoneComp: DccObject {
        property int shift: 8
        property string zoneId
        backgroundType: DccObject.Normal
        pageType: DccObject.Item
        page: ItemDelegate {
            id: itemZoneCompItemDelegate
            Accessible.id: "TimeAndDate_ItemDelegate_" + index
            visible: dccObj
            hoverEnabled: true
            implicitHeight: Math.max(50, textColumn.implicitHeight + 2)
            icon.name: dccObj.icon
            checkable: false

            contentItem: Item {
                id: contentLayout
                Column {
                    id: textColumn
                    anchors {
                        left: parent.left
                        leftMargin: 50
                        verticalCenter: parent.verticalCenter
                    }
                    spacing: 2

                    Label {
                        id: display
                        text: dccObj.displayName
                        font: D.DTK.fontManager.t6
                        elide: Text.ElideRight
                    }
                    Label {
                        id: description
                        visible: text !== ""
                        font: D.DTK.fontManager.t10
                        text: dccObj.description
                        opacity: 0.6
                        elide: Text.ElideRight
                    }
                }
            }

            TimezoneClock {
                id: clock
                width: 24
                height: 24
                shift: dccObj.shift
                anchors {
                    left: itemZoneCompItemDelegate.left
                    leftMargin: 20
                    top: itemZoneCompItemDelegate.top
                    topMargin: (itemZoneCompItemDelegate.height - clock.height) / 2
                }
            }

            D.IconButton {
                Accessible.id: "TimeAndDate_IconButton_2_" + index
                id: removeButton
                visible: itemZoneCompItemDelegate.hovered
                icon.name: "dcc-delete"
                icon.width: 16
                icon.height: 16
                implicitWidth: 32
                implicitHeight: 32
                anchors {
                    right: itemZoneCompItemDelegate.right
                    rightMargin: 10
                    verticalCenter: itemZoneCompItemDelegate.verticalCenter
                }
                background: Rectangle {
                    property D.Palette pressedColor: D.Palette {
                        normal: Qt.rgba(0, 0, 0, 0.2)
                        normalDark: Qt.rgba(1, 1, 1, 0.25)
                    }
                    property D.Palette hoveredColor: D.Palette {
                        normal: Qt.rgba(0, 0, 0, 0.1)
                        normalDark: Qt.rgba(1, 1, 1, 0.1)
                    }
                    radius: DS.Style.control.radius
                    color: parent.pressed ? D.ColorSelector.pressedColor : (parent.hovered ? D.ColorSelector.hoveredColor : "transparent")
                    border {
                        color: parent.palette.highlight
                        width: parent.visualFocus ? DS.Style.control.focusBorderWidth : 0
                    }
                }
                onClicked: {
                    console.log("need remove timezone", dccObj.displayName)
                    dccData.removeUserTimeZoneById(dccObj.zoneId)
                }
            }
            background: DccItemBackground {
                separatorVisible: true
            }
        }
    }
}
