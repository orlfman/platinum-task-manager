// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "data/appreader.h"
#include "data/systemdata.h"
#include "preferences/clocksettings.h"
#include "cpu/cpudata.h"
#include "cpu/cpupage.h"
#include "memory/memdata.h"
#include "memory/mempage.h"
#include "disk/diskscanner.h"
#include "network/nethistory.h"
#include "gpu/gpuhistory.h"
#include "processes/actionjobs.h"
#include "processes/procdata.h"
#include "processes/procreader.h"

#include <QDeadlineTimer>
#include <QFile>
#include <QFont>
#include <QFutureWatcher>
#include <QModelIndex>
#include <QPointer>
#include <QWidget>

#include <memory>

class QAction;
class AboutWindowTest;
class QGridLayout;
class QGroupBox;
class QLabel;
class QMenu;
class QMessageBox;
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
class DiskPage;
class GpuPage;
class GpuHelper;
class NetworkPage;
class ProcessPage;
namespace Mockup { struct DiskPreview; struct GpuPreview; struct NetworkPreview; struct ProcessPreview; }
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
    friend struct Mockup::DiskPreview;
    friend struct Mockup::GpuPreview;
    friend struct Mockup::NetworkPreview;
    friend struct Mockup::ProcessPreview;
    enum class Page { Applications, Processes, Cpu, Memory, Disk, Network, Gpu };
    using PageInterval = UpdateInterval;
    using CpuInterval = PageInterval;
    enum class SampleKind { Regular, Seed, CoreTemperatures, ProcessKeep, GpuOnly, GpuHistory, NetworkHistory, DiskHistory, StopCounters };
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
        std::optional<DiskInventory> disks; // Only when the list has changed.
        // A history task that reads the disks, before anything else.
        std::optional<std::chrono::milliseconds> diskCadence;
        std::stop_token diskStop; // Stopping the network leaves the disks alone.
        MemoryCollector::PssMode pssMode = MemoryCollector::PssMode::Scheduled;
        std::stop_token stop;
        std::stop_token pageStop;
    };
    struct MemoryHistoryReading {
        CpuSampleTime time;
        std::optional<quint64> total, inUse;
    };
    struct Refresh {
        SampleTask task;
        std::optional<CpuSampleTime> sampleTime; // Only for a completed reading.
        std::optional<CpuSampleTime> diskTime; // The same for the disks.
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
        AppInfo appInfo; // On Applications and Processes.
        bool processesStalled = false;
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
    void showDesktop();
    void takeScreenshot();
    void saveScreenshot(QImage image, const QString &prefix);
    void updateApplicationActions();
    bool canControlApplication(const QString &id) const;
    const AppMemory *selectedApplication() const;
    struct CloseRequest;
    // Ends the request and says so if app information isn't complete any more.
    bool closeRefused(CloseRequest *request);
    void showAppsUnavailable(const QString &title, SignalGuard::Sent sent = {});
    void showAppInfo(const AppInfo &info);
    void showProcessNotice();
    void showStepLate(const QString &title, SignalGuard::Sent sent);
    // Ends the request if the step takes too long.
    template<class Work, class Done> void closeStep(CloseRequest *request, Work work, Done done);
    QModelIndexList applicationWindows(const QSet<int> &pids) const;
    QModelIndexList unverifiedWindows(const CloseRequest &request) const;
    void closeSelectedApplication();
    void createCloseWindowModel();
    void releaseCloseWindowModel();
    bool ownWindowListed() const;
    void windowListLost(bool pluginFailure = false);
    void closeWindowsChanged();
    void startClosingWindows(CloseRequest *request);
    void checkSteamWindow(CloseRequest *request);
    void advanceClose(CloseRequest *request);
    void preparePicker(CloseRequest *request);
    void showPicker(CloseRequest *request);
    void askSelected(CloseRequest *request, bool dialogs);
    void offerQuit(CloseRequest *request);
    void signalClose(CloseRequest *request);
    void noGameWindows(CloseRequest *request);
    QString gameWarning(const QString &id) const;
    void cancelClose(const QString &id);
    void cancelAllCloses();
    void cancelEndTask();
    PrivAction *ensurePrivAction();
    void deferQuitForPrivAction();
    void quit();
    void showCloseRefused(const QString &name);
    void showNoVerifiedTargets(const QString &title, const QString &name, const EndTargets &targets);
    void endSelectedApplication();
    void endApplication(const QString &id);
    void confirmEndTask(const QString &name, std::shared_ptr<const EndTargets> targets, const QString &id);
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
    void updateDiskWatcher(bool active);
    void updateDiskLooks(bool active);
    void scanDisks();
    void applyDiskLists();
    void lookAtDisks(bool newVisit = false);
    void watchMounts(bool active);
    void applyDiskFindings();
    void expireDiskDetails();
    void captureDisks(const SampleTask &task);
    void applyDisks(const SampleTask &task, const CpuSampleTime &time, bool foreground);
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
    void addProcessNames(Refresh &result, ProcessReader::Sample sample, Limits::Wait wait, bool again);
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
    // Their threads read what can wait for a drive. Actions keep the first one alive.
    const std::shared_ptr<AppReader> m_appReader;
    std::unique_ptr<ProcessReader> m_processReader;
    std::stop_source m_pageStop;
    // Accessed by the serialized worker tasks.
    std::unique_ptr<CpuCollector> m_cpuCollector;
    std::unique_ptr<MemoryPageCollector> m_memoryCollector;
    std::unique_ptr<ProcessNames> m_processNames;
    std::unique_ptr<MemoryReaders> m_memoryReaders;
    ProcessCollector::Sweep m_processSweep = ProcessCollector::Sweep::Full;
    std::optional<CpuSampleTime> m_processSampleTime;
    bool m_processStuck = false; // In the last update of Processes.
    struct NetworkCapture;
    std::unique_ptr<NetworkCapture> m_networkCapture;
    // The factory hooks are used only by transport fixtures.
    std::function<std::unique_ptr<NetworkCollector>()> m_makeNetworkCollector;
    std::function<std::unique_ptr<NetworkWatcher>()> m_makeNetworkWatcher;
    struct DiskCapture;
    std::unique_ptr<DiskCapture> m_diskCapture;
    std::function<std::unique_ptr<DiskScanner>(DiskScanner::Publish)> m_makeDiskScanner;
    std::function<std::unique_ptr<DiskWatcher>()> m_makeDiskWatcher;
    std::optional<MachineInfo> m_machine;
    QFutureWatcher<QString> m_desktopVersion; // Can come before or after the machine.
    std::stop_source m_desktopStop;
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
    quint64 m_appCpuSeries = 0; // Of the CPU figures in the table.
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
    PageInterval m_diskInterval = PageInterval::Inherit;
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
    void applyProcesses(const Refresh &result);
    struct Graphs {
        bool cpu, memory, disk, network, gpu;
        bool diskWatch; // Finding disks, also while there is none to record.
        bool diskPage; // Mounts, space and temperature. Never in the background.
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
    bool recordDisk() const;
    bool watchDisks() const;
    bool showsDisks() const { return devicesReady() && m_samplingCadence && m_page == Page::Disk; }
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
    struct { bool cpu = false, memory = false, disk = false, network = false; } m_stoppedInTask;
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
    bool m_gpuHistoryActive = false, m_networkHistoryActive = false, m_diskHistoryActive = false;
    bool m_gpuHistoryPending = false, m_networkHistoryPending = false, m_diskHistoryPending = false;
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
    // Lists from the scan thread, applied in order.
    struct DiskLists;
    std::shared_ptr<DiskLists> m_diskLists;
    DiskStore m_diskStore;
    DiskPage *m_diskPage = nullptr;
    std::unique_ptr<DiskScanner> m_diskScanner;
    std::unique_ptr<DiskWatcher> m_diskWatcher;
    std::unique_ptr<QSocketNotifier> m_diskNotifier;
    std::optional<CpuSampleTime> m_diskSampleTime;
    std::optional<qint64> m_diskLastStart;
    qint64 m_diskLastScan = 0, m_diskLastLook = 0;
    quint64 m_diskVisit = 0, m_mountChanges = 0, m_diskListChanges = 0;
    std::unique_ptr<QFile> m_mounts;
    // Goes on while the page is closed, so the next visit knows whether
    // anything was mounted meanwhile. Asked only then, it wakes nobody.
    DiskMountWatch m_mountWatch;
    std::unique_ptr<QSocketNotifier> m_mountNotifier;
    QTimer *m_mountTimer = nullptr, *m_diskDetailsTimer = nullptr;
    bool m_disksPending = false; // The worker doesn't have the current list.
    std::stop_source m_diskStop;
    bool m_diskPauseBreak = false;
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
    QFuture<void> m_screenshotSaving;
    QTimer *m_screenshotPatience = nullptr; // Exists while one is being saved.
    QPointer<QMessageBox> m_screenshotNotice; // That it isn't saved yet.
    const Screenshot::Source *m_screenshotSource = nullptr; // Private-bus fixtures only.
    std::unique_ptr<QObject> m_screenshotCapture;
    QString m_taskPluginPathForTest;
    WindowTasks *m_taskPlugin = nullptr;
    QAbstractItemModel *m_tasks = nullptr;
    QHash<QString, CloseRequest *> m_closes;
    quint64 m_closeSerial = 0;
    QTimer *m_closeSettleTimer = nullptr;
    QDeadlineTimer m_closeSettleCap;
    int m_closeWindowCount = 0;
    bool m_ownWindowSeen = false;
    std::optional<std::stop_source> m_closeSignals;
    std::function<void()> m_quitForTest;
    bool m_endingTask = false;
    std::shared_ptr<SignalGuard> m_endGuard;
    QPointer<QObject> m_endStep; // End Task waits for one of these two.
    QPointer<QMessageBox> m_endQuestion;
    ActionJobs m_applicationJobs{2}; // End Task takes over from Close, and Close from an earlier one.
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
    QLabel *m_appsNotice = nullptr;
    AppInfo m_appInfo;
    bool m_processesStalled = false;
    ApplicationMemoryModel *m_model;
};
}
