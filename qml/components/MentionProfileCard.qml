import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.iskrembilen 1.0

Popup {
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple
    id: card
    property User user: null
    property Item owner: null
    parent: Overlay.overlay
    modal: false
    focus: false
    padding: 12
    width: Math.min(320, parent.width)
    height: Math.min(parent.height, body.implicitHeight + 2 * padding)

    function requestFor(item, profile, mouseX, mouseY) {
        if (!profile) {
            leave(item)
            return
        }
        if (visible && owner === item && user !== profile)
            dismiss.restart()
        reveal.sourceItem = item
        reveal.profile = profile
        reveal.position = Qt.point(mouseX, mouseY)
        reveal.restart()
    }

    Timer {
        id: reveal
        property Item sourceItem
        property User profile
        property point position
        interval: settings.profileHoverDelaySeconds * 1000
        onTriggered: {
            if (sourceItem && sourceItem.visible && profile)
                card.showFor(sourceItem, profile, position.x, position.y)
            sourceItem = null
            profile = null
        }
    }

    function showFor(item, profile, mouseX, mouseY) {
        dismiss.stop()
        owner = item
        user = profile
        const point = item.mapToItem(parent, mouseX, mouseY)
        x = Math.max(0, Math.min(parent.width - width, point.x - width / 2))
        y = point.y >= height + 6 ? point.y - height - 6
                                  : Math.max(0, Math.min(parent.height - height, point.y + 8))
        scroll.contentItem.contentY = 0
        open()
    }

    function leave(item) {
        if (reveal.sourceItem === item) {
            reveal.stop()
            reveal.sourceItem = null
            reveal.profile = null
        }
        if (owner === item) dismiss.restart()
    }
    onOwnerChanged: if (!owner && visible) close()
    onClosed: { owner = null; user = null }
    Timer {
        id: dismiss
        interval: 250
        onTriggered: if (!hover.hovered) card.close()
    }
    Connections {
        target: card.owner
        function onVisibleChanged() { if (!card.owner.visible) card.close() }
    }

    contentItem: ScrollView {
        id: scroll
        clip: true
        contentWidth: availableWidth
        HoverHandler {
            id: hover
            onHoveredChanged: if (!hovered) dismiss.restart()
        }
        ColumnLayout {
            id: body
            width: scroll.availableWidth
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                Image {
                    Layout.preferredWidth: 64
                    Layout.preferredHeight: 64
                    visible: source.toString().length > 0
                    source: card.user && card.user.avatarUrl.toString()
                            ? "image://emoji/slack/" + card.user.avatarUrl : ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        font.bold: true
                        text: card.user ? card.user.fullName || card.user.username || card.user.userId : ""
                    }
                    Label {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        visible: text.length > 0
                        text: card.user && card.user.username ? "@" + card.user.username : ""
                    }
                }
            }
            Repeater {
                model: {
                    const u = card.user
                    if (!u) return []
                    const d = u.profileDetails
                    const lines = []
                    function add(label, value) { if (value) lines.push(label + "  " + value) }
                    if (!u.fullName) add(qsTr("Name"), [u.firstName, u.lastName].filter(Boolean).join(" "))
                    if (d.display_name !== u.username && d.display_name !== u.fullName)
                        add(qsTr("Display name"), d.display_name)
                    add(qsTr("Title"), d.title)
                    add(qsTr("Pronouns"), d.pronouns)
                    add(qsTr("Email"), u.email)
                    add(qsTr("Phone"), d.phone)
                    add(qsTr("Skype"), d.skype)
                    add(qsTr("Time zone"), d.timezone)
                    add(qsTr("Status"), [u.statusEmoji, u.status].filter(Boolean).join(" "))
                    const presence = ({[User.Active]: qsTr("Active"), [User.Away]: qsTr("Away"),
                                       [User.Dnd]: qsTr("Do not disturb"), [User.Deleted]: qsTr("Deactivated")})
                    add(qsTr("Presence"), presence[u.presence])
                    if (u.presence === User.Dnd && !isNaN(u.snoozeEnds.getTime()))
                        add(qsTr("Until"), u.snoozeEnds.toLocaleString(Qt.locale(), Locale.ShortFormat))
                    for (const field of d.custom || []) add(field.label || qsTr("Profile"), field.value)
                    add(qsTr("User ID"), u.userId)
                    add(qsTr("Bot ID"), u.botId)
                    add(qsTr("App ID"), u.appId)
                    return lines
                }
                Label {
                    required property string modelData
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    text: modelData
                }
            }
        }
    }
}
