// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QEvent>
#include <QLabel>
#include <QResizeEvent>

namespace About
{
// A tooltip that never reads its text as HTML.
inline QString plainTooltip(const QString &text)
{
    if (text.isEmpty())
        return {};
    return QStringLiteral("<qt>") + text.toHtmlEscaped().replace(u'\n', QStringLiteral("<br>")) + QStringLiteral("</qt>");
}

// One line that shortens with an ellipsis and has the full text, or a tip of
// its own, as tooltip.
class DetailLabel final : public QLabel
{
public:
    explicit DetailLabel(Qt::Alignment align = Qt::AlignLeading | Qt::AlignVCenter)
    {
        setAlignment(align);
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    void sync(const QString &value, const QString &tip = {})
    {
        if (m_full == value && m_tip == tip)
            return;
        if (m_full != value) {
            m_full = value;
            m_fullWidth = -1;
        }
        m_tip = tip;
        setAccessibleName(value);
        fit();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        fit();
    }

    void changeEvent(QEvent *event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
            m_fullWidth = -1;
            fit();
        }
    }

private:
    void fit()
    {
        const QFontMetrics metrics(font());
        if (m_fullWidth < 0)
            m_fullWidth = metrics.horizontalAdvance(m_full);
        const int width = contentsRect().width();
        const auto visible = width < m_fullWidth ? metrics.elidedText(m_full, Qt::ElideRight, width) : m_full;
        if (text() != visible)
            setText(visible);
        const auto tooltip = !m_tip.isEmpty() ? m_tip : visible == m_full ? QString() : m_full;
        if (m_tooltip != tooltip) {
            m_tooltip = tooltip;
            setToolTip(plainTooltip(tooltip));
        }
    }

    QString m_full, m_tip, m_tooltip;
    int m_fullWidth = -1;
};
}
