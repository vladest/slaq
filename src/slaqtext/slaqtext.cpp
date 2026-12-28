#include <QLoggingCategory>
#include "slaqtext.h"
#include "slaqtext_p.h"
#include <QTextBoundaryFinder>
#include <QTextTable>

#include <QtGui/private/qtextdocument_p.h>
#include <QtQuick/private/qquicktextdocument_p.h>
#include <QtQuick/private/qsginternaltextnode_p.h>
#include <QtQuick/private/qsgcontext_p.h>
#include <QtQuick/qsgsimplerectnode.h>
#include <QtQuickTemplates2/private/qquicklabel_p_p.h>

#include "imagescache.h"
#include "messageformatter.h"

Q_STATIC_LOGGING_CATEGORY(lcSlackText, "slaq.SlackText")
Q_LOGGING_CATEGORY(lcSlackTextPrivate, "slaq.SlackTextPrivate")

static constexpr int inlineCodeProperty = QTextFormat::UserProperty + 125;

qreal alignedX(const qreal textWidth, const qreal itemWidth, int alignment)
{
    qreal x = 0;
    switch (alignment) {
    case Qt::AlignLeft:
    case Qt::AlignJustify:
        break;
    case Qt::AlignRight:
        x = itemWidth - textWidth;
        break;
    case Qt::AlignHCenter:
        x = (itemWidth - textWidth) / 2;
        break;
    }
    return x;
}

qreal alignedY(const qreal textHeight, const qreal itemHeight, int alignment)
{
    qreal y = 0;
    switch (alignment) {
    case Qt::AlignTop:
        break;
    case Qt::AlignBottom:
        y = itemHeight - textHeight;
        break;
    case Qt::AlignVCenter:
        y = (itemHeight - textHeight) / 2;
        break;
    }
    return y;
}

SlackText::SlackText(QQuickItem* parent)
    : QQuickLabel(parent)
{
    d_ptr = new SlackTextPrivate;
    d_ptr->q_ptr = this;
    Q_D(SlackText);
    d->init();
}

SlackText::~SlackText()
{
    delete d_ptr;
}

void SlackText::insertImage(QTextCursor& cursor, const QString& url, const QImage& img) {
    Q_D(SlackText);
    d->m_tp->extra->doc->addResource(QTextDocument::ImageResource, QUrl(url), img);
    QTextImageFormat fmt;
    fmt.setWidth(d->m_emojiWidth);
    fmt.setHeight(d->m_emojiHeight);
    fmt.setName(url);
    fmt.setVerticalAlignment(QTextCharFormat::AlignMiddle);
    cursor.insertImage(fmt, QTextFrameFormat::InFlow);
}

void SlackText::onImageLoaded(const QString &id)
{
    //qDebug() << __PRETTY_FUNCTION__ << id;
    Q_D(SlackText);
    ImagesCache* imageCache = ImagesCache::instance();

    int pos = d->m_requestedImages.value(id, -1);
    if (pos >= 0 && d->m_tp->extra.isAllocated() && d->m_tp->extra->doc) {
        d->m_requestedImages.remove(id);
        if (d->m_requestedImages.size() == 0) {
            disconnect(imageCache, &ImagesCache::imageLoaded,
                              this, &SlackText::onImageLoaded);
        }

        QImage img = imageCache->image(id);
        if (img.isNull()) {
            qCWarning(lcSlackText) << "Still no image for ID:" << id;
            return;
        }
        const QString imgUrl = "image://emoji/"+id;
        bool isundo = d->m_tp->extra->doc->isUndoRedoEnabled();
        d->m_tp->extra->doc->setUndoRedoEnabled(false);
        QTextCursor cursor(d->m_tp->extra->doc);
        cursor.setPosition(pos);
        insertImage(cursor, imgUrl, img);
        d->m_tp->extra->doc->setUndoRedoEnabled(isundo);
        d->m_tp->extra->doc->markContentsDirty(0, d->m_tp->extra->doc->characterCount());
        d->m_lp->updateSize();
        d->m_lp->updateLayout();
    }
}

bool SlackText::markupUpdate(const QString& markupQuote, const QStringList &markupEndQuote,
                             const QStringList& exceptions,
                             std::function<bool(QTextCursor& from, QString &selText)> markupReplace) {
    Q_D(SlackText);
    bool modified = false;

    QTextCursor fromCursor = d->m_tp->extra->doc->find(markupQuote, 0);
    while (!fromCursor.isNull()) {
        int exceptionLen = 0;
        bool replaced = false;
        const QString& textBlock = fromCursor.block().text().mid(fromCursor.position());
        //check for exceptions
        for (auto excStr : exceptions) {
            if (textBlock.startsWith(excStr)) {
                exceptionLen = excStr.size();
                break;
            }
        }
        if (exceptionLen  > 0) {
            //found exception. we dont want to proceed further. skip exception
            fromCursor = d->m_tp->extra->doc->find(markupQuote, fromCursor.position() + exceptionLen);
            continue;
        }

        QTextCursor toCursor;
        for (const QString& quote : markupEndQuote) {
            toCursor = d->m_tp->extra->doc->find(quote, fromCursor);
            if (!toCursor.isNull()) {
                break;
            }
        }
        if (!toCursor.isNull()) {
            // save cursor position
            QTextCursor _prevCursor = fromCursor;
            QTextCursor brCursor = d->m_tp->extra->doc->find(QChar(QChar::LineSeparator),
                                                             fromCursor);
            if (brCursor.isNull()) {
                brCursor = d->m_tp->extra->doc->find(QChar(QChar::ParagraphSeparator), fromCursor);
            }
            if (brCursor.isNull()) {
                brCursor = d->m_tp->extra->doc->find(QStringLiteral("<br/>"), fromCursor);
            }
            //check if is the same line
            if (brCursor.isNull() || brCursor.position() > toCursor.position()) {
                bool isundo = d->m_tp->extra->doc->isUndoRedoEnabled();
                d->m_tp->extra->doc->setUndoRedoEnabled(false);
                fromCursor.setPosition(toCursor.selectionEnd(), QTextCursor::KeepAnchor);
                QString selectedText = fromCursor.selectedText();
                //qDebug().noquote().nospace() << "selected [" << selectedText << "]";
                selectedText = selectedText.remove(markupQuote);
                replaced = markupReplace(fromCursor, selectedText);
                d->m_tp->extra->doc->setUndoRedoEnabled(isundo);
                if (replaced) {
                    modified = true;
                }
            }
            if (replaced) {
                fromCursor.clearSelection();
            } else {
                // return to first cursor plus quote character
                fromCursor = _prevCursor;
                fromCursor.movePosition(QTextCursor::NextCharacter,
                                        QTextCursor::MoveAnchor, markupQuote.size());

            }
        }
        fromCursor = d->m_tp->extra->doc->find(markupQuote, fromCursor);
    }
    return modified;
}

