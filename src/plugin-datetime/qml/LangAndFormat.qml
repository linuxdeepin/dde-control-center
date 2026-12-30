// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls 2.0
import QtQuick.Layouts 1.15
import org.deepin.dcc 1.0
import org.deepin.dtk 1.0
import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS
import QtQml.Models

// 语言和区域
DccObject {
    id: langAndFormat

    property int localeStateChanged: 0
    property int localeStateChanging: 1
    // 正在设置语言
    property int localeStateSetLang: 1 << 1
    // 正在locale-gen
    property int localeStateGenLocale: 1 << 2

    property color textColor: DTK.themeType === ApplicationHelper.LightType ?
        Qt.rgba(0, 0, 0, 0.9) : Qt.rgba(1, 1, 1, 0.9)

    FontMetrics {
        id: fm
    }

    // 语言列表抬头
    DccObject {
        accessibleId: "DatetimeLanguageListTiltle"
        id: languageListTiltle
        property bool isEditing: false
        name: "languageListTiltle"
        parentName: "langAndFormat"
        displayName: qsTr("Language")
        visible: languageList.visibleToApp
        enabled: languageList.enabledToApp
        onVisibleToAppChanged: {
            if (!languageListTiltle.visibleToApp)
                isEditing = false
        }
        onEnabledToAppChanged: {
            if (!languageListTiltle.enabledToApp)
                isEditing = false
        }
        weight: 10
        pageType: DccObject.Item
        page: RowLayout {
            Label {
                Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                Layout.leftMargin: 12
                text: dccObj.displayName
                font.pixelSize: DTK.fontManager.t5.pixelSize
                font.weight: 500
                color: langAndFormat.textColor
            }

            Button {
                id: button
                Accessible.id: "LangAndFormat_Button"
                checkable: true
                visible: langRepeater.count > 1
                font.pixelSize: DTK.fontManager.t8.pixelSize
                checked: languageListTiltle.isEditing
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                text: languageListTiltle.isEditing ? qsTr("done") : qsTr("edit")
                background: null
                enabled: dccData.langState === 0
                textColor: Palette {
                    normal {
                        common: DTK.makeColor(Color.Highlight)
                        crystal: DTK.makeColor(Color.Highlight)
                    }
                }
                onCheckedChanged: {
                    languageListTiltle.isEditing = button.checked
                }
            }
        }
        onParentItemChanged: item => {
            if (item) {
                item.bottomPadding = 5
                item.rightPadding = 2
            }
        }

        // 语言列表项
        DccObject {
            id: languageList
            readonly property bool canManage: visibleToApp && enabledToApp && dccData.langState === 0
            name: "languageList"
            parentName: "langAndFormat"
            weight: 20
            pageType: DccObject.Item
            page: DccGroupView {
                Component.onCompleted: {
                    dccData.ensureLangModel()
                }
            }

            onParentItemChanged: item => {
                if (item) {
                    item.topPadding = 5
                    item.bottomPadding = 3
                    item.rightPadding = 0
                }
            }

            DccRepeater {
                id: langRepeater
                model: dccData.langList
                delegate: DccObject {
                    name: "languageItem" + index
                    parentName: "languageList"
                    displayName: modelData
                    weight: 20 + 10 * (index + 1)
                    backgroundType: DccObject.Normal
                    pageType: DccObject.Item
                    enabled: languageList.canManage // language set finished and policy allows edits
                    page: ItemDelegate {
                        id: itemDelegate
                        Accessible.id: "LangAndFormat_ItemDelegate_" + index
                        property bool isCurrentLang: dccData.currentLang === dccObj.displayName
                        property bool isLoading: itemDelegate.isCurrentLang && !dccObj.enabled
                                                && (dccData.langState & langAndFormat.localeStateSetLang)
                        visible: dccObj
                        hoverEnabled: true
                        implicitHeight: 40
                        icon.name: dccObj.icon
                        checkable: false
                        activeFocusOnTab: true

                        Loader {
                            id: langNameLoader
                            property string text: dccObj.displayName
                            property bool shouldSplit: text.split("-").length === 2
                            anchors {
                                left: itemDelegate.left
                                leftMargin: 12
                                top: itemDelegate.top
                                topMargin: (itemDelegate.height - height) / 2
                                right: removeButton.left
                                rightMargin: 6
                            }
                            clip: true
                            sourceComponent: shouldSplit ? splitComponent : singleComponent

                            Component {
                                id: singleComponent
                                Label {
                                    text: langNameLoader.text
                                    elide: Text.ElideRight
                                    font: DTK.fontManager.t6
                                    width: parent.width
                                    HoverHandler { id: hhSingle }
                                    ToolTip.visible: hhSingle.hovered && fm.advanceWidth(langNameLoader.text) > width
                                    ToolTip.text: langNameLoader.text
                                    ToolTip.delay: 500
                                    ToolTip.timeout: 4000
                                }
                            }

                            Component {
                                id: splitComponent
                                RowLayout {
                                    spacing: 0
                                    Layout.fillWidth: true
                                    width: parent.width
                                    HoverHandler { id: hhSplit }
                                    ToolTip.visible: hhSplit.hovered && fm.advanceWidth(langNameLoader.text) > width
                                    ToolTip.text: langNameLoader.text
                                    ToolTip.delay: 500
                                    ToolTip.timeout: 4000
                                    Label {
                                        text: langNameLoader.text.split("-")[0] || ""
                                        font: DTK.fontManager.t6
                                    }
                                    Label {
                                        text: "-"
                                        font: DTK.fontManager.t6
                                    }
                                    Label {
                                        text: langNameLoader.text.split("-")[1] || ""
                                        font: DTK.fontManager.t6
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignLeft
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }

                        IconButton {
                            Accessible.id: "LangAndFormat_IconButton"
                            id: removeButton
                            visible: !itemDelegate.isLoading && (
                                     (itemDelegate.isCurrentLang && dccObj.enabled) ||
                                     languageListTiltle.isEditing ||
                                     (itemDelegate.isCurrentLang && regionAndFormat.localeGenRunning))
                            icon.name: itemDelegate.isCurrentLang ? "item_checked" : "list_delete"
                            icon.width: 16
                            icon.height: 16
                            implicitWidth: 36
                            implicitHeight: 36
                            hoverEnabled: false
                            anchors {
                                right: itemDelegate.right
                                top: itemDelegate.top
                                topMargin: (itemDelegate.height - removeButton.height) / 2
                            }
                            background: null
                            onClicked: {
                                if (!languageList.canManage || !visible || !enabled
                                        || !languageListTiltle.visibleToApp || !languageListTiltle.enabledToApp
                                        || !languageListTiltle.isEditing
                                        || itemDelegate.isCurrentLang)
                                    return

                                dccData.deleteLang(dccObj.displayName)
                            }
                        }

                        Loader {
                            active: itemDelegate.isLoading
                            anchors {
                                right: itemDelegate.right
                                rightMargin: 10
                                verticalCenter: itemDelegate.verticalCenter
                            }
                            sourceComponent: BusyIndicator {
                                running: visible
                                implicitWidth: 20
                                implicitHeight: 20
                            }
                        }

                        background: DccItemBackground {
                            separatorVisible: true
                        }

                        onClicked: {
                            if (!languageList.canManage || !visible || !enabled || languageListTiltle.isEditing)
                                return

                            dccData.setCurrentLang(dccObj.displayName)
                        }
                    }
                }
            }
        }
    }

    // 其他语言列表 +
    DccObject {
        id: otherLanguagesTitle
        name: "otherLanguagesTitle"
        visible: languageList.visibleToApp
        enabled: languageList.enabledToApp
        parentName: "langAndFormat"
        weight: 30
        pageType: DccObject.Item
        page: DccGroupView {}

        onParentItemChanged: item => { if (item) item.topPadding = 3 }

        DccObject {
            id: addLanguage
            accessibleId: "DatetimeLangItem0"
            name: "langItem0"
            parentName: "otherLanguagesTitle"
            displayName: qsTr("Other languages")
            weight: 10
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            page: Button {
                Accessible.id: "LangAndFormat_Button_2"
                implicitWidth: fm.advanceWidth(text) + fm.averageCharacterWidth * 2
                implicitHeight: 30
                text: qsTr("add")
                enabled: dialogLoader.selectionAllowed
                LangsChooserDialog {
                    id: dialogLoader
                    viewModel: dccData.langSearchModel()
                    // 添加语言仅受策略管控, 与切换状态(langState)无关
                    selectionAllowed: languageList.visibleToApp && languageList.enabledToApp
                                      && otherLanguagesTitle.visibleToApp && otherLanguagesTitle.enabledToApp
                                      && addLanguage.visibleToApp && addLanguage.enabledToApp
                    onSelectedLang: function (lang) {
                        if (selectionAllowed)
                            dccData.addLang(lang)
                    }
                }

                onClicked: {
                    if (!dialogLoader.selectionAllowed || !visible || !enabled)
                        return
                    dialogLoader.active = true
                    languageListTiltle.isEditing = false
                }
            }
            onParentItemChanged: item => {
                if (item) {
                    item.implicitHeight = 40
                    item.rightPadding = 11
                }
            }
        }
    }

    // 区域格式抬头
    DccObject {
        accessibleId: "DatetimeRegionlistTitle"
        name: "regionlistTitle"
        parentName: "langAndFormat"
        displayName: qsTr("Region")
        weight: 40
        pageType: DccObject.Item
        page: RowLayout {
            Label {
                Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                Layout.leftMargin: 12
                text: dccObj.displayName
                font.pixelSize: DTK.fontManager.t5.pixelSize
                font.weight: 500
                color: langAndFormat.textColor
            }
        }

        onParentItemChanged: item => { if (item) item.topPadding = 10 }
    }

    // 地区
    DccObject {
        accessibleId: "DatetimeRegions"
        name: "regions"
        parentName: "langAndFormat"
        weight: 45
        displayName: qsTr("Area")
        description: qsTr("Operating system and applications may provide you with local content based on your country and region")
        backgroundType: DccObject.Normal
        pageType: DccObject.Editor
        page: Item {
            Accessible.id: "LangAndFormat_Item_1"
            implicitWidth: rowlayout.implicitWidth + 20
            implicitHeight: 30

            D.BoxPanel {
                anchors.fill: parent
                color1: DS.Style.comboBox.flatBackground
                outsideBorderColor: null
                radius: DS.Style.control.radius
                visible: mouseArea.containsMouse || mouseArea.pressed
                D.ColorSelector.hovered: mouseArea.containsMouse
                D.ColorSelector.pressed: mouseArea.pressed
            }

            RowLayout {
                id: rowlayout
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                Label {
                    id: regionLabel
                    text: dccData.region
                }
                IconLabel {
                    id: regionIcon
                    Layout.alignment: Qt.AlignRight | Qt.AlignHCenter
                    icon.name: "arrow_ordinary_down"
                    icon.palette: DTK.makeIconPalette(regionLabel.palette)
                }
            }

            MouseArea {
                id: mouseArea
                anchors.fill: parent
                focus: true
                hoverEnabled: true

                RegionsChooserWindow {
                    id: regionWndow
                    viewModel: dccData.regionSearchModel()
                    currentIndex: dccData.currentRegionIndex
                    currentText: dccData.region
                    onSelectedRegion: function (region) {
                        regionLabel.text = region
                        dccData.setRegion(region)
                    }
                }

                onClicked: function (mouse) {
                    if (!regionWndow.isVisible()) {
                        regionWndow.mousePosition = mouseArea.mapToGlobal(mouse.x, mouse.y + rowlayout.implicitHeight)
                        regionWndow.show()
                    }

                    languageListTiltle.isEditing = false
                }
            }
        }

        onParentItemChanged: item => {
            if (item) {
                item.bottomInset = 3
                item.activeFocusOnTab = true
            }
        }
    }

    // 区域格式
    DccObject {
        accessibleId: "DatetimeRegionAndFormat"
        id: regionAndFormat
        name: "regionAndFormat"
        parentName: "langAndFormat"
        weight: 50
        displayName: qsTr("Regional format")
        description: qsTr("Operating system and applications may set date and time formats based on regional formats")
        backgroundType: DccObject.Normal
        pageType: DccObject.Editor

        property bool localeRunning: false
        property bool localeGenRunning: false
        enabled: !localeRunning || localeGenRunning
        Component.onCompleted: {
            localeRunning = Qt.binding(function() {
                var result = (dccData.langState & langAndFormat.localeStateChanging) !== 0
                return result
            })
            localeGenRunning = Qt.binding(function() {
                var result = (dccData.langState & langAndFormat.localeStateGenLocale) !== 0
                return result
            })
        }
        page: Item {
            Accessible.id: "LangAndFormat_Item_2"
            id: regionAndFormatItem
            implicitWidth: regionAndFormat.localeGenRunning ? 36 : layout.implicitWidth + 20
            implicitHeight: regionAndFormat.localeGenRunning ? 36 : 30

            D.BoxPanel {
                anchors.fill: parent
                color1: DS.Style.comboBox.flatBackground
                outsideBorderColor: null
                radius: DS.Style.control.radius
                visible: !regionAndFormat.localeGenRunning
                         && (mouseArea.containsMouse || mouseArea.pressed)
                D.ColorSelector.hovered: mouseArea.containsMouse
                D.ColorSelector.pressed: mouseArea.pressed
            }

            RowLayout {
                id: layout
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                visible: !regionAndFormat.localeGenRunning
                Label {
                    id: currentLabel
                    text: dccData.currentLanguageAndRegion
                }
                IconLabel {
                    Layout.alignment: Qt.AlignRight | Qt.AlignHCenter
                    icon.name: "arrow_ordinary_right"
                    icon.palette: DTK.makeIconPalette(currentLabel.palette)
                }
            }

            RowLayout {
                anchors.fill: parent
                visible: regionAndFormat.localeGenRunning
                Layout.rightMargin: 10
                BusyIndicator {
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    running: visible
                    implicitWidth: 20
                    implicitHeight: 20
                }
            }

            MouseArea {
                id: mouseArea
                anchors.fill: parent
                enabled: !regionAndFormat.localeGenRunning
                hoverEnabled: true
                RegionFormatDialog {
                    id: regionDialog
                    currentIndex: dccData.currentLanguageAndRegionIndex()
                    currentLangKey: dccData.langRegion
                    viewModel: dccData.langRegionSearchModel()
                    onSelectedRegion: function (locale, lang) {
                        dccData.setCurrentLocaleAndLangRegion(locale, lang)
                    }

                    Connections {
                        target: dccData
                        function onCurrentLanguageAndRegionChanged(currentLanguageAndRegion) {
                            regionDialog.currentIndex = dccData.currentLanguageAndRegionIndex()
                        }
                        function onRegionsChanged() {
                            regionDialog.currentIndex = dccData.currentLanguageAndRegionIndex()
                        }
                    }
                }

                onClicked: {
                    regionDialog.show()
                    languageListTiltle.isEditing = false
                }
            }
        }

        onParentItemChanged: item => {
            if (item) {
                item.topInset = 3
                item.activeFocusOnTab = true
            }
        }
    }

    // 时间日期格式
    DccObject {
        id: timeFormats
        name: "timeFormats"
        parentName: "langAndFormat"
        weight: 60
        pageType: DccObject.Item
        page: DccGroupView {}

        onParentItemChanged: item => {
            if (item) {
                item.topPadding = 5
                item.bottomPadding = 3
            }
        }

        DccRepeater {
            id: timeFormatsRepeater
            model: dccData.timeDateModel()
            delegate: DccObject {
                // Use the format ID: translated labels may contain path separators.
                name: "format" + (model.indexBegin + index)
                parentName: "timeFormats"
                displayName: model.name
                weight: 10 * (index + 1)
                backgroundType: DccObject.Normal
                pageType: DccObject.Editor
                page: ComboLabel {
                    comboModel: model.values
                    comboCurrentIndex: model.current
                    onComboBoxActivated: function (idx) {
                        dccData.setCurrentFormat(model.indexBegin + index, idx)
                    }
                }
                onParentItemChanged: item => {
                    if (item) {
                        item.implicitHeight = 40
                        item.rightPadding = 0
                    }
                }
            }
        }
    }

    // 货币符号格式
    DccObject {
        id: currencyFormats
        name: "currencyFormats"
        parentName: "langAndFormat"
        weight: 70
        pageType: DccObject.Item
        page: DccGroupView {}

        onParentItemChanged: item => {
            if (item) {
                item.topPadding = 3
                item.bottomPadding = 3
            }
        }

        DccRepeater {
            id: currencyRepeater
            model: dccData.currencyModel()
            delegate: DccObject {
                name: "format" + (model.indexBegin + index)
                parentName: "currencyFormats"
                displayName: model.name
                weight: 10 * (index + 1)
                backgroundType: DccObject.Normal
                pageType: DccObject.Editor
                page: ComboLabel {
                    comboModel: model.values
                    comboCurrentIndex: model.current
                    onComboBoxActivated: function (idx) {
                        dccData.setCurrentFormat(model.indexBegin + index, idx)
                    }
                }
                onParentItemChanged: item => {
                    if (item) {
                        item.implicitHeight = 40
                        item.rightPadding = 0
                    }
                }
            }
        }
    }

    // 数字格式符号
    DccObject {
        id: numberFormats
        name: "numberFormats"
        parentName: "langAndFormat"
        weight: 80
        pageType: DccObject.Item
        page: DccGroupView {}

        onParentItemChanged: item => { if (item) item.topPadding = 3 }

        DccRepeater {
            id: numRepeater
            model: dccData.decimalModel()
            delegate: DccObject {
                name: "format" + (model.indexBegin + index)
                parentName: "numberFormats"
                displayName: model.name
                weight: 10 * (index + 1)
                backgroundType: DccObject.Normal
                pageType: DccObject.Editor
                page: ComboLabel {
                    comboModel: model.values
                    comboCurrentIndex: model.current
                    // 设置符号类型标识，用于过滤功能
                    isDecimalSymbol: index === 0  // 第一个是小数点符号
                    isDigitGroupingSymbol: index === 1  // 第二个是千位分隔符符号
                    onComboBoxActivated: function (idx) {
                        dccData.setCurrentFormat(model.indexBegin + index, idx)
                    }
                }
                onParentItemChanged: item => {
                    if (item) {
                        item.implicitHeight = 40
                        item.rightPadding = 0
                    }
                }
            }
        }
    }

    // Number example
    DccObject {
        accessibleId: "DatetimeNumberExample"
        name: "numberExample"
        parentName: "langAndFormat"
        weight: 90
        pageType: DccObject.Item
        visible: dccData.numberExampleParts.length > 0
        page: Row {
            spacing: 4
            leftPadding: 12
            Repeater {
                model: dccData.numberExampleParts
                delegate: Label {
                    text: modelData
                    font.pixelSize: DTK.fontManager.t10.pixelSize
                    color: DTK.themeType === ApplicationHelper.LightType ?
                        Qt.rgba(0, 0, 0, 0.5) : Qt.rgba(1, 1, 1, 0.5)
                }
            }
        }

        onParentItemChanged: item => { if (item) item.topPadding = 0 }
    }
}
