// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "data/systemdata.h"
#include "preferences/clocksettings.h"
#include "cpu/cpudata.h"
#include "cpu/cpupage.h"
#include "memory/memdata.h"
#include "memory/mempage.h"
#include "network/nethistory.h"
#include "gpu/gpuhistory.h"
#include "processes/procdata.h"

#include <QDeadlineTimer>
#include <QFont>
#include <QFutureWatcher>
#include <QModelIndex>
#include <QWidget>

#include <memory>

class QAction;
class AboutWindowTest;
class QGridLayout;
class QGroupBox;
class QLabel;
class QMenu;
class QShowEvent;
class QSocketNotifier;
class QSizeGrip;
class QTimer;
class QTreeView;
class QStackedWidget;
class QVBoxLayout;

class QAbstractItemModel;
namespace About { struct WindowTasks; namespace Screenshot { struct Source; } }

namespace About
{
class ApplicationMemoryModel;
class ApplicationsMenu;
class ApplicationsView;
class NavigationRail;
class Preferences;
class PrivAction;
class GpuPage;
class GpuHelper;
class NetworkPage;
class ProcessPage;
namespace Mockup { struct GpuPreview; struct NetworkPreview; struct ProcessPreview; }
struct EndTargets;
struct EndTaskSource;

class AboutWindow : public QWidget
{
public:
    struct SteadyStateCounters {
        int machineInfoTransfers = 0;
        int textRefits = 0;
        int memoryReadRequests = 0;
    };

    explicit AboutWindow(SystemPaths paths);
    ~AboutWindow() override;
    void privilegesChanged();

    SteadyStateCounters steadyStateCounters() const { return m_counters; }
    void resetSteadyStateCounters() { m_counters = {}; }

protected:
    void closeEvent(QCloseEvent *event) override;
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    friend class ::AboutWindowTest;
    friend class ApplicationsMenu;
    friend class SettingsMenu;
    friend class ApplicationsView;
    friend struct Mockup::GpuPreview;
    friend struct Mockup::NetworkPreview;
    friend struct Mockup::ProcessPreview;
    enum class Page { Applications, Processes, Cpu, Memory, Network, Gpu };
    using PageInterval = UpdateInterval;
    using CpuInterval = PageInterval;
    enum class SampleKind { Regular, Seed, CoreTemperatures, ProcessKeep, GpuOnly, GpuHistory, NetworkHistory, StopCounters };
    struct SampleTask {
        Page page = Page::Applications;
        std::chrono::milliseconds cadence = MemoryCollector::SampleInterval;
        SampleKind kind = SampleKind::Regular;
        bool background = false; // Only graph readings, behind a paused page or while hidden.
        bool deferDevices = false;
        bool cpuGraph = false, memoryGraph = false; // Decided when the task starts.
        bool due = true;
        qint64 started = 0;
        bool precise = false;
        quint64 clockGeneration = 0;
        ClockPolicy clockPolicy;
        bool resetUsage = false;
        bool resetPower = false;
        bool reopenMemory = false;
        bool resyncNetwork = false;
        bool processEntry = false;
        IntelRequest intel;
        int gpuIndex = 0;
        quint64 gpuVisit = 0;
        bool gpuEntry = false;
        int networkIfindex = 0;
        MemoryCollector::PssMode pssMode = MemoryCollector::PssMode::Scheduled;
        std::stop_token stop;
    };
    struct MemoryHistoryReading {
        CpuSampleTime time;
        std::optional<quint64> total, inUse;
    };
    struct Refresh {
        SampleTask task;
        std::optional<CpuSampleTime> sampleTime; // Only for a completed reading.
        bool seeded = false;
        bool usageRead = false;
        std::optional<MachineInfo> machine; // Populated on the first poll only (#12).
        std::optional<MemorySnapshot> memory;
        std::optional<GpuSnapshot> gpu;
        std::optional<CpuSnapshot> cpu;
        std::optional<MemoryPageSnapshot> memoryPage;
        std::optional<QList<ProcessRow>> processes;
        std::optional<MemoryHistoryReading> memoryGraph;
        std::optional<CpuPoint> graphPoint;
        std::optional<double> pCapacity;
        std::optional<CpuSampleTime> usageSample;
        bool usageInterrupted = false;
        bool preserveAppCpu = false;
    };