QString SlackText::preProcessText(const QString& txt) {
    QString _txt = txt;

    //qDebug().noquote().nospace() << "preprocess [" << txt << "]";
    QList<SlackUser *> mentions;
    bool missingChannel = false;
    MessageFormatter::replaceLinks(m_chat, _txt, &mentions, &missingChannel);
    for (const auto &connection : std::as_const(m_mentionConnections))
        disconnect(connection);
    m_mentionConnections.clear();
    if (m_chat && missingChannel) {
        m_mentionConnections << connect(m_chat, &ChatsModel::rowsInserted, this,
                                        [this] { setText(m_sourceText); }, Qt::QueuedConnection);
    }
    if (m_chat && txt.contains(QStringLiteral("subteam^"))) {
        m_mentionConnections << connect(m_chat, &ChatsModel::userGroupsChanged, this,
                                        [this] { setText(m_sourceText); });
    }
    for (SlackUser *user : mentions) {
        auto refresh = [this] { setText(m_sourceText); };
        m_mentionConnections << connect(user, &SlackUser::fullNameChanged, this, refresh, Qt::QueuedConnection)
                             << connect(user, &SlackUser::usernameChanged, this, refresh, Qt::QueuedConnection);
    }

    auto formatTextSegment = [](const QString &seg) -> QString {
        const QStringList lines = seg.split(QLatin1Char('\n'));
        QStringList out;
        out.reserve(lines.size());
        for (const QString &line : lines) {
            if (line.startsWith(QLatin1String("&gt; "))) {
                out.append(QStringLiteral("<span style=\"color:#1d9bd1;\">&#x258E;</span>&nbsp;") + line.mid(5));
            } else if (line == QLatin1String("&gt;")) {
                out.append(QStringLiteral("<span style=\"color:#1d9bd1;\">&#x258E;</span>"));
            } else if (line.startsWith(QLatin1String("• "))) {
                out.append(QStringLiteral("&nbsp;&nbsp;&#x2022;&nbsp;") + line.mid(2));
            } else {
                out.append(line);
            }
        }
        return out.join(QStringLiteral("<br/>"));
    };

    QStringList _blocks = _txt.split("```");
    // there must be at least 3 blocks and the numbers of blocks must be odd
    if (_blocks.size() > 2 && _blocks.size() % 2 == 1) {
        _txt = formatTextSegment(_blocks.at(0));
        for (int i = 1; i < _blocks.size(); i++) {
            if (i % 2 != 0) {
                _txt += "```";
                _txt += _blocks[i].replace(" ", QChar(QChar::Nbsp)).replace("\n", "<br/>");
                _txt += "```";
            } else {
                _txt += formatTextSegment(_blocks[i]);
            }
        }
    } else {
        _txt = formatTextSegment(_txt);
    }

    return _txt;
}

