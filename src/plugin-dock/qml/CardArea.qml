// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick 2.15
import QtQuick.Controls 2.15
import org.deepin.dcc 1.0

DccObject {
    id: root

    readonly property bool available: dccData.dockInter.cardSettingsAvailable
    readonly property bool areaVisible: !available || dccData.dockInter.cardAreaVisible
    readonly property var hiddenCardIds: available ? dccData.dockInter.hiddenCardIds : []

    component CardSetting: DccObject {
        id: card
        required property string pluginId
        property real iconSize: 24
        name: pluginId
        parentName: "personalization/dock/cardArea/cardAreaView"
        pageType: DccObject.Editor
        backgroundType: DccObject.Normal
        enabled: root.available && root.areaVisible
        page: Switch {
            Accessible.id: "DockCardSwitch_" + card.pluginId
            checked: !root.hiddenCardIds.includes(card.pluginId)
            onClicked: dccData.dockInter.setCardVisible(card.pluginId, checked)
        }
    }

    DccObject {
        name: "cardAreaGroup"
        parentName: "personalization/dock/cardArea"
        weight: 10
        pageType: DccObject.Item
        page: DccGroupView {}

        DccObject {
            name: "showCardArea"
            enabled: root.available
            parentName: "personalization/dock/cardArea/cardAreaGroup"
            displayName: qsTr("Show Card Area")
            description: qsTr("When turned off, no cards appear on the left of the taskbar in Fashion Mode")
            pageType: DccObject.Editor
            page: Switch {
                Accessible.id: "DockShowCardArea"
                checked: root.areaVisible
                onClicked: dccData.dockInter.cardAreaVisible = checked
            }
        }
    }

    DccTitleObject {
        name: "cardContentTitle"
        parentName: "personalization/dock/cardArea"
        weight: 20
        displayName: qsTr("Cards to Show")
    }

    DccObject {
        name: "cardAreaView"
        parentName: "personalization/dock/cardArea"
        weight: 30
        pageType: DccObject.Item
        page: DccGroupView {}

        CardSetting {
            pluginId: "uos-ai"
            weight: 10
            icon: dccData.cardIcon("UosAiAssistant")
            displayName: qsTr("UOS AI")
            description: qsTr("Show the status and progress of AI tasks")
        }

        CardSetting {
            pluginId: "media"
            weight: 20
            icon: dccData.cardIcon("deepin-music")
            displayName: qsTr("Music")
            description: qsTr("Show track information and playback controls while music is playing")
        }

        CardSetting {
            pluginId: "deepin-mail"
            weight: 30
            icon: dccData.cardIcon("deepin-mail")
            displayName: qsTr("Mail")
            description: qsTr("Show unread email counts and account summaries")
        }

        CardSetting {
            pluginId: "system-monitor"
            weight: 40
            icon: dccData.cardIcon("deepin-system-monitor")
            displayName: qsTr("System Resources")
            description: qsTr("Show CPU and memory usage and network speeds")
        }
    }
}
