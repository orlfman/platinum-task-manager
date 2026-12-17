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
    const auto align = QStyle::visualAlignment(label->layoutDirection(), label->alignment());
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
// once on the application, it lets a label's tooltip event through only
// over its text and closes any open tip elsewhere. It acts on tooltip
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
        const auto *label = qobject_cast<const QLabel *>(object);
        if (!label || label->toolTip().isEmpty())
            return false;
        if (labelTextArea(label).contains(static_cast<const QHelpEvent *>(event)->pos()))
            return false;
        QToolTip::hideText();
        return true;
    }
};
}