void SlackText::postProcessText() {
    Q_D(SlackText);




    if (d->m_dirty && d->m_tp->extra.isAllocated() && d->m_tp->extra->doc) {
        d->m_modified = false;
        m_hasInlineCode = false;
        const QPalette& palette = QGuiApplication::palette();
        bool singleQuote = false;
        QTextCursor prevCursor(d->m_tp->extra->doc);
        ImagesCache* imageCache = ImagesCache::instance();

        QString searchQuote = "```";

        while (!prevCursor.isNull() && !prevCursor.atEnd()) {
            prevCursor = d->m_tp->extra->doc->find(searchQuote, prevCursor);
            if (prevCursor.isNull()) {
                prevCursor = QTextCursor(d->m_tp->extra->doc);
                searchQuote = "`";
                singleQuote = true;
                prevCursor = d->m_tp->extra->doc->find(searchQuote, prevCursor);
            }

            if (!prevCursor.isNull()) {
                QTextCursor nextCursor = d->m_tp->extra->doc->find(searchQuote, prevCursor);
                if (nextCursor.isNull() && !singleQuote) {
                    qCWarning(lcSlackText) << "no next cursor found! Assume its will be end of the document";
                    nextCursor = d->m_tp->extra->doc->rootFrame()->lastCursorPosition();
                }
                if (nextCursor.isNull()) {
                    break;
                }
                d->m_modified = true;
                bool isundo = d->m_tp->extra->doc->isUndoRedoEnabled();
                d->m_tp->extra->doc->setUndoRedoEnabled(false);
                prevCursor.movePosition(QTextCursor::NextCharacter,
                                        QTextCursor::KeepAnchor,
                                        nextCursor.position() - prevCursor.position());
                QString selectedText = prevCursor.selectedText();
                //qDebug() << "found quote" << selectedText << singleQuote;
                selectedText = selectedText.remove(searchQuote);
                //prevCursor.removeSelectedText();

                if (singleQuote) {
                    QTextCharFormat chFmt = prevCursor.charFormat();
                    //make some extra space for better visibility
                    selectedText.prepend(" ");
                    selectedText += " ";
                    chFmt.setProperty(inlineCodeProperty, true);
                    chFmt.setFontFamilies({QStringLiteral("monospace")});
                    chFmt.clearForeground();
                    prevCursor.insertText(selectedText, chFmt);
                    m_hasInlineCode = true;
                    prevCursor = nextCursor;
                } else {
                    // Use a 1x1 QTextTable instead of a plain QTextFrame: Qt 6.12's
                    // QSGInternalTextNode dereferences qobject_cast<QTextTable*>(frame)
                    // when border > 0 and borderStyle != BorderStyle_None.
                    QTextTableFormat fmt;
                    fmt.setPosition(QTextFrameFormat::InFlow);
                    fmt.setBorderStyle(QTextFrameFormat::BorderStyle_Dashed);
                    fmt.setBorder(1);
                    fmt.setCellPadding(4);
                    fmt.setCellSpacing(0);
                    fmt.setBackground(QBrush(palette.color(QPalette::AlternateBase)));
                    fmt.setForeground(QBrush(palette.color(QPalette::Text)));
                    QTextTable *codeBlockTable = prevCursor.insertTable(1, 1, fmt);
                    if (codeBlockTable != nullptr) {
                        QTextCursor cellCursor = codeBlockTable->cellAt(0, 0).firstCursorPosition();
                        cellCursor.insertText(selectedText);
                        prevCursor = codeBlockTable->lastCursorPosition();
                    } else {
                        prevCursor = nextCursor;
                    }

                }
                d->m_tp->extra->doc->setUndoRedoEnabled(isundo);
            }
        }

        //search for emojis
        d->m_modified |= markupUpdate(":", QStringList() << ":" << " ",
                                      QStringList() << "//",
                                      [=] (QTextCursor& from, QString& selText) {
            if (selText.contains("skin-tone")) {
                from.removeSelectedText();
                return true;
            }
            EmojiInfo* einfo = imageCache->getEmojiInfo(selText);
            if (einfo != nullptr) {
                d->m_modified = true;
                from.removeSelectedText();
                //qDebug() << "found emoji" << selectedText << einfo << einfo->image();
                if (!(einfo->imagesExist() & EmojiInfo::ImageSlackTeam)) {
                    from.insertText(einfo->unified());
                } else {
                    const QString imgUrl = "image://emoji/"+selText;
                    QImage img = imageCache->image(selText);
                    if (img.isNull()) {
                        connect(imageCache, &ImagesCache::imageLoaded,
                                          this, &SlackText::onImageLoaded, Qt::UniqueConnection);
                        d->m_requestedImages[selText] = prevCursor.position();
                        //qWarning() << "img for" << selectedText << "not ready";
                    } else {
                        insertImage(from, imgUrl, img);
                    }
                }
                return true;
            }
            return false;
        });
        // Apply only the requested style so links and other inline formats survive.
        auto applyStyle = [this, d](const QString &marker, const QTextCharFormat &style) {
            d->m_modified |= markupUpdate(marker, {marker}, {},
                [&style](QTextCursor &cursor, QString &) {
                    const int start = cursor.selectionStart();
                    const int end = cursor.selectionEnd();
                    cursor.setPosition(end);
                    cursor.deletePreviousChar();
                    cursor.setPosition(start);
                    cursor.deleteChar();
                    cursor.setPosition(end - 2, QTextCursor::KeepAnchor);
                    cursor.mergeCharFormat(style);
                    return true;
                });
        };
        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        applyStyle(QStringLiteral("*"), bold);
        QTextCharFormat italic;
        italic.setFontItalic(true);
        applyStyle(QStringLiteral("_"), italic);
        QTextCharFormat strike;
        strike.setFontStrikeOut(true);
        applyStyle(QStringLiteral("~"), strike);

        if (d->m_modified) {
            //qDebug() << "updating";

            d->m_tp->extra->doc->markContentsDirty(0, d->m_tp->extra->doc->characterCount());
            d->m_lp->updateSize();
            d->m_lp->updateLayout();
            d->m_modified = false;
        }
        d->m_dirty = false;
    }
}

void SlackText::componentComplete()
{
    Q_D(SlackText);

    QQuickLabel::setRenderType(QtRendering);
    QQuickLabel::setTextFormat(RichText);
    const QPalette pal = d->m_lp->palette()->toQPalette();
    QQuickLabel::setColor(pal.windowText().color());
    QQuickLabel::setLinkColor(pal.link().color());
    QQuickLabel::componentComplete();
    postProcessText();
    // TODO: code highlight?
}


QColor SlackText::selectionColor() const
{
    Q_D(const SlackText);
    return d->selectionColor;
}

void SlackText::setSelectionColor(const QColor &color)
{
    Q_D(SlackText);
    if (d->selectionColor == color)
        return;

    d->selectionColor = color;
    if (d->hasSelectedText()) {
        d->textLayoutDirty = true;
        d->m_lp->updateType = QQuickTextPrivate::UpdatePaintNode;
        polish();
        update();
    }
    emit selectionColorChanged();
}
/*!
    \qmlproperty color QtQuick::TextInput::selectedTextColor

    The highlighted text color, used in selections.
*/
QColor SlackText::selectedTextColor() const
{
    Q_D(const SlackText);
    return d->selectedTextColor;
}

void SlackText::setSelectedTextColor(const QColor &color)
{
    Q_D(SlackText);
    if (d->selectedTextColor == color)
        return;

    d->selectedTextColor = color;
    if (d->hasSelectedText()) {
        d->textLayoutDirty = true;
        d->m_lp->updateType = QQuickTextPrivate::UpdatePaintNode;
        polish();
        update();
    }
    emit selectedTextColorChanged();
}

