// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "diskhistory.h"

#include <QWidget>

#include <array>
#include <map>

class QComboBox;
class QGridLayout;
class QLabel;
class QStackedWidget;

namespace About
{
class DetailLabel;
template <class Series> class LineGraph;

QString diskRateText(double bytesPerSecond, const QLocale &locale);
double diskRateCeiling(double peak);
QString diskPercentText(double percent, const QLocale &locale);
QString diskResponseText(const DiskResponse &response, const QLocale &locale);

class DiskPage final : public QWidget
{
    Q_OBJECT

public:
    explicit DiskPage(DiskStore &store, QWidget *parent = nullptr);

    // Every published list, in order: see DiskScanner.
    void setInventory(const DiskInventory &inventory);
    void select(const DiskId &id);
    void selectAll();
    void applySample(const std::vector<DiskReading> &readings, std::chrono::milliseconds cadence, bool detailsOnly,
                     bool suspended, qint64 end);
    void setDetails(const std::map<DiskId, DiskDetails> &details);
    // Drops what is too old. When the next value will be, if there is one.
    std::optional<qint64> expireDetails(qint64 now);
    // The page was away while the store went on, or is about to be.
    void showStore();
    void withholdSpace(); // Until somebody has checked it again.
    void detachHistory();

Q_SIGNALS:
    void selectionChanged(); // By the user.

protected:
    void changeEvent(QEvent *event) override;

private:
    struct ActiveTime;
    struct Transfer;
    class Overview;
    class VolumeList;
    enum Field { Active, Response, Read, Write, Capacity, Temperature, TotalRead, TotalWritten, System, Count };

    void rebuildSwitcher();
    void showTips();
    void showSelection();
    void showReadings();
    void showDetails();
    void reserveRows();
    void setRow(Field field, const QString &value, const QString &tip = {});
    QString diskTip(const Disk &disk) const;
    void retranslate();
    void updateFonts();

    DiskStore &m_store;
    bool m_attached = true;
    QComboBox *m_switcher;
    QStackedWidget *m_views;
    QLabel *m_empty, *m_title, *m_activeCaption, *m_activeScale, *m_rateCaption, *m_rateScale, *m_span;
    DetailLabel *m_model;
    LineGraph<ActiveTime> *m_active;
    LineGraph<Transfer> *m_transfer;
    std::array<DetailLabel *, Count> m_captions, m_values;
    QGridLayout *m_facts;
    VolumeList *m_volumes;
    Overview *m_overview;
};
}
