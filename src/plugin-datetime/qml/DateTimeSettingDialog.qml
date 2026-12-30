// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick 2.15
import QtQuick.Controls 2.0
import QtQuick.Window
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS
import org.deepin.dcc 1.0
        
D.DialogWindow {
    id: ddialog
    width: Math.max(360, gridLayout.implicitWidth)
    height: 252
    minimumWidth: width
    minimumHeight: height
    maximumWidth: minimumWidth
    maximumHeight: minimumHeight
    icon: "preferences-system"
    modality: Qt.WindowModal
    property date currentDate: new Date()
    required property DccObject confirmAction
    property bool modificationAllowed: true

    function submit() {
        if (!visible || !modificationAllowed || !confirmAction
                || !confirmAction.visibleToApp || !confirmAction.enabledToApp
                || !confirmLoader.item || !confirmLoader.item.visible || !confirmLoader.item.enabled)
            return

        const dateTime = new Date(currentDate.getTime())
        dateTime.setFullYear(spYear.value, spMonth.value - 1, spDay.value)
        dateTime.setHours(spHour.value)
        dateTime.setMinutes(spMin.value)
        dateTime.setSeconds(0)
        dccData.setDateTime(dateTime)
        close()
    }

    component SpinboxTextInput: TextInput {
        property var spinbox: parent

        text: spinbox.displayText
        font: D.DTK.fontManager.t6
        color: spinbox.palette.text
        selectionColor: spinbox.palette.highlight
        selectedTextColor: spinbox.palette.highlightedText
        horizontalAlignment: Qt.AlignLeft
        verticalAlignment: Qt.AlignVCenter
        leftPadding: DS.Style.spinBox.spacing
        readOnly: !spinbox.editable
        validator: spinbox.validator
        inputMethodHints: spinbox.inputMethodHints
        selectByMouse: spinbox.editable

        onActiveFocusChanged: {
            if (!activeFocus) {
                if (text === "") {
                    text = spinbox.value
                } else if (parseInt(text) < spinbox.from) {
                    text = spinbox.from
                } else if (parseInt(text) > spinbox.to) {
                    text = spinbox.to
                } else {
                    spinbox.value = parseInt(text)
                }
            }
        }

        onTextEdited: {
            if (text === "") return;

            let value = parseInt(text);
            if (spinbox.from > 0 && text.length === 1 && text === "0") {
                text = "";
                return;
            }
            if (value > spinbox.to) {
                text = text.substring(0, text.length - 1);
                return;
            }

            let minDigits = Math.floor(Math.log10(spinbox.from)) + 1;
            let maxDigits = Math.floor(Math.log10(spinbox.to)) + 1;
            let currentLength = text.length;

            let minPossible;
            if (currentLength >= minDigits) {
                minPossible = value;
            } else {
                minPossible = parseInt(text + "0".repeat(minDigits - currentLength));
            }

            let maxPossible;
            if (currentLength >= maxDigits) {
                maxPossible = value;
            } else {
                maxPossible = parseInt(text + "9".repeat(maxDigits - currentLength));
            }

            let isValid = (minPossible <= spinbox.to && maxPossible >= spinbox.from);
            if (!isValid) {
                text = text.substring(0, text.length - 1);
            } else if (value >= spinbox.from && value <= spinbox.to) {
                spinbox.value = value;
            }
        }
    }

    function getDaysInMonth(year, month) {
        return new Date(year, month, 0).getDate()
    }

    function updateDateMax() {
        spDay.to = getDaysInMonth(spYear.value, spMonth.value)
    }

    ColumnLayout {
        spacing: 0
        anchors.fill: parent
        Label {
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 20
            padding: 0
            font.family: D.DTK.fontManager.t5.family
            font.pixelSize: D.DTK.fontManager.t5.pixelSize
            text: qsTr("Date and time setting")
        }
        GridLayout {
            id: gridLayout
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 10
            columns: 4
            rowSpacing: 20
            columnSpacing: 10
            
            Label {
                font: D.DTK.fontManager.t6
                text: qsTr("Date")
                Layout.alignment: Qt.AlignLeft
                Layout.rightMargin: 6
                horizontalAlignment: Text.AlignLeft
            }
            SpinboxEx {
                accessibleId: "DateTimeSettingDialog_Year"
                id: spYear
                unitText: qsTr("Year")
                locale: Qt.locale("C")
                from: 1990
                to: 2090
                wrap: true
                Layout.fillWidth: true
                value: currentDate.getFullYear()
                onValueChanged: {
                    ddialog.updateDateMax()
                    yearTextInput.text  = value
                }
                Component.onCompleted: {
                    let year = currentDate.getFullYear()
                    spYear.from = year - 30
                    spYear.to = year + 30
                }

                contentItem: SpinboxTextInput {
                    id: yearTextInput
                    Accessible.id: "DateTimeSettingDialog_Year_TextInput"
                    spinbox: spYear
                }
            }
            SpinboxEx {
                accessibleId: "DateTimeSettingDialog_Month"
                id: spMonth
                unitText: qsTr("Month")
                from: 1
                to: 12
                wrap: true
                Layout.fillWidth: true
                value: currentDate.getMonth() + 1 //  // January gives 0
                onValueChanged: {
                    ddialog.updateDateMax()
                    monthTextInput.text = value
                }

                contentItem: SpinboxTextInput {
                    id: monthTextInput
                    Accessible.id: "DateTimeSettingDialog_Month_TextInput"
                    spinbox: spMonth
                }
            }
            SpinboxEx {
                accessibleId: "DateTimeSettingDialog_Day"
                id: spDay
                unitText: qsTr("Day")
                from: 1
                to: 31
                wrap: true
                Layout.fillWidth: true
                value: currentDate.getDate()
                onValueChanged: {
                    dayTextInput.text = value
                }

                contentItem: SpinboxTextInput {
                    id: dayTextInput
                    Accessible.id: "DateTimeSettingDialog_Day_TextInput"
                    spinbox: spDay
                }
            }
            
            Label {
                font: D.DTK.fontManager.t6
                text: qsTr("Time")
                Layout.alignment: Qt.AlignLeft
                Layout.rightMargin: 6
                horizontalAlignment: Text.AlignLeft
            }
            SpinboxEx {
                accessibleId: "DateTimeSettingDialog_Hour"
                id: spHour
                from: 0
                to: 23
                wrap: true
                Layout.fillWidth: true
                value: currentDate.getHours()
                onValueChanged: {
                    hourTextInput.text = value
                }

                contentItem: SpinboxTextInput {
                    id: hourTextInput
                    Accessible.id: "DateTimeSettingDialog_Hour_TextInput"
                    spinbox: spHour
                }
            }
            SpinboxEx {
                accessibleId: "DateTimeSettingDialog_Minute"
                id: spMin
                from: 0
                to: 59
                wrap: true
                Layout.fillWidth: true
                value: currentDate.getMinutes()
                onValueChanged: {
                    minTextInput.text = value
                }

                contentItem: SpinboxTextInput {
                    id: minTextInput
                    Accessible.id: "DateTimeSettingDialog_Minute_TextInput"
                    spinbox: spMin
                }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 6
            Layout.topMargin: 20
            spacing: 10
            Button {
                Accessible.id: "DateTimeSettingDialog_Button"
                Layout.fillWidth: true
                text: qsTr("Cancel")
                font: D.DTK.fontManager.t6
                onClicked: {
                    ddialog.close()
                }
            }
            DccLoader {
                id: confirmLoader
                Layout.fillWidth: true
                dccObj: ddialog.confirmAction
                dccObjItem: this
                visible: ddialog.confirmAction && ddialog.confirmAction.visibleToApp
                active: visible
                enabled: ddialog.modificationAllowed && ddialog.confirmAction
                         && ddialog.confirmAction.enabledToApp
                onLoaded: item.dialog = ddialog
            }
        }
    }
}
    