int SlackText::selectionStart() const
{
    Q_D(const SlackText);
    return d->lastSelectionStart;
}

int SlackText::selectionEnd() const
{
    Q_D(const SlackText);
    return d->lastSelectionEnd;
}

void SlackText::select(int start, int end)
{
    Q_D(SlackText);
    if (start < 0 || end < 0 || start > text().length() || end > text().length())
        return;
    d->setSelection(start, end-start);
}

QString SlackText::selectedText() const
{
    Q_D(const SlackText);
    return d->selectedText();
}

void SlackTextPrivate::init()
{
    Q_Q(SlackText);

    m_lp = QQuickLabelPrivate::get(qobject_cast<QQuickLabel *>(q_ptr));
    m_tp = QQuickTextPrivate::get(qobject_cast<QQuickText *>(q_ptr));

#if QT_CONFIG(clipboard)
    if (QGuiApplication::clipboard()->supportsSelection())
        q->setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton);
    else
#endif
        q->setAcceptedMouseButtons(Qt::LeftButton);

    const QPalette& palette = QGuiApplication::palette();
    selectionColor = palette.color(QPalette::Highlight);
    selectedTextColor = palette.color(QPalette::HighlightedText);

    lastSelectionStart = 0;
    lastSelectionEnd = 0;
}

int SlackTextPrivate::findInMask(int pos, bool forward, bool findSeparator, QChar searchChar) const
{
    if (pos >= m_maxLength || pos < 0)
        return -1;

    int end = forward ? m_maxLength : -1;
    int step = forward ? 1 : -1;
    int i = pos;

    while (i != end) {
        if (findSeparator) {
            if (m_maskData[i].separator && m_maskData[i].maskChar == searchChar)
                return i;
        } else {
            if (!m_maskData[i].separator) {
                return i;
            }
        }
        i += step;
    }
    return -1;
}

void SlackTextPrivate::moveSelectionCursor(int pos, bool mark)
{
    Q_Q(SlackText);

    if (pos != m_cursor) {
        separate();
        if (m_maskData)
            pos = pos > m_cursor ? nextMaskBlank(pos) : prevMaskBlank(pos);
    }
    if (mark) {
        int anchor;
        if (m_selend > m_selstart && m_cursor == m_selstart)
            anchor = m_selend;
        else if (m_selend > m_selstart && m_cursor == m_selend)
            anchor = m_selstart;
        else
            anchor = m_cursor;
        m_selstart = qMin(anchor, pos);
        m_selend = qMax(anchor, pos);
    } else {
        internalDeselect();
    }
    m_cursor = pos;
    if (mark || m_selDirty) {
        m_selDirty = false;
        emit q->selectionChanged();
    }
}

QRectF SlackText::positionToRectangle(int pos)
{
    Q_D(SlackText);
    QTextLine l = d->m_lp->layout.lineForTextPosition(pos);
    if (!l.isValid())
        return QRectF();
    qreal x = l.cursorToX(pos)/* - d->hscroll*/;
    qreal y = l.y()/* - d->vscroll*/;
    qreal w = 1;
    return QRectF(x, y, w, l.height());
}

int SlackText::positionAt(qreal x, qreal y, int position) const
{
    Q_D(const SlackText);

    int pos = d->positionAt(x, y, QTextLine::CursorPosition(position));
    const int cursor = d->m_cursor;
    if (pos > cursor) {
#if QT_CONFIG(im)
        const int preeditLength = 0;
        pos = pos > cursor + preeditLength
                ? pos - preeditLength
                : cursor;
#else
        pos = cursor;
#endif
    }
    return pos;
}

int SlackTextPrivate::positionAt(qreal x, qreal y, QTextLine::CursorPosition position) const
{
    Q_Q(const SlackText);
    Q_UNUSED(position);
    int pos = 0;

    if (m_tp->richText && m_tp->extra.isAllocated() && m_tp->extra->doc) {
        QPointF translatedMousePos = QPointF(x, y);
        translatedMousePos.rx() -= q->leftPadding() + alignedX(m_tp->layedOutTextRect.width(), m_tp->availableWidth(), q->effectiveHAlign());
        translatedMousePos.ry() -= q->topPadding() + alignedY(m_tp->layedOutTextRect.height() + m_tp->lineHeightOffset(), m_tp->availableHeight(), m_tp->vAlign);
        pos = m_tp->extra->doc->documentLayout()->hitTest(translatedMousePos, Qt::FuzzyHit);
    }
    return pos;
}

void SlackText::invalidateFontCaches()
{
    QQuickText::invalidateFontCaches();
}

void SlackText::mouseDoubleClickEvent(QMouseEvent *event)
{
    Q_D(SlackText);

    if (d->selectByMouse && event->button() == Qt::LeftButton) {
        //#if QT_CONFIG(im)
        //        d->commitPreedit();
        //#endif
        int cursor = d->positionAt(event->position());
        qCDebug(lcSlackText) << __PRETTY_FUNCTION__ << cursor << event->position() << event->scenePosition();
        d->selectWordAtPos(cursor);
        event->setAccepted(true);
        if (!d->hasPendingTripleClick()) {
            d->tripleClickStartPoint = event->position();
            d->tripleClickTimer.start();
        }
//        d->m_tp->extra->doc->markContentsDirty(0, d->m_tp->extra->doc->characterCount());
//        d->m_lp->updateSize();
//        d->m_lp->updateLayout();
    } else {
        //        if (d->sendMouseEventToInputContext(event))
        //            return;
        QQuickLabel::mouseDoubleClickEvent(event);
    }
}


