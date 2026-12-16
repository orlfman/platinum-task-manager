// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpudata.h"

#include <QDialog>
#include <QFutureWatcher>

class QLabel;
class QScrollArea;
class QToolButton;

namespace About
{
class Preferences final : public QDialog
{
public:
    explicit Preferences(QWidget *parent);
    ~Preferences() override;
    void showAccess(const SystemPaths &paths);

protected:
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void displayResult();
    void fitDetails();

    QLabel *m_name, *m_state, *m_warning, *m_details;
    QToolButton *m_toggle;
    QScrollArea *m_scroll;
    QPushButton *m_close;
    QFutureWatcher<RaplAccess> m_read;
    std::stop_source m_stop;
    bool m_pending = false;
};
}
