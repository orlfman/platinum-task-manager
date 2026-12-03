#pragma once

#include "systemdata.h"

#include <QFont>
#include <QFutureWatcher>
#include <QModelIndex>
#include <QWidget>

#include <memory>

class QAction;
class QGridLayout;
class QGroupBox;
class QLabel;
class QMenuBar;
class QShowEvent;
class QSizeGrip;
class QTimer;
class QTreeView;
class QStackedWidget;
class QVBoxLayout;

class QAbstractItemModel;
namespace About { struct WindowTasks; }

namespace About
{
class ApplicationMemoryModel;
class NavigationRail;
struct EndTargets;

class AboutWindow : public QWidget
{
public:
    struct SteadyStateCounters {
        int machineInfoTransfers = 0;
        int textRefits = 0;
    };

    explicit AboutWindow(SystemPaths paths);
    ~AboutWindow() override;

    SteadyStateCounters steadyStateCounters() const { return m_counters; }
    void resetSteadyStateCounters() { m_counters = {}; }

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Refresh {
        std::optional<MachineInfo> machine; // Populated on the first poll only (#12).
        MemorySnapshot memory;
    };

    struct ElidedLabel {
        QLabel *label = nullptr;
        QString fullText;
        int lastWidth = -1;
        int fullWidth = -1;
        quint64 fontGen = 0;
        bool dirty = true;
    };

    void createMenus();
    void toggleMenuBar();
    void selectPage(int row);
    void toggleRail();
    void fitRail();
    void closeOverlay(bool restoreFocus = true);
    void toggleShareMetric();
    void headerClicked(int section);
    void takeScreenshot();
    void updateApplicationActions();
    const AppMemory *selectedApplication() const;
    QModelIndexList applicationWindows(const AppMemory &app) const;
    void closeSelectedApplication();
    void endSelectedApplication();
    void confirmEndTask(const QString &name, std::shared_ptr<const EndTargets> targets);
    void refresh();
    void updateSampling();
    // metrics: fonts, column widths, minimum width (font, style, DPR, menu
    // changes). Without it only the width-dependent text fitting reruns.
    void scheduleLayout(bool metrics = true);
    void fitColumns(bool viewportResized = false);
    void updateLayout();
    void updateMetrics();
    void fitText();
    void fitElidedLabel(ElidedLabel &entry);
    void populateHardware();
    void setElidedText(QLabel *label, const QString &text);
    void registerElidedLabel(QLabel *label, const QString &initialText = {});
    int targetHeightForFourRows() const;
    void updateDisplay();

    const SystemPaths m_paths;
    MemoryCollector m_collector;
    std::optional<MachineInfo> m_machine;
    std::stop_source m_stop;
    QFutureWatcher<Refresh> m_watcher;
    bool m_refreshActive = false;
    bool m_refreshPssOnNextSample = true;
    bool m_layoutPending = false;
    bool m_metricsDirty = true;
    quint64 m_fontGeneration = 1;
    QFont m_bannerBaseFont;
    int m_bannerBaseWidth = -1; // bannerName in m_bannerBaseFont; -1 = recompute
    int m_bannerLastWidth = -1;
    quint64 m_bannerFontGen = 0;
    bool m_bannerDirty = true;
    QSize m_openingSize;
    NavigationRail *m_rail;
    QWidget *m_overlay;
    QStackedWidget *m_pages;
    QVBoxLayout *m_pageLayout;
    int m_cpuColumns;
    bool m_correctOpeningWidth = false;
    int m_foldThreshold = 0;
    bool m_manualFold = false;
    QMetaObject::Connection m_overlayFocus;
    SteadyStateCounters m_counters;
    QMenuBar *m_menuBar = nullptr;
    QList<QAction *> m_menus;
    bool m_menuShown = true;
    QAction *m_closeApplication = nullptr;
    QAction *m_endTask = nullptr;
    QAction *m_toggleShareMetric = nullptr;
    WindowTasks *m_taskPlugin = nullptr;
    QAbstractItemModel *m_tasks = nullptr;
    bool m_endingTask = false;
    QTimer *m_timer = nullptr;
    QLabel *m_penguin;
    QGroupBox *m_systemInfo;
    QGridLayout *m_fields;
    QSizeGrip *m_sizeGrip;
    QLabel *m_cpuCaption;
    QLabel *m_cpuValue;
    QLabel *m_cpuCounts;
    QLabel *m_cpuFavored;
    QList<QLabel *> m_gpuCaptions;
    QList<QLabel *> m_gpuValues;
    QList<QLabel *> m_memoryCaptions;
    QList<QLabel *> m_boldLabels;
    QList<ElidedLabel> m_elidedLabels;
    int m_memoryRow = 3;
    QString m_systemText;
    QString m_swapText;
    QLabel *m_banner;
    QLabel *m_system;
    QLabel *m_total;
    QLabel *m_available;
    QLabel *m_swap;
    QTreeView *m_apps;
    ApplicationMemoryModel *m_model;
};
}
