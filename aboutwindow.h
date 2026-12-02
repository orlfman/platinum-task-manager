#pragma once

#include "systemdata.h"

#include <QFont>
#include <QFutureWatcher>
#include <QModelIndex>
#include <QWidget>

#include <memory>

class QAction;
class QGridLayout;
class QLabel;
class QMenuBar;
class QShowEvent;
class QTimer;
class QTreeView;

class QAbstractItemModel;
namespace About { struct WindowTasks; }

namespace About
{
class ApplicationMemoryModel;
struct EndTargets;

class AboutWindow : public QWidget
{
public:
    explicit AboutWindow(SystemPaths paths);
    ~AboutWindow() override;

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Refresh {
        MachineInfo machine;
        MemorySnapshot memory;
    };

    void createMenus();
    void toggleMenuBar();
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
    QFont m_bannerBaseFont;
    int m_bannerBaseWidth = -1; // bannerName in m_bannerBaseFont; -1 = recompute
    QMenuBar *m_menuBar = nullptr;
    QList<QAction *> m_menus;
    bool m_menuShown = true;
    QAction *m_closeApplication = nullptr;
    QAction *m_endTask = nullptr;
    WindowTasks *m_taskPlugin = nullptr;
    QAbstractItemModel *m_tasks = nullptr;
    bool m_endingTask = false;
    QTimer *m_timer = nullptr;
    QLabel *m_penguin;
    QGridLayout *m_fields;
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
