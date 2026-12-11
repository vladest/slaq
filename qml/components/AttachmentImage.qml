import QtQuick
import QtQuick.Controls

Item {
    id: root
    required property var file
    required property string teamId
    property bool active: true
    readonly property string preview: file.imagePreviewUrl.toString()
    readonly property string original: file.url_private.toString() || file.url_private_download.toString()
    readonly property bool animated: /gif|webp|apng/i.test(file.mimetype + " " + file.filetype) || !!file.thumb_360_gif.toString()
    readonly property string primary: file.isHeifImage && preview ? preview : original || preview
    readonly property string alternate: primary === preview ? original : preview
    readonly property bool useAnimation: animated && primary === original
    readonly property bool primaryFailed: (useAnimation ? animation.status : still.status) === Image.Error
    readonly property real progress: primaryFailed ? fallback.progress : useAnimation ? animation.progress : still.progress

    function privateUrl(path) {
        return active && path ? "team://" + teamId + "/" + path : ""
    }

    Image {
        id: still
        anchors.fill: parent
        asynchronous: true
        autoTransform: true
        fillMode: Image.PreserveAspectFit
        source: root.useAnimation ? "" : root.privateUrl(root.primary)
    }
    AnimatedImage {
        id: animation
        anchors.fill: parent
        asynchronous: true
        cache: false
        fillMode: Image.PreserveAspectFit
        source: root.useAnimation ? root.privateUrl(root.primary) : ""
        playing: root.active && frameCount > 1 && Qt.application.state === Qt.ApplicationActive
    }
    Image {
        id: fallback
        anchors.fill: parent
        asynchronous: true
        autoTransform: true
        fillMode: Image.PreserveAspectFit
        source: root.primaryFailed && root.alternate !== root.primary ? root.privateUrl(root.alternate) : ""
    }
    Label {
        anchors.centerIn: parent
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: root.active && (!root.primary || (root.primaryFailed && (fallback.status === Image.Null || fallback.status === Image.Error)))
        text: qsTr("Preview unavailable. Save the original to open it.")
    }
}