/*!
    \internal

    Sets the selection to cover the word at the given cursor position.
    The word boundaries are defined by the behavior of QTextLayout::SkipWords
    cursor mode.
*/
void SlackTextPrivate::selectWordAtPos(int cursor)
{
    Q_Q(SlackText);
    int next = cursor + 1;
    if (next > end())
        --next;

    int c = 0;
    int end = 0;
    if (m_lp->richText) {
        QTextDocumentPrivate* td_p = QTextDocumentPrivate::get(m_tp->extra->doc);
        c = td_p->previousCursorPosition(next, QTextLayout::SkipWords);
        end = td_p->nextCursorPosition(c, QTextLayout::SkipWords);
        qCDebug(lcSlackTextPrivate) << cursor << next << c << end <<m_tp->extra->doc->toPlainText();
    } else {
        c = m_lp->layout.previousCursorPosition(next, QTextLayout::SkipWords);
        end = m_lp->layout.nextCursorPosition(c, QTextLayout::SkipWords);
    }
    moveSelectionCursor(c, false);
    // ## text layout should support end of words.
    while (end > cursor && m_tp->extra->doc->toPlainText().at(end-1).isSpace())
        --end;
    moveSelectionCursor(end, true);
}


#if QT_CONFIG(clipboard)
/*!
    \internal

    Copies the currently selected text into the clipboard using the given
    \a mode.

    \note If the echo mode is set to a mode other than Normal then copy
    will not work.  This is to prevent using copy as a method of bypassing
    password features of the line control.
*/
void SlackTextPrivate::copy(QClipboard::Mode mode) const
{
    QString t = selectedText();
    if (!t.isEmpty()) {
        QGuiApplication::clipboard()->setText(t, mode);
    }
}

#endif // clipboard

/*!
    \qmlmethod QtQuick::TextInput::copy()

    Copies the currently selected text to the system clipboard.

    \note If the echo mode is set to a mode other than Normal then copy
    will not work.  This is to prevent using copy as a method of bypassing
    password features of the line control.
*/
void SlackText::copy()
{
    Q_D(SlackText);
    d->copy();
}

void SlackText::mousePressEvent(QMouseEvent *event)
{
    Q_D(SlackText);

    d->pressPos = event->position();

    if (!d->selectByMouse) {
        if (event->button() == Qt::LeftButton && d->m_tp->richText && d->m_tp->extra.isAllocated() && d->m_tp->extra->doc) {
            QPointF translated = event->position();
            translated.rx() -= leftPadding() + alignedX(d->m_tp->layedOutTextRect.width(), d->m_tp->availableWidth(), effectiveHAlign());
            translated.ry() -= topPadding() + alignedY(d->m_tp->layedOutTextRect.height() + d->m_tp->lineHeightOffset(), d->m_tp->availableHeight(), d->m_tp->vAlign);
            if (!d->m_tp->extra->doc->documentLayout()->anchorAt(translated).isEmpty()) {
                event->setAccepted(true);
                return;
            }
        }
        event->ignore();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        setKeepMouseGrab(true);
        d->selectPressed = true;
        forceActiveFocus();
        QPointF distanceVector = d->pressPos - d->tripleClickStartPoint;
        if (d->hasPendingTripleClick()
                && distanceVector.manhattanLength() < QGuiApplication::styleHints()->startDragDistance()) {
            event->setAccepted(true);
            selectAll();
            return;
        }
    }

    bool mark = (event->modifiers() & Qt::ShiftModifier) && d->selectByMouse;
    int cursor = d->positionAt(event->position());
    d->moveSelectionCursor(cursor, mark);

    QQuickLabel::mousePressEvent(event);
    event->setAccepted(true);
}

void SlackText::mouseMoveEvent(QMouseEvent *event)
{
    Q_D(SlackText);

    if (d->selectPressed && d->selectByMouse) {
        setKeepMouseGrab(true);
        moveCursorSelection(d->positionAt(event->position()), d->mouseSelectionMode);
        event->setAccepted(true);
    } else {
        QQuickLabel::mouseMoveEvent(event);
    }
}

void SlackText::mouseReleaseEvent(QMouseEvent *event)
{
    Q_D(SlackText);
    //    if (d->sendMouseEventToInputContext(event))
    //        return;
    if (event->button() == Qt::LeftButton && keepMouseGrab() == false && d->hasSelectedText() == false) {
        QString link = d->m_tp->anchorAt(event->position());
        if (!link.isEmpty()) {
            const QString targetLink = (d->m_tp->extra.isAllocated() && !d->m_tp->extra->activeLink.isEmpty())
                                           ? d->m_tp->extra->activeLink
                                           : link;
            if (d->m_tp->extra.isAllocated()) {
                d->m_tp->extra->activeLink.clear();
            }
            d->selectPressed = false;
            setKeepMouseGrab(false);
            qCDebug(lcSlackText) << "activating link:" << targetLink << text() << d->m_selstart << d->m_selend;
            emit linkActivated(targetLink);
            event->setAccepted(true);
            return;
        }
    } else if (d->selectPressed) {
        d->selectPressed = false;
        setKeepMouseGrab(false);
        if (d->hasSelectedText() == true) {
            forceActiveFocus();
        }
    }
#if QT_CONFIG(clipboard)
    if (QGuiApplication::clipboard()->supportsSelection()) {
        if (event->button() == Qt::LeftButton) {
            d->copy(QClipboard::Selection);
        } else if (event->button() == Qt::MiddleButton) {
            d->deselect();
        }
    }
#endif

    if (!event->isAccepted())
        QQuickLabel::mouseReleaseEvent(event);
}

void SlackText::mouseUngrabEvent()
{
    Q_D(SlackText);
    d->selectPressed = false;
    setKeepMouseGrab(false);
}

void SlackText::updateCursor()
{
    Q_D(SlackText);
    if (!d->m_linkHovered.isEmpty()) {
        setCursor(Qt::PointingHandCursor);
    } else if (d->selectByMouse) {
        setCursor(Qt::IBeamCursor);
    } else {
        unsetCursor();
    }
}

