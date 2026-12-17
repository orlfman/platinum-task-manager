// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QEvent>
#include <QHelpEvent>
#include <QLabel>
#include <QStyle>
#include <QTextDocument>
#include <QToolTip>

namespace About
{
// The part of a label its text covers, plus a little slack, so a tooltip
// shows only over the text and not over the empty width a stretched layout
// column gives the label. Rich text, pixmaps and empty labels keep the
// whole label.
inline QRect labelTextArea(const QLabel *label)
{
    const QString text = label->text();
    const auto format = label->textFormat();
    if (text.isEmpty() || format == Qt::RichText || format == Qt::MarkdownText
        || (format == Qt::AutoText && Qt::mightBeRichText(text)))
        return label->rect();
    auto area = label->contentsRect();
    const int margin = label->margin();
    area.adjust(margin, margin, -margin, -margin);
    // QLabel aligns plain text by the text's own direction, not the
    // layout's: "3.20 GHz" stays left in a right-to-left window, Arabic
    // text goes right in a left-to-right one (QLabelPrivate::textDirection,
    // #347).
    const auto direction = text.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight;
    const auto align = QStyle::visualAlignment(direction, label->alignment());
    if (label->indent() > 0) {
        if (align & Qt::AlignLeft)
            area.setLeft(area.left() + label->indent());
        else if (align & Qt::AlignRight)
            area.setRight(area.right() - label->indent());
    }
    const int flags = int(align) | (label->wordWrap() ? int(Qt::TextWordWrap) : 0);
    constexpr int Slack = 3;
    const auto covered = label->fontMetrics().boundingRect(area, flags, text);
    return covered.adjusted(-Slack, -Slack, Slack, Slack) & label->rect();
}

// The same rule for labels that use the plain toolTip property: installed
// once on the application, it shows a label's tooltip only over its text,
// with that area as the tip's rect so Qt closes it once the pointer leaves
// the text (#348), and closes any open tip elsewhere. It acts on tooltip
// events for labels with a toolTip and passes every other event on after
// one type check. Labels whose tips come from Hover pass labelTextArea()
// to Hover::handle() instead.
class LabelTextTips final : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() != QEvent::ToolTip)
            return false;
        auto *label = qobject_cast<QLabel *>(object);
        if (!label || label->toolTip().isEmpty())
            return false;
        const auto *help = static_cast<const QHelpEvent *>(event);
        const auto area = labelTextArea(label);
        if (area.contains(help->pos()))
            QToolTip::showText(help->globalPos(), label->toolTip(), label, area, label->toolTipDuration());
        else
            QToolTip::hideText();
        return true;
    }
};
}