    struct ElidedLabel {
        QLabel *label = nullptr;
        QString fullText;
        int lastWidth = -1;
        int fullWidth = -1;
        quint64 fontGen = 0;
        bool dirty = true;
    };

    void createWindowActions();
    void openSettingsMenu();
    void openApplicationMenu(const QModelIndex &row, const QPoint &anchor);
    void dismissApplicationMenu();
    bool applicationMenuTargetSelected() const;
    void selectPage(int row);
    void selectPage(Page page);
    void toggleRail();
    void fitRail();
    void closeOverlay(bool restoreFocus = true);
    void toggleShareMetric();
    void headerClicked(int section);
    void takeScreenshot();
    void saveScreenshot(QImage image, const QString &prefix);
    void updateApplicationActions();
    const AppMemory *selectedApplication() const;
    struct CloseRequest;
    QModelIndexList applicationWindows(const QSet<int> &pids) const;
    void closeSelectedApplication();
    bool createCloseWindowModel();
    void closeWindowsChanged(bool countMayHaveChanged = false);
    void startClosingWindows(CloseRequest *request);
    void advanceClose(CloseRequest *request);
    void cancelClose(const QString &id);
    void cancelAllCloses();
    PrivAction *ensurePrivAction();
    void deferQuitForPrivAction();
    void quit();
    void showNoVerifiedTargets(const QString &title, const QString &name, const EndTargets &targets);
    void endSelectedApplication();
    void confirmEndTask(const QString &name, std::shared_ptr<const EndTargets> targets);
    void refresh();
    void refreshCoreTemperatures();
    void refreshProcessesAfterAction();
    void changeCpuView(bool showCores);
    void restartSampling(bool refreshPss = true);
    void updateSampling(bool pageChanged = false);
    void updateNetworkWatcher(bool visible);
    void captureNetworkCounters(const SampleTask &task);
    void captureNetworkWifi(const SampleTask &task);
    void applyNetwork(const SampleTask &task, const CpuSampleTime &time, bool foreground);
    void setPageInterval(Page page, PageInterval interval);
    void setCpuInterval(PageInterval interval) { setPageInterval(Page::Cpu, interval); }
    void setMemoryInterval(PageInterval interval) { setPageInterval(Page::Memory, interval); }
    PageInterval pageInterval(Page page) const;
    bool visibleForSampling() const;
    void applySettings(const UserSettings &settings);
    UserSettings settings() const { return {m_precise.value_or(false), m_defaultInterval, m_record}; }
    void saveSettings();
    PageInterval intervalChoice(Page page) const;
    void intervalChanged(Page page);
    void updateCountersWanted(bool reset = false);
    void updateClockPreferences();
    bool serveCounterStop();
    void dispatchSample(SampleTask task, bool readCores = false);
    Refresh collect(SampleTask task, bool needMachine, bool readCores, const QString &prettyName);
    void updateCpuPage(CpuSnapshot *sample, bool regular);
    void updateCoreTemperatureSensors(const CpuSnapshot &sample);
    void appendMemoryPoint(const MemoryHistoryReading &reading, std::chrono::milliseconds cadence);
    // metrics: fonts, column widths, minimum width (font, style and DPR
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
    std::shared_ptr<MemoryCollector> m_collector;
    // Accessed by the serialized worker tasks.
    std::unique_ptr<CpuCollector> m_cpuCollector;
    std::unique_ptr<MemoryPageCollector> m_memoryCollector;
    std::unique_ptr<ProcessCollector> m_processCollector;
    ProcessCollector::Sweep m_processSweep = ProcessCollector::Sweep::Full;
    std::optional<CpuSampleTime> m_processSampleTime;
    struct NetworkCapture;
    std::unique_ptr<NetworkCapture> m_networkCapture;
    // The factory hooks are used only by transport fixtures.
    std::function<std::unique_ptr<NetworkCollector>()> m_makeNetworkCollector;
    std::function<std::unique_ptr<NetworkWatcher>()> m_makeNetworkWatcher;
    std::optional<MachineInfo> m_machine;
    bool m_machineUiPending = false;
    bool m_appHardwareApplied = false;
    std::stop_source m_stop;
    QFutureWatcher<Refresh> m_watcher;
    std::unique_ptr<ClockSettings> m_clockSettings;
    std::optional<bool> m_precise; // Empty until the settings are loaded.
    RecordGraphs m_record;
    bool m_saveFailed = false;
    bool m_saving = false;
    bool m_countersWanted = false;
    bool m_stopCountersPending = false;
    bool m_privilegeReset = false;
    quint64 m_clockGeneration = 0;
    CounterAccess m_counterAccess = CounterAccess::Untested;
    ClockStatus m_counterStatus;
    ClockPolicy m_clockPolicy;
    bool m_refreshActive = false;
    bool m_coreReadActive = false;
    bool m_coreReadPending = false;
    bool m_hasCoreTemperatureSensors = false;
    bool m_regularSamplePending = false;
    bool m_refreshPssOnNextSample = true;
    bool m_immediateSamplePending = true;
    bool m_resetPowerOnNextSample = false;
    bool m_resetUsageOnNextSample = false;
    bool m_usageBreakPending = false; // Consumed only by a published point.
    bool m_memoryResumeBreak = false;
    bool m_memoryReopenPending = false;
    bool m_networkPauseBreak = false; // A Network pause survives visits to other pages.
    std::optional<std::chrono::milliseconds> m_samplingCadence;
    bool m_background = false;
    bool m_openForSampling = false; // From showEvent until close or deferred quit.
    bool m_visibilityKnown = false; // From the first expose, hide or minimize.
    bool recording() const { return m_background || m_samplingCadence.has_value(); }
    std::chrono::milliseconds recordingCadence() const
    {
        return m_samplingCadence.value_or(MemoryCollector::SampleInterval);
    }
    PageInterval m_defaultInterval = PageInterval::TwoSeconds;
    PageInterval m_cpuInterval = PageInterval::Inherit;
    PageInterval m_memoryInterval = PageInterval::Inherit;
    PageInterval m_gpuInterval = PageInterval::Inherit;
    PageInterval m_networkInterval = PageInterval::Inherit;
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
    QWidget *m_applicationsPage;
    Page m_page = Page::Applications;
    CpuHistory m_cpuHistory;
    MemoryHistory m_memoryHistory;
    std::optional<CpuSampleTime> m_memorySampleTime;
    std::optional<quint64> m_memoryHistoryTotal;
    MemoryPage *m_memoryPage = nullptr;
    ProcessPage *m_processPage = nullptr;
    bool m_processEntryPending = false;
    bool m_processKeepPending = false;
    void refreshGpu();
    void drainSamples();
    void applyResult(Refresh &result);
    struct Graphs {
        bool cpu, memory, network, gpu;
        bool otherGpus; // Every card except the one the GPU page is reading.
        bool operator==(const Graphs &) const = default;
    };
    // Nothing counts as switched on until the settings are loaded.
    bool switchedOn(bool RecordGraphs::*graph) const { return m_precise && m_record.*graph; }
    // CPU and Memory also record behind their own Paused page.
    bool recordCpu() const
    {
        return recording() && (switchedOn(&RecordGraphs::cpu) || (m_visibleSampling && m_page == Page::Cpu));
    }
    bool recordMemory() const
    {
        return recording() && (switchedOn(&RecordGraphs::memory) || (m_visibleSampling && m_page == Page::Memory));
    }
    bool recordNetwork() const;
    bool recordGpu() const;
    bool recordOtherGpus() const { return recordGpu() && switchedOn(&RecordGraphs::gpu); }
    bool backgroundWanted(bool visible) const;
    void stopIfNothingRecords();
    void noteIntervals();
    bool backgroundGpu(int index) const;
    Graphs graphs() const;
    Graphs m_graphs{};
    // Graphs that stopped since the running task started. Its result can't
    // count for them, even if they are back on when it arrives.
    struct { bool cpu = false, memory = false, network = false; } m_stoppedInTask;
    bool m_visibleSampling = false;
    bool m_firstResult = false;
    bool devicesReady() const { return m_firstResult && m_precise.has_value(); }
    void syncGraphs();
    void queueHistories(const SampleTask *primary = nullptr);
    void startHistories();
    static bool due(qint64 now, std::optional<qint64> last, int interval, bool regular, int cadence);
    bool m_regularHistories = false;
    std::chrono::milliseconds m_historyCadence = MemoryCollector::SampleInterval;
    int m_sampledCard = -1;
    bool m_gpuHistoryActive = false, m_networkHistoryActive = false;
    bool m_gpuHistoryPending = false, m_networkHistoryPending = false;
    std::optional<qint64> m_networkLastStart;
    void chooseIntel(int index, IntelSource source, bool failed = false);
    void applyGpu(const GpuSnapshot &sample, quint64 visit, int cadence, bool foreground, bool point, qint64 start);
    void leaveCard(int index);
    struct GpuSession {
        std::unique_ptr<GpuHelper> helper;
        quint64 visit = 0;
        bool unavailable = false, needsPoint = false;
        std::optional<qint64> lastStart;
    };
    std::vector<GpuSession> m_gpuSessions;
    // One writer at a time. GUI builds a batch, worker fills it, GUI consumes
    // every snapshot before dispatching any more work.
    struct GpuReading {
        int index;
        quint64 visit;
        IntelRequest request;
        std::optional<GpuSnapshot> result;
    };
    std::vector<GpuReading> m_gpuBatch;
    GpuStore m_gpuStore;
    GpuPage *m_gpuPage = nullptr;
    std::unique_ptr<GpuCollector> m_gpuCollector;
    GpuFiles *m_gpuFiles = nullptr;
    bool m_gpuPending = false;
    NetworkStore m_networkStore;
    NetworkPage *m_networkPage = nullptr;
    std::unique_ptr<NetworkWatcher> m_networkWatcher;
    std::unique_ptr<QSocketNotifier> m_networkNotifier;
    std::optional<CpuSampleTime> m_networkSampleTime;
    bool m_networkResyncPending = false;
    quint64 m_networkInventoryVersion = 0;
    std::optional<CpuSampleTime> m_currentUsageSample;
    bool m_currentPointHasSpeed = false;
    std::optional<double> m_pCapacity;
    CpuPage *m_cpuPage = nullptr;
    std::vector<CpuReading> m_cpuReadings; // Latest CPU-page activity, formatted on demand.
    bool m_cpuReadingsRegular = false;
    bool m_cpuReadingsHaveTemperatures = false;
    std::vector<CpuReading> m_coreTemperatures;
    QVBoxLayout *m_pageLayout;
    int m_cpuColumns;
    bool m_correctOpeningWidth = false;
    int m_foldThreshold = 0;
    bool m_manualFold = false;
    QMetaObject::Connection m_overlayFocus;
    SteadyStateCounters m_counters;
    QAction *m_quit = nullptr;
    QAction *m_closeApplication = nullptr;
    QAction *m_endTask = nullptr;
    QMenu *m_settingsMenu = nullptr;
    QMenu *m_applicationMenu = nullptr;
    std::optional<QPersistentModelIndex> m_applicationMenuRow;
    QAction *m_toggleShareMetric = nullptr;
    QAction *m_preferencesAction = nullptr;
    Preferences *m_preferences = nullptr;
    PrivAction *m_privAction = nullptr;
    bool m_quitAfterPrivAction = false;
    QAction *m_screenshotAction = nullptr;
    bool m_screenshotInFlight = false;
    const Screenshot::Source *m_screenshotSource = nullptr; // Private-bus fixtures only.
    std::unique_ptr<QObject> m_screenshotCapture;
    WindowTasks *m_taskPlugin = nullptr;
    QAbstractItemModel *m_tasks = nullptr;
    QHash<QString, CloseRequest *> m_closes;
    QTimer *m_closeSettleTimer = nullptr;
    QDeadlineTimer m_closeSettleCap;
    int m_closeWindowCount = 0;
    std::optional<std::stop_source> m_closeSignals;
    std::function<void()> m_quitForTest;
    bool m_endingTask = false;
    std::shared_ptr<const EndTaskSource> m_endTaskSource; // Fixture tests only.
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
