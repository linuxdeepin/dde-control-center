// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS
import org.deepin.dcc 1.0

D.DialogWindow {
    id: dialog
    property string userId
    width: 460
    minimumWidth: width
    minimumHeight: height
    maximumWidth: minimumWidth
    maximumHeight: minimumHeight
    icon: "preferences-system"
    modality: Qt.WindowModal

    ColumnLayout {
        width: dialog.width - 10
        spacing: 0

        Connections {
            target: dccData
            function onSecurityQuestionsCheckReplied(userId, questions) {
                if (dialog.userId === userId)
                    sqLayout.setQuestions(questions)
            }
            function onSecurityQuestionsSetFinished(error) {
                if (error.length > 0) {
                    console.warn("Set security questions failed:", error)
                    // The daemon session is no longer usable after a write
                    // failure; close so the user can re-authenticate.
                    dialog.close()
                } else {
                    // Refresh the stored questions so the entry state is current.
                    dccData.asyncSecurityQuestionsCheck(dialog.userId)
                    dialog.close()
                }
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.alignment: Qt.AlignHCenter
            font.bold: true
            font.pointSize: 14
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Password Reset Settings")
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.topMargin: 2
            Layout.alignment: Qt.AlignHCenter
            font: D.DTK.fontManager.t8
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("If you forget your password, you can reset it via the following security questions")
        }

        SecurityQuestionsLayout {
            id: sqLayout
            required: true
            Layout.topMargin: 16
            Layout.leftMargin: 12 - DS.Style.dialogWindow.contentHMargin
            Layout.rightMargin: 6
        }

        RowLayout {
            spacing: 6
            Layout.alignment: Qt.AlignBottom | Qt.AlignHCenter
            Layout.bottomMargin: 6
            Layout.leftMargin: 6 - DS.Style.dialogWindow.contentHMargin
            Layout.rightMargin: 6
            Layout.topMargin: 60

            Button {
                Layout.fillWidth: true
                Accessible.id: "SecurityQuestionsDialog_CancelButton"
                Layout.preferredWidth: 180
                text: qsTr("Cancel")
                font: D.DTK.fontManager.t7
                onClicked: {
                    dialog.close()
                }
            }
            D.RecommandButton {
                id: saveButton
                Accessible.id: "SecurityQuestionsDialog_SaveButton"
                Layout.fillWidth: true
                Layout.preferredWidth: 180
                text: qsTr("Save")
                font: D.DTK.fontManager.t7
                onClicked: {
                    if (!sqLayout.validate())
                        return
                    saveButton.enabled = false
                    dccData.setSecurityQuestions(dialog.userId, sqLayout.collectQuestions())
                }
            }
        }
    }
}
