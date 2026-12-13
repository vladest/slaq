import QtQuick
import QtQuick.Controls
import QtMultimedia
import QtQuick.Layouts
import ".."
import "../components"

import com.iskrembilen 1.0

Column {
    id: attachRoot
    required property Attachment attachment
    visible: !!attachment
    required property var chatModel
    signal openInSlack()

    spacing: Theme.paddingSmall

    SlaqTextTooltips {
        id: pretextLabel
        width: parent.width
        wrapMode: Text.Wrap
        chat: attachRoot.chatModel
        font.pointSize: Theme.fontSizeSmall
        visible: text.length > 0
        text: attachment?.pretext ?? ""
        height: visible ? implicitHeight : 0
        itemFocusOnUnselect: messageInput
    }

    Row {
        width: parent.width - Theme.paddingSmall*2
        spacing: Theme.paddingMedium

        Rectangle {
            id: color
            radius: 5
            width: 5
            height: attachmentColumn.implicitHeight
            color: !attachment || attachment.color === "theme" ? palette.highlight : attachment.color
        }

        Column {
            id: attachmentColumn
            width: parent.width - color.width - parent.spacing*2
            spacing: Theme.paddingSmall

            Row {
                id: authorRow
                width: parent.width - Theme.paddingSmall*2
                height: visible ? 16 : 0
                visible: !!attachment?.author_name
                spacing: Theme.paddingMedium
                Image {
                    source: attachment !== null && attachment.author_icon.toString().length > 0 ? "image://emoji/slack/" + attachment.author_icon : ""
                    sourceSize: Qt.size(16, 16)
                }
                SlaqTextTooltips {
                    width: parent.width
                    font.pointSize: Theme.fontSizeSmall
                    verticalAlignment: Text.AlignVCenter
                    font.weight: Font.Bold
                    text: attachment?.author_name ?? ""
                    wrapMode: Text.Wrap
                    itemFocusOnUnselect: messageInput
                }
            }

            Row {
                width: parent.width - Theme.paddingSmall*2
                visible: !!attachment?.title || !!attachment?.text
                spacing: Theme.paddingMedium

                Column {
                    id: colLayout
                    width: Math.max(0, parent.width - (thumbnail.visible ? thumbnail.width + parent.spacing : 0))
                    SlaqTextTooltips {
                        id: titleId
                        width: parent.width
                        chat: attachRoot.chatModel
                        font.pointSize: Theme.fontSizeSmall
                        font.bold: true
                        wrapMode: Text.Wrap
                        visible: text.length > 0
                        text: attachment?.title ?? ""
                        itemFocusOnUnselect: messageInput
                    }

                    SlaqTextTooltips {
                        id: valueId
                        width: parent.width
                        chat: attachRoot.chatModel
                        font.pointSize: Theme.fontSizeSmall
                        visible: text.length > 0
                        text: attachment?.text ?? ""
                        itemFocusOnUnselect: messageInput
                        wrapMode: Text.Wrap
                    }
                }

                Image {
                    id: thumbnail
                    visible: !imgRoot.isVideo && attachment !== null && attachment.thumb_url.toString().length > 0
                    source: visible && attachment ? "image://emoji/slack/" + attachment.thumb_url : ""
                    sourceSize: (attachment !== null && attachment.thumb_size.width > 0 && attachment.thumb_size.height > 0)
                                ? Qt.size(Theme.avatarSize, Theme.avatarSize / (attachment.thumb_size.width / attachment.thumb_size.height))
                                : Qt.size(Theme.avatarSize, Theme.avatarSize)
                }
            }

            AttachmentFieldGrid {
                width: parent.width
                fieldList: attachment?.fields ?? []
                chatModel: attachRoot.chatModel
            }

            AppMessageContent {
                width: parent.width
                parts: attachment ? attachment.appParts : []
                chatModel: attachRoot.chatModel
                focusTarget: messageInput || null
                onOpenInSlack: attachRoot.openInSlack()
            }

            Item {
                id: imgRoot
                readonly property string youtubeId: {
                    if (attachment == null) return ""
                    var id = youtubeParser.parseVideoId(attachment.from_url.toString())
                    if (id.length === 0) id = youtubeParser.parseVideoId(attachment.original_url.toString())
                    if (id.length === 0) id = youtubeParser.parseVideoId(attachment.titleLink.toString())
                    return id
                }
                readonly property url youtubeWatchUrl: {
                    if (attachment != null && attachment.from_url.toString().length > 0)
                        return attachment.from_url
                    if (attachment != null && attachment.original_url.toString().length > 0)
                        return attachment.original_url
                    return youtubeId.length > 0 ? ("https://www.youtube.com/watch?v=" + youtubeId) : ""
                }
                readonly property url youtubeThumbUrl: {
                    if (attachment != null && attachment.thumb_url.toString().length > 0)
                        return attachment.thumb_url
                    return youtubeId.length > 0 ? youtubeParser.thumbnailUrl(youtubeId) : ""
                }
                readonly property bool isThumb: attachment != null && attachment.thumb_url.toString().length > 0
                readonly property bool isImage: attachment != null && attachment.imageUrl.toString().length > 0
                readonly property bool isVideo: youtubeId.length > 0
                readonly property real src_width: isVideo
                                                  ? (isThumb && attachment && attachment.thumb_size.width > 0 ? attachment.thumb_size.width : 480)
                                                  : (attachment != null ? attachment.imageSize.width : 0)
                readonly property real src_height: isVideo
                                                   ? (isThumb && attachment && attachment.thumb_size.height > 0 ? attachment.thumb_size.height : 270)
                                                   : (attachment != null ? attachment.imageSize.height : 0)
                readonly property real maxCardWidth: isVideo
                                                     ? Math.min(480, Math.max(240, attachmentColumn.width))
                                                     : 640

                width: isVideo
                       ? maxCardWidth
                       : (src_width - Theme.paddingLarge * 4 > 640 ? 640 : src_width)
                height: (src_width > 0 && src_height > 0) ? Math.round(width / (src_width / src_height)) : 0

                AnimatedImage {
                    anchors.fill: parent
                    visible: !imgRoot.isVideo && attachment !== null && imgRoot.isImage
                    playing: visible && frameCount > 1 && Qt.application.state === Qt.ApplicationActive

                    asynchronous: true
                    fillMode: Image.PreserveAspectFit
                    source: visible && attachment ? attachment.imageUrl : ""
                    onStatusChanged: {
                        if (status == Image.Error) {
                            console.warn("image load error:", source)
                            source = "qrc:/icons/no-image.png"
                        }
                    }
                }

                YoutubePreviewCard {
                    anchors.fill: parent
                    visible: imgRoot.isVideo
                    youtubeId: imgRoot.youtubeId
                    videoTitle: attachment != null ? attachment.title : ""
                    watchUrl: imgRoot.youtubeWatchUrl
                    thumbUrl: imgRoot.youtubeThumbUrl
                    activeChannel: (typeof teamRoot === "undefined" || typeof channel === "undefined")
                                   ? true
                                   : (teamRoot != null && channel != null
                                      && navigationState.currentChannelId === channel.id
                                      && teamRoot.workspaceId === navigationState.teamId)
                }
            }

            Row {
                id: footerRow
                width: parent.width
                spacing: Theme.paddingMedium
                visible: !!attachment?.footer

                Image {
                    id: footerImage
                    fillMode: Image.PreserveAspectFit
                    visible: attachment !== null && attachment.footer_icon.toString().length > 0
                    source: visible && attachment ? "image://emoji/slack/" + attachment.footer_icon : ""
                    sourceSize: Qt.size(16, 16)
                }
                SlaqTextTooltips {
                    width: implicitWidth
                    font.pointSize: Theme.fontSizeSmall
                    chat: attachRoot.chatModel
                    text: attachment?.footer ?? ""
                    visible: text.length > 0
                }
                SlaqTextTooltips {
                    width: implicitWidth
                    font.pointSize: Theme.fontSizeSmall
                    chat: attachRoot.chatModel
                    text: attachment ? Qt.formatDateTime(attachment.ts, "dd MMM yyyy hh:mm") : ""
                    visible: !!attachment && attachment.ts > 0
                }
            }
        }
    }
}