void SlackText::clearHoverState()
{
    Q_D(SlackText);
    if (!d->m_linkHovered.isEmpty()) {
        d->m_linkHovered.clear();
        emit linkHovered(d->m_linkHovered, 0, 0);
    }
    if (!d->m_imageHovered.isEmpty()) {
        d->m_imageHovered.clear();
        emit imageHovered(d->m_imageHovered, 0, 0);
    }
    updateCursor();
}

void SlackText::updateHoverAt(const QPointF &pos)
{
    Q_D(SlackText);
    QString link;
    QString imglink;
    QPointF translatedMousePos = pos;
    translatedMousePos.rx() -= leftPadding();
    translatedMousePos.ry() -= topPadding() + alignedY(d->m_tp->layedOutTextRect.height() + d->m_tp->lineHeightOffset(),
                                                       d->m_tp->availableHeight(), d->m_tp->vAlign);
    if (d->m_tp->richText && d->m_tp->extra.isAllocated() && d->m_tp->extra->doc) {
        translatedMousePos.rx() -= alignedX(d->m_tp->layedOutTextRect.width(), d->m_tp->availableWidth(),
                                            effectiveHAlign());
        link = d->m_tp->extra->doc->documentLayout()->anchorAt(translatedMousePos);
        imglink = d->m_tp->extra->doc->documentLayout()->imageAt(translatedMousePos);
    }
    if (link != d->m_linkHovered) {
        d->m_linkHovered = link;
        emit linkHovered(link, translatedMousePos.x(), translatedMousePos.y());
        updateCursor();
    }
    if (imglink != d->m_imageHovered) {
        d->m_imageHovered = imglink;
        emit imageHovered(imglink, translatedMousePos.x(), translatedMousePos.y());
    }
}

void SlackText::hoverEnterEvent(QHoverEvent *event)
{
    updateHoverAt(event->position());
    QQuickLabel::hoverEnterEvent(event);
}

void SlackText::hoverMoveEvent(QHoverEvent *event)
{
    updateHoverAt(event->position());
    QQuickLabel::hoverMoveEvent(event);
}

void SlackText::hoverLeaveEvent(QHoverEvent *event)
{
    QQuickLabel::hoverLeaveEvent(event);
    clearHoverState();
}

void SlackText::itemChange(ItemChange change, const ItemChangeData &value)
{
    if ((change == ItemVisibleHasChanged && !value.boolValue)
        || (change == ItemEnabledHasChanged && !value.boolValue)
        || (change == ItemSceneChange && value.window == nullptr)) {
        clearHoverState();
    }
    QQuickLabel::itemChange(change, value);
}

/**
 * @brief SlackText::updatePaintNode. Direct copy of QQuickText one with select modifications. Keep in sync
 * @param oldNode
 * @param data
 * @return
 */

QSGNode *SlackText::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data)
{
    Q_UNUSED(data);
    Q_D(SlackText);

    if (d->m_lp->text.isEmpty()) {
        delete oldNode;
        return nullptr;
    }

    if (d->m_lp->updateType != QQuickTextPrivate::UpdatePaintNode && oldNode != nullptr) {
        // Update done in preprocess() in the nodes
        d->m_lp->updateType = QQuickTextPrivate::UpdateNone;
        return oldNode;
    }

    d->m_tp->updateType = QQuickTextPrivate::UpdateNone;

    const qreal dy = alignedY(d->m_lp->layedOutTextRect.height() + d->m_lp->lineHeightOffset(), d->m_lp->availableHeight(), d->m_lp->vAlign) + topPadding();

    auto *root = oldNode ? oldNode : new QSGNode;
    if (!oldNode) {
        root->appendChildNode(new QSGNode);
        root->appendChildNode(d->m_lp->sceneGraphContext()->createInternalTextNode(d->m_lp->sceneGraphRenderContext()));
    }
    auto *backgrounds = root->firstChild();
    while (auto *child = backgrounds->firstChild())
        delete child;
    auto *node = static_cast<QSGInternalTextNode *>(root->lastChild());

    node->setFiltering(smooth() ? QSGTexture::Linear : QSGTexture::Nearest);
    node->setTextStyle(QSGTextNode::TextStyle(d->m_lp->style));
    node->setRenderType(QSGTextNode::RenderType(d->m_lp->renderType));
    node->setRenderTypeQuality(d->m_lp->renderTypeQuality());

    QSGInternalTextNode::RecycleBin recycleBin;
    node->recycle(&recycleBin);
    node->setMatrix(QMatrix4x4());

    node->setColor(QColor::fromRgba(d->m_lp->color));
    node->setStyleColor(QColor::fromRgba(d->m_lp->styleColor));
    node->setLinkColor(QColor::fromRgba(d->m_lp->linkColor));
    node->setSelectionColor(d->selectionColor);
    node->setSelectionTextColor(d->selectedTextColor);
    node->setDevicePixelRatio(d->m_lp->effectiveDevicePixelRatio());

    if (d->m_lp->richText) {
        node->setViewport(clipRect());
        const qreal dx = alignedX(d->m_lp->layedOutTextRect.width(), d->m_lp->availableWidth(), effectiveHAlign()) + leftPadding();
        d->m_lp->ensureDoc();
        const int selStart = d->hasSelectedText() ? d->selectionStart() : -1;
        const int selEnd = d->hasSelectedText() ? d->selectionEnd() - 1 : -1;
        if (m_hasInlineCode) {
            const auto *doc = d->m_tp->extra->doc;
            const QColor fill = color().lightnessF() > 0.5 ? QColor("#303237") : QColor("#e9ebee");
            for (auto block = doc->begin(); block.isValid(); block = block.next()) {
                const QPointF origin = doc->documentLayout()->blockBoundingRect(block).topLeft() + QPointF(dx, dy);
                for (auto it = block.begin(); !it.atEnd(); ++it) {
                    const auto run = it.fragment();
                    if (!run.charFormat().boolProperty(inlineCodeProperty))
                        continue;
                    const int start = run.position() - block.position();
                    const int end = start + run.length();
                    const auto *layout = block.layout();
                    for (int i = 0; i < layout->lineCount(); ++i) {
                        const auto line = layout->lineAt(i);
                        const int first = qMax(start, line.textStart());
                        const int last = qMin(end, line.textStart() + line.textLength());
                        if (first >= last)
                            continue;
                        const qreal x1 = line.cursorToX(first), x2 = line.cursorToX(last);
                        QRectF rect(qMin(x1, x2), line.y() - 2, qAbs(x2 - x1), line.height() + 4);
                        auto *pill = d->m_lp->sceneGraphContext()->createInternalRectangleNode();
                        pill->setRect(rect.translated(origin));
                        pill->setColor(fill);
                        pill->setRadius(4);
                        pill->update();
                        backgrounds->appendChildNode(pill);
                    }
                }
            }
        }
        node->addTextDocument(QPointF(dx, dy), d->m_tp->extra->doc, &recycleBin, selStart, selEnd);
    }

    d->m_lp->containsUnscalableGlyphs = node->containsUnscalableGlyphs();

    // The font caches have now been initialized on the render thread, so they have to be
    // invalidated before we can use them from the main thread again.
    invalidateFontCaches();

    node->discardUnusedNodes(&recycleBin);

    return root;
}

