import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami

Kirigami.ApplicationWindow {
    id: root
    title: "NetMD GUI"
    width: 900
    height: 680
    minimumWidth: 640
    minimumHeight: 480

    globalDrawer: Kirigami.GlobalDrawer {
        title: "NetMD GUI"
        titleIcon: "multimedia-player"
        actions: [
            Kirigami.Action {
                text: "Refresh"
                icon.name: "view-refresh-symbolic"
                shortcut: StandardKey.Refresh
                enabled: backend.hasDevice && !backend.busy
                onTriggered: backend.refreshAll()
            },
            Kirigami.Action {
                text: "Quit"
                icon.name: "application-exit-symbolic"
                shortcut: StandardKey.Quit
                onTriggered: Qt.quit()
            }
        ]
    }

    pageStack.initialPage: Kirigami.ScrollablePage {
        title: backend.deviceName

        actions: [
            Kirigami.Action {
                icon.name: "view-refresh-symbolic"
                text: "Refresh"
                enabled: backend.hasDevice && !backend.busy
                onTriggered: backend.refreshAll()
            }
        ]

        Kirigami.PlaceholderMessage {
            visible: !backend.hasDevice
            width: parent.width
            text: "No device attached"
            explanation: "Connect the MZ-NF610 over USB, then refresh."
        }

        ColumnLayout {
            visible: backend.hasDevice
            width: parent.width
            spacing: Kirigami.Units.largeSpacing

            // Device and disc status
            Kirigami.FormLayout {
                Kirigami.FormData.label: "Disc:"
                Controls.Label {
                    text: backend.discTitle !== "" ? backend.discTitle : "(untitled)"
                }
            }
            Kirigami.FormLayout {
                Kirigami.FormData.label: "Status:"
                Controls.Label {
                    text: backend.statusText + "  ·  Track " + backend.currentTrack + "  ·  " + backend.positionText
                }
            }
            Kirigami.FormLayout {
                Kirigami.FormData.label: "Capacity:"
                Controls.Label {
                    text: backend.capacityText
                }
            }
            RowLayout {
                Controls.Button {
                    text: "Rename disc"
                    icon.name: "edit-symbolic"
                    enabled: !backend.busy
                    onClicked: { discRenameField.text = backend.discTitle; discRenameDialog.open(); }
                }
            }

            Kirigami.Separator { Layout.fillWidth: true }

            // Transport
            RowLayout {
                Controls.ToolButton {
                    icon.name: "media-skip-backward-symbolic"
                    text: "Previous"
                    display: Controls.AbstractButton.IconOnly
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: backend.prevTrack()
                }
                Controls.ToolButton {
                    icon.name: "media-playback-start-symbolic"
                    text: "Play"
                    display: Controls.AbstractButton.IconOnly
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: backend.play()
                }
                Controls.ToolButton {
                    icon.name: "media-playback-pause-symbolic"
                    text: "Pause"
                    display: Controls.AbstractButton.IconOnly
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: backend.pause()
                }
                Controls.ToolButton {
                    icon.name: "media-playback-stop-symbolic"
                    text: "Stop"
                    display: Controls.AbstractButton.IconOnly
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: backend.stop()
                }
                Controls.ToolButton {
                    icon.name: "media-skip-forward-symbolic"
                    text: "Next"
                    display: Controls.AbstractButton.IconOnly
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: backend.nextTrack()
                }
                Controls.ToolButton {
                    icon.name: "media-seek-backward-symbolic"
                    text: "Rewind"
                    display: Controls.AbstractButton.IconOnly
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: backend.rewind()
                }
                Controls.ToolButton {
                    icon.name: "media-seek-forward-symbolic"
                    text: "Fast forward"
                    display: Controls.AbstractButton.IconOnly
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: backend.fastForward()
                }
                Controls.ToolButton {
                    icon.name: "view-refresh-symbolic"
                    text: "Restart track"
                    display: Controls.AbstractButton.IconOnly
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: backend.restartTrack()
                }
            }

            Kirigami.Separator { Layout.fillWidth: true }

            // Tracks
            Kirigami.Heading {
                level: 3
                text: "Tracks"
            }
            ListView {
                Layout.fillWidth: true
                implicitHeight: Math.max(contentHeight, Kirigami.Units.gridUnit * 1.6)
                model: backend.tracks
                clip: true
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    contentItem: RowLayout {
                        Controls.Label {
                            text: modelData.number
                            Layout.minimumWidth: Kirigami.Units.gridUnit * 1.2
                        }
                        Controls.Label {
                            text: modelData.title !== "" ? modelData.title : "(untitled)"
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Controls.Label {
                            text: modelData.timeText
                        }
                        Controls.ToolButton {
                            icon.name: "overflow-menu-symbolic"
                            enabled: !backend.busy
                            onClicked: trackMenu.popup()
                            Controls.Menu {
                                id: trackMenu
                                Controls.MenuItem {
                                    text: "Play from here"
                                    icon.name: "media-playback-start-symbolic"
                                    onTriggered: { backend.gotoTrack(modelData.number); backend.play(); }
                                }
                                Controls.MenuItem {
                                    text: "Rename"
                                    icon.name: "edit-symbolic"
                                    onTriggered: { renameTrackField.text = modelData.title; renameTrackNumber = modelData.number; renameTrackDialog.open(); }
                                }
                                Controls.MenuItem {
                                    text: "Move up"
                                    icon.name: "go-up-symbolic"
                                    enabled: modelData.number > 1
                                    onTriggered: backend.moveTrack(modelData.number, modelData.number - 1)
                                }
                                Controls.MenuItem {
                                    text: "Move down"
                                    icon.name: "go-down-symbolic"
                                    onTriggered: backend.moveTrack(modelData.number, modelData.number + 1)
                                }
                                Controls.MenuSeparator { }
                                Controls.MenuItem {
                                    text: "Delete track"
                                    icon.name: "delete-symbolic"
                                    onTriggered: { deleteTrackNumber = modelData.number; deleteDialog.open(); }
                                }
                            }
                        }
                    }
                }
                Kirigami.PlaceholderMessage {
                    visible: backend.tracks.length === 0
                    width: parent.width
                    text: "No tracks on this disc"
                }
            }

            Kirigami.Separator { Layout.fillWidth: true }

            // Groups
            Kirigami.Heading {
                level: 3
                text: "Groups"
            }
            Repeater {
                model: backend.groups
                delegate: RowLayout {
                    required property var modelData
                    Controls.Label {
                        text: modelData.name !== "" ? modelData.name : "(untitled)"
                        Layout.fillWidth: true
                    }
                    Controls.Label {
                        text: modelData.range
                    }
                    Controls.ToolButton {
                        icon.name: "edit-symbolic"
                        enabled: !backend.busy
                        display: Controls.AbstractButton.IconOnly
                        onClicked: { groupRenameField.text = modelData.name; groupRenameIndex = modelData.index; groupRenameDialog.open(); }
                    }
                    Controls.ToolButton {
                        icon.name: "delete-symbolic"
                        visible: modelData.index > 0
                        enabled: !backend.busy
                        display: Controls.AbstractButton.IconOnly
                        onClicked: backend.deleteGroup(modelData.index)
                    }
                }
            }
            RowLayout {
                Controls.Button {
                    text: "Add group"
                    icon.name: "list-add-symbolic"
                    enabled: !backend.busy
                    onClicked: { groupAddField.text = ""; groupAddDialog.open(); }
                }
                Controls.Button {
                    text: "Wipe disc"
                    icon.name: "delete-symbolic"
                    enabled: !backend.busy
                    onClicked: wipeDialog.open()
                }
            }

            Kirigami.Separator { Layout.fillWidth: true }

            // Recording
            Kirigami.Heading {
                level: 3
                text: "Record"
            }
            RowLayout {
                Controls.TextField {
                    id: recordPathField
                    readOnly: true
                    placeholderText: "No file selected"
                    Layout.fillWidth: true
                }
                Controls.Button {
                    text: "Choose WAV"
                    icon.name: "document-open-symbolic"
                    enabled: backend.hasDevice && !backend.busy
                    onClicked: fileDialog.open()
                }
                Controls.Button {
                    text: "Record"
                    icon.name: "media-record-symbolic"
                    enabled: backend.hasDevice && !backend.busy && recordPathField.text !== ""
                    onClicked: backend.recordFile(recordPathField.text, recordTitleField.text)
                }
            }
            Controls.TextField {
                id: recordTitleField
                placeholderText: "Track title (optional)"
                Layout.fillWidth: true
            }
            Controls.ProgressBar {
                visible: backend.busy
                value: backend.recordProgress
                Layout.fillWidth: true
            }
        }

        FileDialog {
            id: fileDialog
            title: "Choose a WAV file"
            nameFilters: ["WAV files (*.wav)"]
            onAccepted: recordPathField.text = decodeURIComponent(selectedFile.toString().replace("file://", ""))
        }

        property int renameTrackNumber: 0
        property int deleteTrackNumber: 0
        property int groupRenameIndex: 0

        Controls.Dialog {
            id: renameTrackDialog
            modal: true
            title: "Rename track"
            standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
            anchors.centerIn: Overlay.overlay
            width: 360
            Controls.TextField {
                id: renameTrackField
                anchors.fill: parent
            }
            onAccepted: backend.renameTrack(renameTrackNumber, renameTrackField.text)
        }

        Controls.Dialog {
            id: discRenameDialog
            modal: true
            title: "Rename disc"
            standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
            anchors.centerIn: Overlay.overlay
            width: 360
            Controls.TextField {
                id: discRenameField
                anchors.fill: parent
            }
            onAccepted: backend.renameDisc(discRenameField.text)
        }

        Controls.Dialog {
            id: groupAddDialog
            modal: true
            title: "New group"
            standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
            anchors.centerIn: Overlay.overlay
            width: 360
            Controls.TextField {
                id: groupAddField
                anchors.fill: parent
            }
            onAccepted: backend.createGroup(groupAddField.text)
        }

        Controls.Dialog {
            id: groupRenameDialog
            modal: true
            title: "Rename group"
            standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
            anchors.centerIn: Overlay.overlay
            width: 360
            Controls.TextField {
                id: groupRenameField
                anchors.fill: parent
            }
            onAccepted: backend.renameGroup(groupRenameIndex, groupRenameField.text)
        }

        Controls.Dialog {
            id: deleteDialog
            modal: true
            title: "Delete track"
            standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
            anchors.centerIn: Overlay.overlay
            Controls.Label {
                text: "Delete track " + deleteTrackNumber + "? This cannot be undone."
                anchors.fill: parent
            }
            onAccepted: backend.deleteTrack(deleteTrackNumber)
        }

        Controls.Dialog {
            id: wipeDialog
            modal: true
            title: "Wipe disc"
            standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
            anchors.centerIn: Overlay.overlay
            Controls.Label {
                text: "Delete every track on this disc? This cannot be undone."
                anchors.fill: parent
            }
            onAccepted: backend.wipe()
        }
    }

    Connections {
        target: backend
        function onMessageChanged() {
            if (backend.message !== "")
                root.showPassiveNotification(backend.message);
        }
    }
}