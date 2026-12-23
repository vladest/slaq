import QtQuick
import SlackComponents 1.0
import ".."

SlackText {
    id: slaqText
    verticalAlignment: Text.AlignVCenter
    wrapMode: Text.Wrap
    selectByMouse: true
    onLinkActivated: function(link) {
        const mention = /^slaq:\/\/user\/([UW][A-Z0-9]+)$/.exec(link)
        if (mention && chat) {
            const user = chat.mentionUser(mention[1])
            if (user) mentionProfileCard.showFor(slaqText, user, width / 2, height)
        } else {
            handleLink(link)
        }
    }
    onLinkHovered: function(link, x, y) {
        const mention = /^slaq:\/\/user\/([UW][A-Z0-9]+)$/.exec(link)
        if (mention && chat) {
            msgToolTip.close()
            mentionProfileCard.requestFor(slaqText, chat.mentionUser(mention[1]), x, y)
            return
        }
        mentionProfileCard.leave(slaqText)
        if (link !== "") {
            const teamMatch = /^slaq:\/\/usergroup\/([A-Z0-9]+)$/.exec(link)
            if (teamMatch && chat) {
                const handle = chat.userGroupHandle(teamMatch[1]) || chat.userGroupName(teamMatch[1]) || teamMatch[1]
                msgToolTip.text = (handle.startsWith("@") ? handle : ("@" + handle)) + " — " + qsTr("Click to view team")
            } else {
                msgToolTip.text = link
            }
            var coord = mapToItem(teamsSwipe, x, y)
            msgToolTip.x = coord.x - msgToolTip.width/2
            msgToolTip.y = coord.y - (msgToolTip.height + Theme.paddingLarge)
            msgToolTip.open()
        } else {
            msgToolTip.close()
        }
    }
    onImageHovered: function(imagelink, x, y) {
        if (imagelink.length <= 0) {
            msgToolTip.close()
            return
        }

        msgToolTip.text = imagelink.replace("image://emoji/", "")
        var coord = mapToItem(teamsSwipe, x, y)
        msgToolTip.x = coord.x - msgToolTip.width/2
        msgToolTip.y = coord.y - (slaqText.emojiHeight + msgToolTip.height + Theme.paddingSmall)
        msgToolTip.open()
    }
    itemFocusOnUnselect: messageInput
}

