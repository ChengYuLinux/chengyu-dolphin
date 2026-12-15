/*
 * SPDX-FileCopyrightText: 2012 Peter Penz <peter.penz19@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kitemlistroleeditor.h"

#include <KIO/Global>

#include <QApplication>
#include <QPalette>

KItemListRoleEditor::KItemListRoleEditor(QWidget *parent)
    : KTextEdit(parent)
    , m_role()
    , m_blockFinishedSignal(false)
{
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setAcceptRichText(false);
    enableFindReplace(false);
    document()->setDocumentMargin(0);
    setCheckSpellingEnabled(false);

    if (parent) {
        parent->installEventFilter(this);
    }

    connect(this, &KItemListRoleEditor::textChanged, this, &KItemListRoleEditor::autoAdjustSize);
    ensureOpaqueEditingBackground();
}

KItemListRoleEditor::~KItemListRoleEditor() = default;

void KItemListRoleEditor::setRole(const QByteArray &role)
{
    m_role = role;
}

QByteArray KItemListRoleEditor::role() const
{
    return m_role;
}

void KItemListRoleEditor::setAllowUpDownKeyChainEdit(bool allowChainEdit)
{
    m_allowUpDownKeyChainEdit = allowChainEdit;
}

bool KItemListRoleEditor::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget()) {
        const QEvent::Type type = event->type();
        if (type == QEvent::Resize) {
            emitRoleEditingFinished();
        } else if (type == QEvent::PaletteChange || type == QEvent::StyleChange) {
            // The view applies the new theme before this filter runs again.
            ensureOpaqueEditingBackground();
        }
    }

    return KTextEdit::eventFilter(watched, event);
}

bool KItemListRoleEditor::event(QEvent *event)
{
    const QEvent::Type type = event->type();
    if (type == QEvent::PaletteChange || type == QEvent::StyleChange || type == QEvent::Show) {
        ensureOpaqueEditingBackground();
    }

    if (type == QEvent::FocusOut) {
        QFocusEvent *focusEvent = static_cast<QFocusEvent *>(event);
        if (focusEvent->reason() != Qt::PopupFocusReason) {
            emitRoleEditingFinished();
        }
    }
    return KTextEdit::event(event);
}

void KItemListRoleEditor::ensureOpaqueEditingBackground()
{
    if (m_forcingOpaqueBase) {
        return;
    }

    // Parent palette follows the theme. palette() still contains the opaque
    // Base written on the previous pass, so a light-to-dark switch would keep
    // a white field under the new light text.
    const QPalette inherited = parentWidget() ? parentWidget()->palette() : QApplication::palette();
    QPalette opaque;
    opaque.setResolveMask(0);
    const QPalette::ColorGroup groups[] = {QPalette::Active, QPalette::Inactive, QPalette::Disabled};
    for (const QPalette::ColorGroup group : groups) {
        QColor base = inherited.color(group, QPalette::Base);
        base.setAlpha(255);
        opaque.setColor(group, QPalette::Base, base);
    }

    const auto sameOpaqueBase = [&groups](const QPalette &current, const QPalette &wanted) {
        if (current.resolveMask() != wanted.resolveMask()) {
            return false;
        }
        for (const QPalette::ColorGroup group : groups) {
            if (current.color(group, QPalette::Base) != wanted.color(group, QPalette::Base)) {
                return false;
            }
        }
        return true;
    };

    m_forcingOpaqueBase = true;
    if (!sameOpaqueBase(palette(), opaque)) {
        setPalette(opaque);
    }
    if (QWidget *textViewport = viewport()) {
        textViewport->setAutoFillBackground(true);
        if (!sameOpaqueBase(textViewport->palette(), opaque)) {
            textViewport->setPalette(opaque);
        }
    }
    m_forcingOpaqueBase = false;
}

void KItemListRoleEditor::setFinishedSignalBlocked(bool blocked)
{
    m_blockFinishedSignal = blocked;
}

void KItemListRoleEditor::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Escape:
        // Emitting the signal roleEditingCanceled might result
        // in losing the focus. Per default losing the focus emits
        // a roleEditingFinished signal (see KItemListRoleEditor::event),
        // which is not wanted in this case.
        m_blockFinishedSignal = true;
        Q_EMIT roleEditingCanceled(m_role, KIO::encodeFileName(toPlainText()));
        m_blockFinishedSignal = false;
        event->accept();
        return;
    case Qt::Key_Enter:
    case Qt::Key_Return:
        emitRoleEditingFinished();
        event->accept();
        return;
    case Qt::Key_Tab:
    case Qt::Key_Down:
        if (m_allowUpDownKeyChainEdit || event->key() == Qt::Key_Tab) {
            emitRoleEditingFinished(EditNext);
            event->accept();
            return;
        }
        break;
    case Qt::Key_Backtab:
    case Qt::Key_Up:
        if (m_allowUpDownKeyChainEdit || event->key() == Qt::Key_Backtab) {
            emitRoleEditingFinished(EditPrevious);
            event->accept();
            return;
        }
        break;
    case Qt::Key_Left:
    case Qt::Key_Right: {
        QTextCursor cursor = textCursor();
        if (event->modifiers() == Qt::NoModifier && cursor.hasSelection()) {
            if (event->key() == Qt::Key_Left) {
                cursor.setPosition(cursor.selectionStart());
            } else {
                cursor.setPosition(cursor.selectionEnd());
            }
            cursor.clearSelection();
            setTextCursor(cursor);
            event->accept();
            return;
        }
        break;
    }
    case Qt::Key_Home:
    case Qt::Key_End: {
        if (event->modifiers() == Qt::NoModifier || event->modifiers() == Qt::ShiftModifier) {
            const QTextCursor::MoveOperation op = event->key() == Qt::Key_Home ? QTextCursor::Start : QTextCursor::End;
            const QTextCursor::MoveMode mode = event->modifiers() == Qt::NoModifier ? QTextCursor::MoveAnchor : QTextCursor::KeepAnchor;
            QTextCursor cursor = textCursor();
            cursor.movePosition(op, mode);
            setTextCursor(cursor);
            event->accept();
            return;
        }
        break;
    }
    default:
        break;
    }

    KTextEdit::keyPressEvent(event);
}

void KItemListRoleEditor::autoAdjustSize()
{
    if (m_adjustingSize) {
        return;
    }
    m_adjustingSize = true;

    const qreal frameBorder = 2 * frameWidth();
    // Lay text out in the viewport. The frame is outside that width; including
    // it centers wrapped lines and their caret away from the glyphs.
    const qreal contentWidth = qMax<qreal>(0, size().width() - frameBorder);
    if (document()->textWidth() != contentWidth) {
        document()->setTextWidth(contentWidth);
    }

    const auto originalSize = size();
    auto newSize = originalSize;

    const qreal requiredHeight = document()->size().height();
    const qreal availableHeight = size().height() - frameBorder;
    if (requiredHeight > availableHeight) {
        qreal newHeight = requiredHeight + frameBorder;
        if (parentWidget() && pos().y() + newHeight > parentWidget()->height()) {
            newHeight = parentWidget()->height() - pos().y();
        }
        newSize.setHeight(newHeight);
    }

    if (originalSize != newSize) {
        resize(newSize);
    }
    const qreal adjustedContentWidth = qMax<qreal>(0, newSize.width() - frameBorder);
    if (document()->textWidth() != adjustedContentWidth) {
        document()->setTextWidth(adjustedContentWidth);
    }
    m_adjustingSize = false;
}

void KItemListRoleEditor::emitRoleEditingFinished(EditResultDirection direction)
{
    QVariant ret;
    ret.setValue(EditResult{KIO::encodeFileName(toPlainText()), direction});

    if (!m_blockFinishedSignal) {
        Q_EMIT roleEditingFinished(m_role, ret);
    }
}

#include "moc_kitemlistroleeditor.cpp"
