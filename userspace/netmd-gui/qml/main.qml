import QtQuick
import org.kde.kirigami as Kirigami

Kirigami.ApplicationWindow {
    title: "NetMD GUI"
    width: 640
    height: 480

    pageStack.initialPage: Kirigami.Page {
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            text: backend.deviceName
        }
    }
}
