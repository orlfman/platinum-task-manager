// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractButton>
#include <QLabel>

namespace About
{
class PreferenceSwitch final : public QAbstractButton
{
public:
    explicit PreferenceSwitch(bool system);
    QSize sizeHint() const override;

protected:
    void nextCheckState() override;
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *) override;

private:
    void refresh();
    const bool system;
    int trackHeight;
    QColor on, off, border, knob, outline;
};

class PreferenceCard final : public QWidget
{
public:
    PreferenceCard();
    PreferenceCard(QLabel *icon, const QString &warning);

protected:
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *) override;

private:
    void refresh();
    const bool note;
    QColor background, border;
};

class StatusPill : public QLabel
{
public:
    enum Tone { Plain, Positive, Neutral };
    StatusPill();
    void setStatus(const QString &text, Tone tone = Plain);

protected:
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void refresh();
    Tone current = Plain;
    QColor fill[3], ink[3];
};

// The dialog layouts own the labels. Resolve each distinct icon once
// per theme, palette or scale change, including the hidden error rows.
struct PreferenceIcons {
    PreferenceIcons();
    void refresh(const QWidget &dialog);

    QLabel *cpu, *power, *speed, *info, *counterWarning, *powerWarning, *saveWarning;
};
QLabel *preferenceText(const QString &text);
}