void SlackText::deselect()
{
    Q_D(SlackText);
    d->deselect();
}

void SlackText::selectAll()
{
    Q_D(SlackText);
    d->setSelection(0, text().length());
}

void SlackText::selectWord()
{
    Q_D(SlackText);
    d->selectWordAtPos(d->m_cursor);
}

bool SlackText::selectByMouse() const
{
    Q_D(const SlackText);
    return d->selectByMouse;
}

void SlackText::setSelectByMouse(bool on)
{
    Q_D(SlackText);
    if (d->selectByMouse != on) {
        d->selectByMouse = on;
        if (!on) {
            d->selectPressed = false;
            setKeepMouseGrab(false);
            d->deselect();
        }
        updateCursor();
        emit selectByMouseChanged(on);
    }
}

SlackText::SelectionMode SlackText::mouseSelectionMode() const
{
    Q_D(const SlackText);
    return d->mouseSelectionMode;
}

void SlackText::setMouseSelectionMode(SelectionMode mode)
{
    Q_D(SlackText);
    if (d->mouseSelectionMode != mode) {
        d->mouseSelectionMode = mode;
        emit mouseSelectionModeChanged(mode);
    }
}

bool SlackText::persistentSelection() const
{
    Q_D(const SlackText);
    return d->persistentSelection;
}

void SlackText::setTextFormat(TextFormat format)
{
    QQuickLabel::setTextFormat(format);
}

QQuickText::TextFormat SlackText::textFormat() const
{
    return QQuickLabel::textFormat();
}

QString SlackText::text() const
{
    return QQuickLabel::text();
}

void SlackText::setText(const QString &txt)
{
    Q_D(SlackText);
    if (!d->m_linkHovered.isEmpty() || !d->m_imageHovered.isEmpty()) {
        clearHoverState();
    }
    //preprocess text to replace CRs and spaces for frames, otherwize wordwarp not working
    m_sourceText = txt;
    QString _txt = preProcessText(txt);
    QQuickLabel::setText(_txt.isEmpty() ? txt : _txt);
    d->m_dirty = true;
    postProcessText();
}

QString SlackText::hoveredLink() const
{
    Q_D(const SlackText);
    return d->m_linkHovered;
}

QString SlackText::hoveredImage() const
{
    Q_D(const SlackText);
    return d->m_imageHovered;
}

ChatsModel *SlackText::chat() const
{
    return m_chat;
}

QQuickItem *SlackText::itemFocusOnUnselect() const
{
    Q_D(const SlackText);
    return d->m_itemFocusOnUnselect;
}

qreal SlackText::emojiWidth() const
{
    Q_D(const SlackText);
    return d->m_emojiWidth;
}

qreal SlackText::emojiHeight() const
{
    Q_D(const SlackText);
    return d->m_emojiHeight;
}

void SlackText::setPersistentSelection(bool on)
{
    Q_D(SlackText);
    if (d->persistentSelection == on)
        return;
    d->persistentSelection = on;
    emit persistentSelectionChanged();
}

void SlackText::setChat(ChatsModel *chat)
{
    if (m_chat == chat)
        return;

    m_chat = chat;
    if (!m_sourceText.isEmpty())
        setText(m_sourceText);
    emit chatChanged(m_chat);
}

void SlackText::setItemFocusOnUnselect(QQuickItem *itemFocusOnUnselect)
{
    Q_D(SlackText);
    if (d->m_itemFocusOnUnselect == itemFocusOnUnselect)
        return;

    d->m_itemFocusOnUnselect = itemFocusOnUnselect;
    emit itemFocusOnUnselectChanged(d->m_itemFocusOnUnselect);
}

void SlackText::setEmojiWidth(qreal emojiWidth)
{
    Q_D(SlackText);
    if (qFuzzyCompare(d->m_emojiWidth, emojiWidth))
        return;

    d->m_emojiWidth = emojiWidth;
    emit emojiWidthChanged(d->m_emojiWidth);
}

void SlackText::setEmojiHeight(qreal emojiHeight)
{
    Q_D(SlackText);
    if (qFuzzyCompare(d->m_emojiHeight, emojiHeight))
        return;

    d->m_emojiHeight = emojiHeight;
    emit emojiHeightChanged(d->m_emojiHeight);
}

