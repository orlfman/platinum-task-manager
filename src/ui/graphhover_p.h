// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QApplication>
#include <QHelpEvent>
#include <QLocale>
#include <QToolTip>

#include <cmath>

namespace About
{
class Hover
{
    // Qt displays one tooltip for the process. Claiming it also relinquishes
    // the previous widget's claim if a new tip arrives before Leave.
    inline static Hover *owner = nullptr;
    void release() { if (owner == this) owner = nullptr; }
    QPoint local;
    bool renewing = false;

public:
    ~Hover() { release(); }
    template <class F> bool handle(QWidget *w, QEvent *e, F tip)
    {
        return handle(w, e, tip, [] { return QRect(); });
    }
    // area() returns where a tip can start, such as over a label's text
    // (labelTextArea()), or a null rect for anywhere; it runs only for a
    // tooltip event. A tooltip event elsewhere shows nothing and closes an
    // open tip, and Qt closes a shown tip as soon as the pointer leaves the
    // area (#348). refresh() keeps renewing an open tip even if the text
    // under a still pointer has grown shorter: the area then also covers
    // the pointer.
    template <class F, class A> bool handle(QWidget *w, QEvent *e, F tip, A area)
    {
        switch (e->type()) {
        case QEvent::ToolTip: {
            auto *help = static_cast<QHelpEvent *>(e);
            local = help->pos();
            QRect allowed = area();
            if (renewing && !allowed.isNull())
                allowed |= QRect(local, QSize(1, 1));
            const QString text = allowed.isNull() || allowed.contains(local) ? tip(local) : QString();
            if (text.isEmpty())
                QToolTip::hideText();
            else
                QToolTip::showText(help->globalPos(), text, w, allowed);
            owner = text.isEmpty() ? nullptr : this;
            return true;
        }
        case QEvent::Hide:
        case QEvent::Leave:
        case QEvent::MouseButtonPress:
            release();
            break;
        default:
            break;
        }
        return false;
    }
    bool owns(QWidget *w) const { return owner == this && QToolTip::isVisible() && w->isVisible(); }
    QPoint position() const { return local; }
    void refresh(QWidget *w)
    {
        if (owns(w)) {
            QHelpEvent event(QEvent::ToolTip, local, w->mapToGlobal(local));
            renewing = true;
            QApplication::sendEvent(w, &event);
            renewing = false;
        } else
            release();
    }
};
template <class Point, class At, class Valid>
const Point *nearestHistoryPoint(qsizetype count, At point, Valid valid, qint64 end, qint64 t, qint64 spanMs)
{
    qsizetype lo = 0, hi = count;
    while (lo < hi) {
        const auto mid = lo + (hi - lo) / 2;
        if (point(mid).timeMs < t)
            lo = mid + 1;
        else
            hi = mid;
    }
    const Point *left = lo > 0 && point(lo - 1).timeMs > end - spanMs ? &point(lo - 1) : nullptr;
    const Point *right = lo < count && point(lo).timeMs > end - spanMs
        && point(lo).timeMs <= end ? &point(lo) : nullptr;
    if (left && right && valid(*left) && valid(*right) && !right->breakBefore)
        return t - left->timeMs < right->timeMs - t ? left : right;
    if (left && right) {
        // A missing point or break ends the nearest-point region on each side.
        const auto leftDistance = t - left->timeMs;
        const auto rightDistance = right->timeMs - t;
        if (leftDistance >= rightDistance)
            left = nullptr;
        if (rightDistance >= leftDistance)
            right = nullptr;
    }
    const auto snaps = [t, &valid](const Point *pt) {
        return pt && valid(*pt) && 5 * std::abs(pt->timeMs - t) <= 3 * pt->cadenceMs;
    };
    const Point *nearest = snaps(left) ? left : nullptr;
    if (snaps(right) && (!nearest || right->timeMs - t <= t - nearest->timeMs))
        nearest = right;
    return nearest;
}

template <class Point>
QString historyPointAge(qint64 end, const Point &point, const QLocale &locale)
{
    const double seconds = (end - point.timeMs) / 1000.;
    return point.cadenceMs < 1000 ? locale.toString(seconds, 'f', 1) : locale.toString(qRound64(seconds));
}
}
