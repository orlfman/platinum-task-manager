// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QtTypes>

#include <array>

namespace About
{
template <class Point>
class HistoryRing
{
public:
    static constexpr int Capacity = 241;
    static constexpr qint64 SpanMs = 120000;

    int size() const { return m_size; }
    bool isEmpty() const { return m_size == 0; }
    const Point &operator[](int index) const { return m_points[(m_first + index) % Capacity]; }
    const Point &last() const { return (*this)[m_size - 1]; }
    void append(Point point)
    {
        while (m_size > 0 && (m_size == Capacity || (*this)[0].timeMs <= point.timeMs - SpanMs)) {
            m_first = (m_first + 1) % Capacity;
            --m_size;
        }
        m_points[(m_first + m_size) % Capacity] = point;
        ++m_size;
    }
    void removeLast()
    {
        Q_ASSERT(m_size > 0);
        --m_size;
    }

private:
    std::array<Point, Capacity> m_points{};
    int m_first = 0;
    int m_size = 0;
};
}