void SlackText::moveCursorSelection(int position)
{
    Q_D(SlackText);
    d->moveSelectionCursor(position, true);
}

void SlackText::moveCursorSelection(int pos, SelectionMode mode)
{
    Q_D(SlackText);

    if (d->m_tp->extra->doc == nullptr) {
        return;
    }
    const QString text = d->m_tp->extra->doc->toPlainText();
    //qDebug() << pos << mode << d->m_cursor;
    if (mode == SelectCharacters) {
        d->moveSelectionCursor(pos, true);
    } else if (pos != d->m_cursor){
        const int cursor = d->m_cursor;
        int anchor;
        if (!d->hasSelectedText())
            anchor = d->m_cursor;
        else if (d->selectionStart() == d->m_cursor)
            anchor = d->selectionEnd();
        else
            anchor = d->selectionStart();

        if (anchor < pos || (anchor == pos && cursor < pos)) {

            QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
            finder.setPosition(anchor);

            const QTextBoundaryFinder::BoundaryReasons reasons = finder.boundaryReasons();
            if (anchor < text.length() && (reasons == QTextBoundaryFinder::NotAtBoundary
                                           || (reasons & QTextBoundaryFinder::EndOfItem))) {
                finder.toPreviousBoundary();
            }
            anchor = finder.position() != -1 ? finder.position() : 0;

            finder.setPosition(pos);
            if (pos > 0 && !finder.boundaryReasons())
                finder.toNextBoundary();
            const int cursor = finder.position() != -1 ? finder.position() : text.length();

            d->setSelection(anchor, cursor - anchor);
        } else if (anchor > pos || (anchor == pos && cursor > pos)) {
            QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
            finder.setPosition(anchor);

            const QTextBoundaryFinder::BoundaryReasons reasons = finder.boundaryReasons();
            if (anchor > 0 && (reasons == QTextBoundaryFinder::NotAtBoundary
                               || (reasons & QTextBoundaryFinder::StartOfItem))) {
                finder.toNextBoundary();
            }
            anchor = finder.position() != -1 ? finder.position() : text.length();

            finder.setPosition(pos);
            if (pos < text.length() && !finder.boundaryReasons())
                finder.toPreviousBoundary();
            const int cursor = finder.position() != -1 ? finder.position() : 0;

            d->setSelection(anchor, cursor - anchor);
        }
    }
}

void SlackText::selectionChanged()
{
    Q_D(SlackText);
    d->textLayoutDirty = true; //TODO: Only update rect in selection
    d->m_lp->updateType = QQuickTextPrivate::UpdatePaintNode;
    polish();
    update();
    emit selectedTextChanged();

    if (d->lastSelectionStart != d->selectionStart()) {
        d->lastSelectionStart = d->selectionStart();
        if (d->lastSelectionStart == -1)
            d->lastSelectionStart = d->m_cursor;
        emit selectionStartChanged();
    }
    if (d->lastSelectionEnd != d->selectionEnd()) {
        d->lastSelectionEnd = d->selectionEnd();
        if (d->lastSelectionEnd == -1)
            d->lastSelectionEnd = d->m_cursor;
        emit selectionEndChanged();
    }
    if (d->hasSelectedText() == false && !d->selectByMouse && d->m_itemFocusOnUnselect != nullptr) {
        d->m_itemFocusOnUnselect->forceActiveFocus();
    }
}

void SlackTextPrivate::setSelection(int start, int length)
{
    Q_Q(SlackText);

    if (start < 0 || start > m_tp->extra->doc->toPlainText().length()) {
        qCWarning(lcSlackTextPrivate, "SlackTextPrivate::setSelection: Invalid start position");
        return;
    }

    if (length > 0) {
        if (start == m_selstart && start + length == m_selend && m_cursor == m_selend)
            return;
        m_selstart = start;
        m_selend = qMin(start + length, m_tp->extra->doc->toPlainText().length());
        m_cursor = m_selend;
    } else if (length < 0){
        if (start == m_selend && start + length == m_selstart && m_cursor == m_selstart)
            return;
        m_selstart = qMax(start + length, 0);
        m_selend = start;
        m_cursor = m_selstart;
    } else if (m_selstart != m_selend) {
        m_selstart = 0;
        m_selend = 0;
        m_cursor = start;
    } else {
        m_cursor = start;
        return;
    }
    emit q->selectionChanged();
}

bool SlackTextPrivate::finishChange(bool update)
{
    Q_Q(SlackText);

    Q_UNUSED(update)

    bool alignmentChanged = false;
    bool textChanged = false;

    if (m_selDirty) {
        m_selDirty = false;
        emit q->selectionChanged();
    }

    return true;
}

void SlackTextPrivate::updateLayout()
{
    Q_Q(SlackText);

    if (!q->isComponentComplete())
        return;

    m_lp->updateLayout();
}

void SlackText::keyPressEvent(QKeyEvent* ev)
{
    Q_D(SlackText);
    // Don't allow MacOSX up/down support, and we don't allow a completer.
    bool ignore = (ev->key() == Qt::Key_Up || ev->key() == Qt::Key_Down) && ev->modifiers() == Qt::NoModifier;
    if (ignore) {
        ev->ignore();
    } else {
        d->processKeyEvent(ev);
    }
    if (!ev->isAccepted())
        QQuickLabel::keyPressEvent(ev);
}

void SlackTextPrivate::processKeyEvent(QKeyEvent* event)
{
    Q_Q(SlackText);

    if (event == QKeySequence::Copy) {
        copy();
        event->accept();
    } else if (selectByMouse && event == QKeySequence::SelectAll) {
        q->selectAll();
        event->accept();
    } else {
        event->ignore();
    }
}
