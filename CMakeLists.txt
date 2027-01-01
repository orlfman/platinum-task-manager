# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.22)
project(PlatinumTaskManager LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Concurrent DBus Widgets)
find_package(KF6ColorScheme REQUIRED)
find_package(KF6Config REQUIRED)
find_package(KF6CoreAddons REQUIRED)
find_package(KF6IconThemes REQUIRED)
find_package(KF6WindowSystem REQUIRED)
find_package(LibTaskManager REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
pkg_check_modules(UDEV QUIET IMPORTED_TARGET libudev)

include(GNUInstallDirs)
set(PTM_ID io.github.orlfman.PlatinumTaskManager)
set(PTM_PLUGIN_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/platinum-task-manager")

add_library(ptm-rapl STATIC src/cpu/raplselect.cpp)
add_library(ptm-priv STATIC src/helper/privprotocol.cpp src/helper/privhelper.cpp)
target_include_directories(ptm-priv PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(ptm-priv PUBLIC ptm-rapl)
add_executable(platinum-task-manager-helper src/helper/helpermain.cpp)
target_link_libraries(platinum-task-manager-helper PRIVATE ptm-priv)
set_target_properties(ptm-rapl ptm-priv platinum-task-manager-helper PROPERTIES AUTOMOC OFF)
set_target_properties(platinum-task-manager-helper PROPERTIES SKIP_BUILD_RPATH TRUE INSTALL_RPATH ""
    INSTALL_RPATH_USE_LINK_PATH FALSE)
set(PTM_HELPER_PATH "${CMAKE_INSTALL_FULL_LIBEXECDIR}/platinum-task-manager-helper")

add_library(about-system-data STATIC
    src/data/systemdata.cpp
    src/data/commandapps.cpp
    src/data/programwatch.cpp
    src/data/evidence.cpp
    src/data/detached.cpp
    src/data/stallreader.cpp
    src/data/appreader.cpp
    src/cpu/cpudata.cpp
    src/cpu/clockcounters.cpp
    src/gpu/gpudata.cpp
    src/gpu/gpuhistory.cpp
    src/gpu/gpuclients.cpp
    src/memory/memdata.cpp
    src/network/netdata.cpp
    src/network/nethistory.cpp
    src/disk/diskdata.cpp
    src/disk/diskhistory.cpp
    src/disk/diskmounts.cpp
    src/disk/diskpools.cpp
    src/disk/diskscanner.cpp
    src/processes/loginsessions.cpp
    src/processes/procdata.cpp
    src/processes/procreader.cpp)
target_include_directories(about-system-data PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(PTM_KDE_LIBEXECDIR "" CACHE PATH "Absolute directory containing KDE GPU helpers")
target_sources(about-system-data PRIVATE src/gpu/gpuhelper.cpp)
target_compile_definitions(about-system-data PRIVATE
    PTM_KDE_LIBEXECDIR="${PTM_KDE_LIBEXECDIR}"
    PTM_LIBRARY_ARCH="${CMAKE_LIBRARY_ARCHITECTURE}")
target_link_libraries(about-system-data PUBLIC Qt6::Core PRIVATE ptm-rapl ptm-priv KF6::ConfigCore KF6::CoreAddons PkgConfig::SYSTEMD)
if(TARGET PkgConfig::UDEV)
    target_link_libraries(about-system-data PRIVATE PkgConfig::UDEV)
    target_compile_definitions(about-system-data PRIVATE PTM_HAVE_LIBUDEV)
endif()

find_package(Qt6 REQUIRED COMPONENTS WaylandClient)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
set(toplevel_xml "${CMAKE_CURRENT_SOURCE_DIR}/src/processes/wlr-foreign-toplevel-management-unstable-v1.xml")
add_custom_command(OUTPUT toplevel-client.h toplevel.c
    COMMAND "${WAYLAND_SCANNER}" client-header "${toplevel_xml}" toplevel-client.h
    COMMAND "${WAYLAND_SCANNER}" private-code "${toplevel_xml}" toplevel.c
    DEPENDS "${toplevel_xml}" VERBATIM)
add_library(platinum-task-manager-tasks MODULE src/processes/windowtasks.cpp toplevel-client.h toplevel.c)
target_include_directories(platinum-task-manager-tasks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(platinum-task-manager-tasks PRIVATE PW::LibTaskManager Qt6::WaylandClient)

# The Qt Wayland raster window uses this connection for the post-repaint fence.
find_path(PTM_WAYLAND_INCLUDE_DIR wayland-client.h REQUIRED)
find_library(PTM_WAYLAND_CLIENT wayland-client REQUIRED)
target_include_directories(platinum-task-manager-tasks PRIVATE "${PTM_WAYLAND_INCLUDE_DIR}")
target_link_libraries(platinum-task-manager-tasks PRIVATE "${PTM_WAYLAND_CLIENT}")
add_library(ptm-screenshot STATIC src/app/screenshot.cpp)
target_include_directories(ptm-screenshot PRIVATE "${PTM_WAYLAND_INCLUDE_DIR}")
target_link_libraries(ptm-screenshot PUBLIC Qt6::DBus PRIVATE Qt6::Concurrent Qt6::Widgets "${PTM_WAYLAND_CLIENT}")

set(ptm_window_sources
    src/app/aboutwindow.cpp
    src/app/foreignclose.cpp
    src/ui/iconfiles.cpp
    src/preferences/clocksettings.cpp
    src/preferences/preferences.cpp
    src/preferences/prefwidgets.cpp
    src/preferences/privlauncher.cpp
    src/preferences/privaction.cpp
    src/cpu/cpupage.cpp
    src/memory/mempage.cpp
    src/disk/diskpage.cpp
    src/network/netpage.cpp
    src/gpu/gpupage.cpp
    src/processes/procpage.cpp
    src/processes/actionjobs.cpp
    src/processes/appcontrol.cpp)
add_executable(platinum-task-manager src/app/main.cpp src/preferences/privlauncher_prod.cpp ${ptm_window_sources})
target_link_libraries(platinum-task-manager PRIVATE about-system-data ptm-screenshot
    Qt6::Concurrent Qt6::DBus Qt6::Widgets KF6::IconThemes KF6::ColorScheme KF6::WindowSystem)
add_dependencies(platinum-task-manager platinum-task-manager-tasks)
qt_add_resources(platinum-task-manager tux PREFIX "/" FILES tux/sit3-shine.7.gif)

# The installed executable finds the plugin relative to itself, so the install
# can be moved as a whole (prefix ~/.local, /usr, a DESTDIR staging folder).
file(RELATIVE_PATH ptm_plugin_reldir "${CMAKE_INSTALL_FULL_BINDIR}"
    "${CMAKE_INSTALL_FULL_LIBDIR}/platinum-task-manager")
target_compile_definitions(platinum-task-manager PRIVATE PTM_PLUGIN_RELDIR="${ptm_plugin_reldir}")

# Launcher: Exec is the installed executable, quoted per the Desktop Entry
# spec when the path needs it.
set(ptm_exec "${CMAKE_INSTALL_FULL_BINDIR}/platinum-task-manager")
if(ptm_exec MATCHES "[^A-Za-z0-9/._+-]")
    string(REPLACE "\\" "\\\\" ptm_exec "${ptm_exec}")
    string(REPLACE "\"" "\\\"" ptm_exec "${ptm_exec}")
    string(REPLACE "`" "\\`" ptm_exec "${ptm_exec}")
    string(REPLACE "$" "\\$" ptm_exec "${ptm_exec}")
    set(ptm_exec "\"${ptm_exec}\"")
    string(REPLACE "\\" "\\\\" ptm_exec "${ptm_exec}")
endif()
string(REPLACE "%" "%%" ptm_exec "${ptm_exec}")
set(EXEC "${ptm_exec}")
configure_file(${PTM_ID}.desktop.in "${CMAKE_CURRENT_BINARY_DIR}/${PTM_ID}.desktop" @ONLY)

# The launcher and GUI both embed paths fixed at configure time.
string(CONFIGURE [=[
    if(NOT CMAKE_INSTALL_PREFIX STREQUAL [==[@CMAKE_INSTALL_PREFIX@]==])
        message(FATAL_ERROR "Install prefix differs from configured prefix. Reconfigure this build first.")
    endif()
]=] ptm_check_prefix @ONLY)
install(CODE "${ptm_check_prefix}" ALL_COMPONENTS)
install(TARGETS platinum-task-manager-helper RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}"
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
install(TARGETS platinum-task-manager RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(TARGETS platinum-task-manager-tasks LIBRARY DESTINATION "${PTM_PLUGIN_INSTALL_DIR}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${PTM_ID}.desktop"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")

set(ptm_plugin "${CMAKE_INSTALL_FULL_LIBDIR}/platinum-task-manager/${CMAKE_SHARED_MODULE_PREFIX}platinum-task-manager-tasks${CMAKE_SHARED_MODULE_SUFFIX}")
set(ptm_launcher "${CMAKE_INSTALL_FULL_DATADIR}/applications/${PTM_ID}.desktop")
configure_file(cmake/uninstall.cmake.in cmake/uninstall.cmake @ONLY)
add_custom_target(uninstall
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_BINARY_DIR}/cmake/uninstall.cmake"
    COMMENT "Removing installed Platinum Task Manager files"
    VERBATIM)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(privhelper-test tests/privhelper-test.cpp)
    set_target_properties(privhelper-test PROPERTIES AUTOMOC OFF)
    target_link_libraries(privhelper-test PRIVATE ptm-priv)
    add_test(NAME privhelper COMMAND privhelper-test)
    set_tests_properties(privhelper PROPERTIES TIMEOUT 60)
    add_test(NAME helper-install COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/helper-install-test.sh"
        "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_INSTALL_PREFIX}"
        "${CMAKE_INSTALL_FULL_BINDIR}/platinum-task-manager" "${ptm_plugin}" "${ptm_launcher}" "${PTM_HELPER_PATH}" "$<CONFIG>")
    set_tests_properties(helper-install PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
    add_executable(fake-gpu-helper tests/fake-gpu-helper.cpp)
    add_executable(fake-pkexec tests/fake-pkexec.cpp)
    set_target_properties(fake-pkexec PROPERTIES AUTOMOC OFF)
    target_link_libraries(fake-pkexec PRIVATE ptm-priv)
    add_executable(gpu-helper-test tests/gpuhelper-test.cpp)
    target_link_libraries(gpu-helper-test PRIVATE about-system-data Qt6::Test)
    add_dependencies(gpu-helper-test fake-gpu-helper)
    add_test(NAME gpu-helper COMMAND gpu-helper-test)
    add_executable(about-system-data-test tests/systemdata-test.cpp src/processes/appcontrol.cpp)
    target_link_libraries(about-system-data-test PRIVATE about-system-data KF6::ConfigCore Qt6::Test)
    target_link_options(about-system-data-test PRIVATE
        "LINKER:--wrap=readlink,--wrap=inotify_init1,--wrap=inotify_add_watch,--wrap=syscall,--wrap=_ZN5About11CommandApps3addERK7QStringS3_b"
        "LINKER:--wrap=stat,--wrap=lstat,--wrap=open,--wrap=openat,--wrap=opendir,--wrap=readdir,--wrap=realpath"
        "LINKER:--wrap=access,--wrap=read,--wrap=fstat,--wrap=faccessat,--wrap=readlinkat,--wrap=_ZNSt6chrono3_V212steady_clock3nowEv"
        "LINKER:--wrap=_ZN12KDesktopFileC1ERK7QString,--wrap=_ZN11QFileDevice5flushEv")
    add_test(NAME about-system-data COMMAND about-system-data-test)

    add_executable(memory-data-test tests/memdata-test.cpp)
    target_include_directories(memory-data-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(memory-data-test PRIVATE about-system-data Qt6::Test)
    target_link_options(memory-data-test PRIVATE "LINKER:--wrap=open")
    add_test(NAME memory-data COMMAND memory-data-test)

    add_executable(stall-reader-test tests/stallreader-test.cpp)
    target_link_libraries(stall-reader-test PRIVATE about-system-data Qt6::Test)
    add_test(NAME stall-reader COMMAND stall-reader-test)

    add_executable(process-data-test tests/procdata-test.cpp)
    target_link_libraries(process-data-test PRIVATE about-system-data Qt6::Test)
    target_link_options(process-data-test PRIVATE "LINKER:--wrap=openat,--wrap=fstatat,--wrap=fstat,--wrap=close,--wrap=read,--wrap=readlinkat,--wrap=readlink")
    add_test(NAME process-data COMMAND process-data-test)

    add_executable(login-sessions-test tests/loginsessions-test.cpp src/processes/appcontrol.cpp)
    target_link_libraries(login-sessions-test PRIVATE about-system-data Qt6::Test)
    target_link_options(login-sessions-test PRIVATE
        "LINKER:--wrap=sd_uid_get_sessions,--wrap=sd_session_get_uid,--wrap=sd_session_get_type")
    add_test(NAME login-sessions COMMAND login-sessions-test)

    add_executable(network-data-test tests/netdata-test.cpp)
    target_link_libraries(network-data-test PRIVATE about-system-data Qt6::Test)
    add_test(NAME network-data COMMAND network-data-test)

    add_executable(disk-data-test tests/diskdata-test.cpp)
    target_link_libraries(disk-data-test PRIVATE about-system-data Qt6::Test)
    # Lets the tests return ENODEV like the open file of an unplugged disk.
    target_link_options(disk-data-test PRIVATE -Wl,--wrap=pread,--wrap=pread64,--wrap=read,--wrap=openat,--wrap=fstatvfs,--wrap=clock_gettime)
    add_test(NAME disk-data COMMAND disk-data-test)

    add_executable(gpu-data-test tests/gpudata-test.cpp)
    target_link_libraries(gpu-data-test PRIVATE about-system-data Qt6::Test)
    add_test(NAME gpu-data COMMAND gpu-data-test)

    add_executable(cpu-data-test tests/cpudata-test.cpp)
    target_link_libraries(cpu-data-test PRIVATE about-system-data Qt6::Test)
    # Lets the tests return the errors sysfs gives for a removed zone and replace
    # zones during a check. Builds with _FILE_OFFSET_BITS=64 call the 64 names.
    target_link_options(cpu-data-test PRIVATE -Wl,--wrap=pread,--wrap=pread64,--wrap=fstatat,--wrap=fstatat64)
    add_test(NAME cpu-data COMMAND cpu-data-test)

    add_executable(privaction-quit-probe tests/privaction-quit-probe.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    add_dependencies(privaction-quit-probe fake-pkexec)
    target_link_libraries(privaction-quit-probe PRIVATE about-system-data ptm-screenshot ptm-priv Qt6::Widgets Qt6::Concurrent KF6::IconThemes KF6::ColorScheme)
    qt_add_resources(privaction-quit-probe tux PREFIX "/" FILES tux/sit3-shine.7.gif)

    add_executable(about-window-test tests/aboutwindow-test.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    add_dependencies(about-window-test fake-gpu-helper fake-pkexec privaction-quit-probe)
    target_link_libraries(about-window-test PRIVATE about-system-data ptm-screenshot Qt6::Test Qt6::Widgets Qt6::Concurrent KF6::IconThemes KF6::ColorScheme)
    target_link_options(about-window-test PRIVATE "LINKER:--wrap=pread,--wrap=openat,--wrap=read,--wrap=opendir,--wrap=readlink,--wrap=readlinkat,--wrap=stat")
    add_dependencies(about-window-test platinum-task-manager-tasks)
    qt_add_resources(about-window-test tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    set(ptm_gui_session /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/private-gui-session.sh")
    add_test(NAME about-window COMMAND ${ptm_gui_session} $<TARGET_FILE:about-window-test> -platform offscreen)
    add_test(NAME about-window-cpu-150 COMMAND ${ptm_gui_session} $<TARGET_FILE:about-window-test>
        -platform "offscreen:configfile=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/screen-150.json"
        iconOnDeadDrive hiddenActions recordSwitches recordOwnPage recordHiddenSwitches recordPausedPages recordResetNotKept recordInFlight recordSwitchedTwice recordMemoryReturn recordWithoutCard recordFastRestore recordIntervalInFlight recordLateSettings recordGpuCards restoreIntel restoreNetwork intervalSettings recordSettings intervalDefaultMenu preciseSettings preciseCounters preciseLifecycle preciseAvailability cpuSplitAcrossSeeds cpuPowerErrorFits cpuPrivilegesChanged preferences preferencesMinimumHeight preferencesLayout preferencesHiddenFontChange preferencesOneSize preferencesSpareHeight preferencesIcons preferencesLateIcons preferencesTextHeights preferencesRecord preferencesRecordSaves preferencesWideState preferencesSwitchStates preferencesSwitchActions)
    set_tests_properties(about-window-cpu-150 PROPERTIES ENVIRONMENT_MODIFICATION "QT_SCALE_FACTOR=set:1.5")
    # Shorter than either Preferences tab, so the window is held to the screen.
    add_test(NAME about-window-small-screen COMMAND ${ptm_gui_session} $<TARGET_FILE:about-window-test>
        -platform "offscreen:configfile=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/screen-small.json"
        preferencesRecord preferencesMinimumHeight preferencesHiddenFontChange preferencesSpareHeight preferencesIcons preferencesLateIcons)
    add_executable(memory-page-test tests/mempage-test.cpp src/memory/mempage.cpp)
    target_include_directories(memory-page-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(memory-page-test PRIVATE about-system-data Qt6::Test Qt6::Widgets)
    add_test(NAME memory-page COMMAND ${ptm_gui_session} $<TARGET_FILE:memory-page-test> -platform offscreen)

    add_executable(process-page-test tests/procpage-test.cpp src/ui/iconfiles.cpp src/processes/procpage.cpp src/processes/actionjobs.cpp src/processes/appcontrol.cpp)
    target_link_libraries(process-page-test PRIVATE about-system-data Qt6::Test Qt6::Widgets Qt6::Concurrent)
    target_link_options(process-page-test PRIVATE "LINKER:--wrap=readlinkat,--wrap=fstat,--wrap=read")
    add_test(NAME process-page COMMAND ${ptm_gui_session} $<TARGET_FILE:process-page-test> -platform offscreen)
    add_test(NAME process-page-150 COMMAND ${ptm_gui_session} $<TARGET_FILE:process-page-test> -platform offscreen)
    set_tests_properties(process-page-150 PROPERTIES ENVIRONMENT_MODIFICATION "QT_SCALE_FACTOR=set:1.5")
    # Icon files for the scale of another, larger screen.
    add_test(NAME process-page-icons-400 COMMAND ${ptm_gui_session} $<TARGET_FILE:process-page-test> -platform offscreen
        iconForScale iconForScaleDetails iconSizes iconFiles)
    set_tests_properties(process-page-icons-400 PROPERTIES ENVIRONMENT_MODIFICATION "QT_SCALE_FACTOR=set:4")

    add_executable(network-page-test tests/netpage-test.cpp src/network/netpage.cpp)
    target_include_directories(network-page-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(network-page-test PRIVATE about-system-data Qt6::Test Qt6::Widgets)
    add_test(NAME network-page COMMAND ${ptm_gui_session} $<TARGET_FILE:network-page-test> -platform offscreen)
    add_test(NAME network-page-150 COMMAND ${ptm_gui_session} $<TARGET_FILE:network-page-test> -platform offscreen)
    set_tests_properties(network-page-150 PROPERTIES ENVIRONMENT_MODIFICATION "QT_SCALE_FACTOR=set:1.5")

    add_executable(disk-page-test tests/diskpage-test.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_include_directories(disk-page-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(disk-page-test PRIVATE about-system-data ptm-screenshot Qt6::Test Qt6::Widgets Qt6::Concurrent KF6::IconThemes KF6::ColorScheme)
    qt_add_resources(disk-page-test tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_test(NAME disk-page COMMAND ${ptm_gui_session} $<TARGET_FILE:disk-page-test> -platform offscreen)
    add_test(NAME disk-page-150 COMMAND ${ptm_gui_session} $<TARGET_FILE:disk-page-test> -platform offscreen)
    set_tests_properties(disk-page-150 PROPERTIES ENVIRONMENT_MODIFICATION "QT_SCALE_FACTOR=set:1.5")

    add_executable(gpu-page-test tests/gpupage-test.cpp src/gpu/gpupage.cpp)
    target_include_directories(gpu-page-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(gpu-page-test PRIVATE about-system-data Qt6::Test Qt6::Widgets Qt6::Concurrent KF6::ColorScheme)
    add_test(NAME gpu-page COMMAND ${ptm_gui_session} $<TARGET_FILE:gpu-page-test> -platform offscreen)
    add_test(NAME gpu-page-150 COMMAND ${ptm_gui_session} $<TARGET_FILE:gpu-page-test> -platform offscreen)
    set_tests_properties(gpu-page-150 PROPERTIES ENVIRONMENT_MODIFICATION "QT_SCALE_FACTOR=set:1.5")

    add_executable(cpu-page-test tests/cpupage-test.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_include_directories(cpu-page-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(cpu-page-test PRIVATE about-system-data ptm-screenshot Qt6::Test Qt6::Widgets Qt6::Concurrent KF6::IconThemes KF6::ColorScheme)
    qt_add_resources(cpu-page-test tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_test(NAME cpu-page COMMAND ${ptm_gui_session} $<TARGET_FILE:cpu-page-test> -platform offscreen)
    add_test(NAME cpu-page-150 COMMAND ${ptm_gui_session} $<TARGET_FILE:cpu-page-test> -platform offscreen)
    set_tests_properties(cpu-page-150 PROPERTIES ENVIRONMENT_MODIFICATION "QT_SCALE_FACTOR=set:1.5")
    # How main() ends, tried with the real program.
    add_library(closing-preload MODULE tests/closing-preload.cpp)
    target_link_libraries(closing-preload PRIVATE Qt6::Widgets)
    add_test(NAME closing COMMAND ${ptm_gui_session} /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/closing-test.sh"
        $<TARGET_FILE:platinum-task-manager> $<TARGET_FILE:closing-preload>)
    set_tests_properties(closing PROPERTIES TIMEOUT 120)
    add_test(NAME preview-plasma COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/preview-plasma-test.sh"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/preview-plasma.sh")
    set_tests_properties(preview-plasma PROPERTIES TIMEOUT 10)
    # Leak checking stays on in sanitizer builds; see tests/lsan.supp.
    set_tests_properties(about-system-data stall-reader memory-data network-data disk-data process-data login-sessions cpu-data gpu-data about-window about-window-cpu-150 about-window-small-screen memory-page process-page process-page-150 process-page-icons-400 network-page network-page-150 disk-page disk-page-150 gpu-page gpu-page-150 cpu-page cpu-page-150 closing PROPERTIES
        ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/lsan.supp:print_suppressions=1")
endif()

option(PTM_BENCHMARKS "Build benchmarks in tools/" OFF)
if(PTM_BENCHMARKS)
    add_executable(ptm-process-sample-bench tools/process-sample-bench.cpp)
    target_include_directories(ptm-process-sample-bench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(ptm-process-sample-bench PRIVATE about-system-data)
    target_link_options(ptm-process-sample-bench PRIVATE "LINKER:--wrap=openat,--wrap=read,--wrap=close,--wrap=readdir,--wrap=readlinkat,--wrap=readlink")
    add_executable(ptm-network-sample-bench tools/network-sample-bench.cpp)
    target_link_libraries(ptm-network-sample-bench PRIVATE about-system-data)
    add_executable(ptm-disk-sample-bench tools/disk-sample-bench.cpp)
    target_link_libraries(ptm-disk-sample-bench PRIVATE about-system-data)
    add_executable(ptm-memory-sample-bench tools/memory-sample-bench.cpp)
    target_link_libraries(ptm-memory-sample-bench PRIVATE about-system-data)
    add_executable(ptm-gpu-sample-bench tools/gpu-sample-bench.cpp)
    target_link_libraries(ptm-gpu-sample-bench PRIVATE about-system-data)
    add_executable(ptm-clock-bench tools/clock-bench.cpp)
    target_link_libraries(ptm-clock-bench PRIVATE about-system-data)
    add_executable(ptm-cpu-sample-bench tools/cpu-sample-bench.cpp)
    target_link_libraries(ptm-cpu-sample-bench PRIVATE about-system-data)
    add_executable(ptm-resize-bench tools/resize-bench.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_link_libraries(ptm-resize-bench PRIVATE about-system-data ptm-screenshot
        Qt6::Concurrent Qt6::Widgets KF6::IconThemes KF6::ColorScheme)
    qt_add_resources(ptm-resize-bench tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_executable(ptm-processes-mockup tools/processes-mockup.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_link_libraries(ptm-processes-mockup PRIVATE about-system-data ptm-screenshot
        Qt6::Concurrent Qt6::Widgets KF6::IconThemes KF6::ColorScheme)
    qt_add_resources(ptm-processes-mockup tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_executable(ptm-network-mockup tools/network-mockup.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_link_libraries(ptm-network-mockup PRIVATE about-system-data ptm-screenshot
        Qt6::Concurrent Qt6::Widgets KF6::IconThemes KF6::ColorScheme KF6::WindowSystem)
    qt_add_resources(ptm-network-mockup tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_executable(ptm-disk-mockup tools/disk-mockup.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_link_libraries(ptm-disk-mockup PRIVATE about-system-data ptm-screenshot
        Qt6::Concurrent Qt6::Widgets KF6::IconThemes KF6::ColorScheme KF6::WindowSystem)
    qt_add_resources(ptm-disk-mockup tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_executable(ptm-gpu-mockup tools/gpu-mockup.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_link_libraries(ptm-gpu-mockup PRIVATE about-system-data ptm-screenshot
        Qt6::Concurrent Qt6::Widgets KF6::IconThemes KF6::ColorScheme)
    qt_add_resources(ptm-gpu-mockup tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_executable(ptm-memory-mockup tools/memory-mockup.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_link_libraries(ptm-memory-mockup PRIVATE about-system-data ptm-screenshot
        Qt6::Concurrent Qt6::Widgets KF6::IconThemes KF6::ColorScheme)
    qt_add_resources(ptm-memory-mockup tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_executable(ptm-cpu-mockup tools/cpu-mockup.cpp tests/privlauncher_test.cpp ${ptm_window_sources})
    target_link_libraries(ptm-cpu-mockup PRIVATE about-system-data ptm-screenshot
        Qt6::Concurrent Qt6::Widgets KF6::IconThemes KF6::ColorScheme)
    qt_add_resources(ptm-cpu-mockup tux PREFIX "/" FILES tux/sit3-shine.7.gif)
endif()

# Only the production app links privlauncher_prod.cpp and embeds PTM_HELPER_PATH (#287, #328, #338).
target_compile_definitions(platinum-task-manager PRIVATE PTM_HELPER_PATH="${PTM_HELPER_PATH}")
target_link_libraries(platinum-task-manager PRIVATE ptm-priv)

# All other window consumers link the inert test launcher and must never link
# privlauncher_prod.cpp or define PTM_HELPER_PATH.
foreach(target ptm-resize-bench ptm-processes-mockup ptm-network-mockup ptm-disk-mockup ptm-gpu-mockup
        ptm-memory-mockup ptm-cpu-mockup about-window-test cpu-page-test disk-page-test privaction-quit-probe)
    if(TARGET ${target})
        target_link_libraries(${target} PRIVATE ptm-priv)
        get_target_property(_ptm_sources ${target} SOURCES)
        if(_ptm_sources MATCHES "privlauncher_prod\\.cpp")
            message(FATAL_ERROR "Non-production target ${target} must not link privlauncher_prod.cpp")
        endif()
        get_target_property(_ptm_defs ${target} COMPILE_DEFINITIONS)
        if(_ptm_defs AND _ptm_defs MATCHES "PTM_HELPER_PATH")
            message(FATAL_ERROR "Non-production target ${target} must not define PTM_HELPER_PATH")
        endif()
    endif()
endforeach()
