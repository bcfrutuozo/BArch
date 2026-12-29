# BArch Control: one window that controls the machine, the same on Linux and Windows (Qt Quick, Vulkan).
# The pages come straight from ../quickshell (nothing is copied); src/compat stands in for the few
# Quickshell types they use. See README.md.
cmake_minimum_required(VERSION 3.24)
project(barch-control VERSION 0.1.0 LANGUAGES CXX)
if(WIN32)
    enable_language(RC)          # the programs' icons (icons/*.rc)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)
qt_standard_project_setup(REQUIRES 6.8)

set(QS "${CMAKE_CURRENT_SOURCE_DIR}/../quickshell/.config/quickshell")

# ---- the Quickshell types the pages use (URIs Quickshell and Quickshell.Io)
qt_add_library(compat_core STATIC)
qt_add_qml_module(compat_core
    URI Quickshell
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Quickshell"
    SOURCES src/compat/platformcommand.h src/compat/platformcommand.cpp src/compat/quickshell.h src/compat/quickshell.cpp)
target_link_libraries(compat_core PUBLIC Qt6::Core Qt6::Gui Qt6::Qml)
target_include_directories(compat_core PUBLIC src/compat)

qt_add_library(compat_io STATIC)
qt_add_qml_module(compat_io
    URI Quickshell.Io
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Quickshell/Io"
    SOURCES src/compat/fileview.h src/compat/fileview.cpp src/compat/runprocess.h src/compat/runprocess.cpp)
target_link_libraries(compat_io PUBLIC Qt6::Core Qt6::Qml PRIVATE compat_core)
target_include_directories(compat_io PUBLIC src/compat)

qt_add_library(compat_hyprland STATIC)
qt_add_qml_module(compat_hyprland
    URI Quickshell.Hyprland
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Quickshell/Hyprland"
    SOURCES src/compat/hyprland.h src/compat/hyprland.cpp)
target_link_libraries(compat_hyprland PUBLIC Qt6::Core Qt6::Network Qt6::Qml)
target_include_directories(compat_hyprland PUBLIC src/compat)

# ---- the machine itself: the power supply (no Qt in the protocol, so the tests and the tool need none)
add_library(machine_core STATIC src/machine/binds.cpp src/machine/binds.h src/machine/corsair.cpp src/machine/corsair.h src/machine/nzxt.cpp src/machine/nzxt.h src/machine/msi.cpp src/machine/msi.h src/machine/dashboard.cpp src/machine/dashboard.h src/machine/ene.cpp src/machine/ene.h src/machine/smbus.h src/machine/keynames.cpp src/machine/keynames.h src/machine/psu.cpp src/machine/psu.h src/machine/hid.h)
target_include_directories(machine_core PUBLIC src/machine)
if(WIN32)
    target_sources(machine_core PRIVATE src/machine/hid_win.cpp src/machine/smbus_win.cpp)
    target_link_libraries(machine_core PUBLIC hid setupapi)
else()
    target_sources(machine_core PRIVATE src/machine/hid_linux.cpp src/machine/smbus_linux.cpp)
endif()
if(MSVC)
    target_compile_options(machine_core PUBLIC /utf-8)
endif()
qt_add_library(machine STATIC)
qt_add_qml_module(machine
    URI BArch.Machine
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/BArch/Machine"
    SOURCES src/machine/bindsettings.h src/machine/bindsmodel.h src/machine/bindsmodel.cpp src/machine/lightsettings.h src/machine/lightsmodel.h src/machine/lightsmodel.cpp src/machine/lookmodel.h src/machine/lookmodel.cpp src/machine/psumodel.h src/machine/psumodel.cpp src/machine/reportmodel.h src/machine/reportmodel.cpp src/machine/reportsettings.h src/machine/screenmodel.h src/machine/screenmodel.cpp)
target_link_libraries(machine PRIVATE machine_core Qt6::Core Qt6::Gui Qt6::Qml)
if(NOT WIN32)
    target_link_libraries(machine PRIVATE sensors_core)
endif()
if(WIN32)
    target_link_libraries(machine PRIVATE shell32)          # the lights' task is registered elevated (lightsmodel.cpp)
endif()
target_include_directories(machine PUBLIC src/machine PRIVATE src/themetray)

add_executable(barch-psu src/machine/psu_tool.cpp)
target_link_libraries(barch-psu PRIVATE machine_core)
add_executable(barch-rgb src/machine/rgb_tool.cpp)
target_link_libraries(barch-rgb PRIVATE machine_core)
# the graphics card's clock offsets and limit through NVML, applied by a boot task (no Qt, nothing left running)
add_executable(barch-gpu src/gpu/main.cpp src/gpu/gpuargs.h)
target_link_libraries(barch-gpu PRIVATE ${CMAKE_DL_LIBS})
if(MSVC)
    set_target_properties(barch-gpu PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")
    target_compile_options(barch-gpu PRIVATE /utf-8)
endif()

# the settings both systems share, through the games' disk
add_library(settings_sync STATIC src/machine/settingsync.cpp src/machine/settingsync.h src/machine/sealed.cpp src/machine/sealed.h)
target_include_directories(settings_sync PUBLIC src/machine)
target_link_libraries(settings_sync PUBLIC Qt6::Core)
if(WIN32)
    target_link_libraries(settings_sync PRIVATE bcrypt)
else()
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    target_link_libraries(settings_sync PRIVATE OpenSSL::Crypto)
endif()

# what every game does: its frames and what it takes of the machine, recorded by barch-lightsd (docs/performance.md)
add_library(perf_core STATIC src/perf/recorder.cpp src/perf/recorder.h src/perf/game.h src/perf/nvml.h src/perf/session.h)
set_target_properties(perf_core PROPERTIES AUTOMOC ON)
target_include_directories(perf_core PUBLIC src/perf src/machine)
target_link_libraries(perf_core PUBLIC settings_sync Qt6::Core)
if(WIN32)
    target_sources(perf_core PRIVATE src/perf/game_win.cpp)
    target_link_libraries(perf_core PRIVATE advapi32 user32 version)
else()
    target_sources(perf_core PRIVATE src/perf/game_linux.cpp)
    target_link_libraries(perf_core PRIVATE Qt6::Network ${CMAKE_DL_LIBS})
endif()
add_executable(barch-perf src/perf/tool.cpp)
target_link_libraries(barch-perf PRIVATE perf_core)
if(NOT WIN32)
    target_link_libraries(barch-perf PRIVATE sensors_core)
endif()

# the one reader of the machine's sensors, and what listens to it (on Windows the Monitor alone reads, for itself)
add_library(sensors_core STATIC src/monitor/gpu.h src/monitor/library.h src/monitor/proc.cpp src/monitor/proc.h src/monitor/sensors.cpp src/monitor/sensors.h src/sensors/feed.cpp src/sensors/feed.h)
set_target_properties(sensors_core PROPERTIES AUTOMOC ON)
target_include_directories(sensors_core PUBLIC src/sensors src/monitor)
target_link_libraries(sensors_core PUBLIC machine_core Qt6::Core Qt6::Network ${CMAKE_DL_LIBS})
if(WIN32)
    target_sources(sensors_core PRIVATE src/monitor/sensors_win.cpp src/deep/client.h src/deep/deep.h)
    target_include_directories(sensors_core PUBLIC src/deep)
    target_link_libraries(sensors_core PUBLIC iphlpapi pdh)
else()
    target_sources(sensors_core PRIVATE src/monitor/sensors_linux.cpp src/monitor/small.h)
    qt_add_executable(barch-sensors src/sensors/main.cpp src/sensors/hub.cpp src/sensors/hub.h)
    target_link_libraries(barch-sensors PRIVATE sensors_core)
endif()

# the lights and the bound keys with no window
if(NOT WIN32)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    qt_add_executable(barch-lightsd src/lightsd/main_linux.cpp src/lightsd/keyengine.h src/lightsd/keyengine.cpp src/lightsd/keyout_linux.h src/lightsd/lightsd.h src/lightsd/lightsd.cpp src/lightsd/sysload.h src/lightsd/sysload_linux.cpp)
    target_link_libraries(barch-lightsd PRIVATE machine_core settings_sync perf_core sensors_core Qt6::Core Qt6::DBus)
endif()
if(WIN32)
    qt_add_executable(barch-lightsd WIN32 src/lightsd/main.cpp src/lightsd/keyengine.h src/lightsd/keyengine.cpp src/lightsd/lightsd.h src/lightsd/lightsd.cpp src/lightsd/sysload.h src/lightsd/sysload.cpp src/deep/deep.h src/deep/server.cpp src/deep/server.h)
    target_include_directories(barch-lightsd PRIVATE src/deep)
    target_link_libraries(barch-lightsd PRIVATE machine_core settings_sync perf_core Qt6::Core)
    # this PC's readings to the collector on the NAS (on Linux barch-events has them)
    qt_add_executable(barch-reportd WIN32 src/reportd/main.cpp src/reportd/minute.h src/reportd/notices.h src/reportd/toast.h src/reportd/toast.cpp src/reportd/gpusample.h src/reportd/gpusample.cpp)
    target_link_libraries(barch-reportd PRIVATE machine_core Qt6::Core Qt6::Network windowsapp wevtapi)
    # the Windows theme in the tray: no Qt, no runtime to install next to it
    add_executable(barch-theme WIN32 src/themetray/main.cpp src/themetray/schedule.h src/themetray/update.h src/themetray/traykeep.h src/themetray/palette.h src/themetray/scenepick.h src/themetray/winlook.h)
    target_link_libraries(barch-theme PRIVATE gdiplus wtsapi32 shell32 user32 gdi32 advapi32 ole32 windowsapp)
    target_compile_definitions(barch-theme PRIVATE UNICODE _UNICODE)
    set_target_properties(barch-theme PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")
    target_compile_options(barch-theme PRIVATE /utf-8)
endif()

enable_testing()
add_executable(test_psu tests/test_psu.cpp)
target_link_libraries(test_psu PRIVATE machine_core)
add_test(NAME psu COMMAND test_psu)
add_executable(test_corsair tests/test_corsair.cpp)
target_link_libraries(test_corsair PRIVATE machine_core)
add_test(NAME corsair COMMAND test_corsair)
add_executable(test_nzxt tests/test_nzxt.cpp)
target_link_libraries(test_nzxt PRIVATE machine_core)
add_test(NAME nzxt COMMAND test_nzxt)
add_executable(test_msi tests/test_msi.cpp)
target_link_libraries(test_msi PRIVATE machine_core)
add_test(NAME msi COMMAND test_msi)
add_executable(test_ene tests/test_ene.cpp)
target_link_libraries(test_ene PRIVATE machine_core)
add_test(NAME ene COMMAND test_ene)
add_executable(test_dashboard tests/test_dashboard.cpp)
target_link_libraries(test_dashboard PRIVATE machine_core)
add_test(NAME dashboard COMMAND test_dashboard)
add_executable(test_binds tests/test_binds.cpp)
target_link_libraries(test_binds PRIVATE machine_core)
add_test(NAME binds COMMAND test_binds)
if(NOT WIN32)
    add_executable(test_binds_linux tests/test_binds_linux.cpp)
    target_link_libraries(test_binds_linux PRIVATE machine_core Qt6::Core)
    add_test(NAME binds_linux COMMAND test_binds_linux)
endif()
add_executable(test_report tests/test_report.cpp)
target_include_directories(test_report PRIVATE src/reportd)
target_link_libraries(test_report PRIVATE machine_core)
add_test(NAME report COMMAND test_report)
add_executable(test_perf tests/test_perf.cpp)
target_include_directories(test_perf PRIVATE src/perf)
add_test(NAME perf COMMAND test_perf)
add_executable(test_notices tests/test_notices.cpp)
target_include_directories(test_notices PRIVATE src/reportd)
add_test(NAME notices COMMAND test_notices)
add_executable(test_schedule tests/test_schedule.cpp)
target_include_directories(test_schedule PRIVATE src/themetray)
add_test(NAME schedule COMMAND test_schedule)
add_executable(test_gpu tests/test_gpu.cpp)
target_include_directories(test_gpu PRIVATE src/gpu)
add_test(NAME gpu COMMAND test_gpu)
add_executable(test_traykeep tests/test_traykeep.cpp)
target_include_directories(test_traykeep PRIVATE src/themetray)
add_test(NAME traykeep COMMAND test_traykeep)
add_executable(test_palette tests/test_palette.cpp)
target_include_directories(test_palette PRIVATE src/themetray)
add_test(NAME palette COMMAND test_palette "${QS}/theme/palettes.json")
add_executable(test_scenepick tests/test_scenepick.cpp)
target_include_directories(test_scenepick PRIVATE src/themetray)
add_test(NAME scenepick COMMAND test_scenepick "${CMAKE_CURRENT_SOURCE_DIR}/../wallpapers/scenes.json")
add_executable(test_sections tests/test_sections.cpp)
target_link_libraries(test_sections PRIVATE Qt6::Core Qt6::Qml)
add_test(NAME sections COMMAND test_sections "${CMAKE_CURRENT_SOURCE_DIR}/qml/sections.js" "${QS}/hypr/hypr.js")
add_executable(test_winlook tests/test_winlook.cpp)
target_include_directories(test_winlook PRIVATE src/themetray)
add_test(NAME winlook COMMAND test_winlook)
add_executable(test_claude tests/test_claude.cpp)
target_include_directories(test_claude PRIVATE src/claudetray)
target_link_libraries(test_claude PRIVATE Qt6::Core Qt6::Gui)
add_test(NAME claude COMMAND test_claude)
add_executable(test_inbox tests/test_inbox.cpp)
target_include_directories(test_inbox PRIVATE src/inboxtray src/machine)
target_link_libraries(test_inbox PRIVATE Qt6::Core)
add_test(NAME inbox COMMAND test_inbox)
add_executable(test_mousestate tests/test_mousestate.cpp)
target_include_directories(test_mousestate PRIVATE src/machine)
target_link_libraries(test_mousestate PRIVATE Qt6::Core)
add_test(NAME mousestate COMMAND test_mousestate)
add_executable(test_settingsync tests/test_settingsync.cpp)
target_link_libraries(test_settingsync PRIVATE settings_sync)
add_test(NAME settingsync COMMAND test_settingsync)
if(WIN32)          # Qt's DLLs are only next to the installed programs (dist), not next to the tests
    set_tests_properties(claude inbox mousestate sections settingsync PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")
endif()
if(WIN32)
    add_executable(test_update tests/test_update.cpp)
    target_include_directories(test_update PRIVATE src/themetray)
    target_link_libraries(test_update PRIVATE advapi32)
    add_test(NAME update COMMAND test_update)
endif()

# ---- one QML module per section, from the files of its Quickshell app
# barch_section(<target> <uri> <quickshell folder> UI <shared controls> PAGES <files of the folder> LOCAL <files of this app>)
# Ui.qml and Store.qml are singletons.
function(barch_section target uri dir)
    cmake_parse_arguments(A "" "" "UI;PAGES;LOCAL" ${ARGN})
    set(sources)
    set(files)
    foreach(f IN LISTS A_UI)
        list(APPEND sources "${QS}/ui/${f}")
    endforeach()
    foreach(f IN LISTS A_PAGES)
        list(APPEND sources "${QS}/${dir}/${f}")
    endforeach()
    foreach(f IN LISTS A_LOCAL)
        list(APPEND sources "${CMAKE_CURRENT_SOURCE_DIR}/${f}")
    endforeach()
    # Qt's generators want the files under the build's own tree: mirrored there, again when one changes
    foreach(f IN LISTS sources)
        get_filename_component(name "${f}" NAME)
        set(out "${CMAKE_CURRENT_BINARY_DIR}/sections/${target}/${name}")
        configure_file("${f}" "${out}" COPYONLY)
        list(APPEND files "${out}")
    endforeach()
    foreach(f IN LISTS files)
        get_filename_component(name "${f}" NAME)
        set_source_files_properties("${f}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
        if(name STREQUAL "Ui.qml" OR name STREQUAL "Store.qml")
            set_source_files_properties("${f}" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
        endif()
    endforeach()
    string(REPLACE "." "/" path "${uri}")
    qt_add_library(${target} STATIC)
    qt_add_qml_module(${target}
        URI ${uri}
        VERSION 1.0
        OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/${path}"
        DEPENDENCIES QtQuick
        QML_FILES ${files})
    target_link_libraries(${target} PRIVATE Qt6::Quick)
endfunction()

# the shared controls, for this app's own pages
barch_section(section_ui BArch.Ui ui
    UI    Badge.qml Card.qml Chart.qml ColorButton.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiField.qml UiSlider.qml UiSwitch.qml)

barch_section(section_torrents BArch.Torrents torrents
    UI    Badge.qml Bars.qml Card.qml Chart.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiField.qml
    PAGES HistoryPanel.qml OverviewPage.qml SourcesPage.qml Store.qml TorrentsPage.qml)

# the music pipeline and Radarr/Sonarr with the PT-BR pipeline, as their own apps show them (video.py runs from the repo)
barch_section(section_music BArch.Music music
    UI    Badge.qml Card.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiField.qml UiSwitch.qml
    PAGES ArtistsPage.qml CompareTable.qml CoversPage.qml JobDetail.qml JobsPage.qml LibraryPage.qml LidarrPage.qml Store.qml)

barch_section(section_video BArch.Video video
    UI    Badge.qml Card.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiField.qml
    PAGES Checks.qml DubPage.qml MovieDetail.qml MoviesPage.qml Poster.qml QueuePage.qml ReleasesView.qml SearchPage.qml SeriesDetail.qml SeriesPage.qml Store.qml)

# the NAS and the firewalls as the System Center shows them, with a Store that asks the collector
barch_section(section_house BArch.House center
    UI    Badge.qml Card.qml Chart.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiField.qml UiSwitch.qml
    PAGES FirewallPage.qml MetricChart.qml NasPage.qml UpsPage.qml
    LOCAL qml/house/HistoryPage.qml qml/house/Store.qml)

# what every game did, recorded by barch-lightsd (src/perf), told by agent/perf.py
barch_section(section_performance BArch.Performance ui
    UI    Badge.qml Card.qml Chart.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiSwitch.qml
    LOCAL qml/performance/ComparePage.qml qml/performance/SessionsPage.qml qml/performance/Store.qml)

barch_section(section_books BArch.Books books
    UI    Badge.qml Card.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiField.qml
    PAGES Cover.qml DownloadsPage.qml RequestsPage.qml SearchPage.qml ShelfPage.qml Store.qml)

# the restic repository on the NAS: each system backs itself up, both browse and restore every snapshot
barch_section(section_backup BArch.Backup backup
    UI    Badge.qml Card.qml ColorButton.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiField.qml UiNumber.qml UiSlider.qml UiSwitch.qml
    PAGES BrowsePage.qml SnapshotsPage.qml StatusPage.qml Store.qml)

# this Arch: its sections are not in the sidebar on Windows (sections.js), nor built there
set(linux_sections)
if(NOT WIN32)
    set(all_ui Badge.qml Card.qml ColorButton.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml UiField.qml UiNumber.qml UiSlider.qml UiSwitch.qml)
    barch_section(section_system BArch.System center
        UI    ${all_ui} Chart.qml
        PAGES AgentPage.qml AutomationPage.qml FailuresPage.qml GpuPage.qml HistoryPage.qml JournalPage.qml LogPanel.qml MetricChart.qml OverviewPage.qml PhonePage.qml ServicesPage.qml SnapshotsPage.qml Store.qml TimersPage.qml UpsPage.qml)
    barch_section(section_hypr BArch.Hypr hypr
        UI    ${all_ui}
        PAGES AnimationsPage.qml BindsPage.qml DevicesPage.qml FilesPage.qml hypr.js IdlePage.qml MonitorsPage.qml OptionRow.qml OptionsPage.qml RulesPage.qml StartupPage.qml Store.qml SunsetPage.qml)
    barch_section(section_packages BArch.Packages packages
        UI    ${all_ui}
        PAGES HistoryPage.qml InstalledPage.qml Store.qml UpdatesPage.qml)
    foreach(s IN ITEMS system hypr packages)
        list(APPEND linux_sections section_${s} section_${s}plugin)
    endforeach()
endif()

# ---- the app
qt_add_library(appwindow STATIC src/appwindow.cpp src/appwindow.h)
target_include_directories(appwindow PUBLIC src)
target_link_libraries(appwindow PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Quick Qt6::QuickControls2)

qt_add_executable(barch-control WIN32 src/main.cpp)
qt_add_qml_module(barch-control
    URI BArch.Control
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/BArch/Control"
    DEPENDENCIES QtQuick
    QML_FILES qml/BooksSection.qml qml/HouseSection.qml qml/BackupSection.qml qml/linux/HyprSection.qml qml/linux/PackagesSection.qml qml/linux/SystemSection.qml qml/Main.qml qml/MusicSection.qml qml/VideoSection.qml qml/KeysPage.qml qml/LightingPage.qml qml/NavItem.qml qml/PerformanceSection.qml qml/PsuPage.qml qml/ScreenPage.qml qml/ThemePage.qml qml/TorrentsSection.qml qml/WallpaperPage.qml
    RESOURCES qml/sections.js)
target_link_libraries(barch-control PRIVATE
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2
    appwindow settings_sync compat_core compat_coreplugin compat_io compat_ioplugin compat_hyprland compat_hyprlandplugin section_books section_booksplugin section_backup section_backupplugin ${linux_sections} section_ui section_uiplugin section_torrents section_torrentsplugin section_house section_houseplugin section_performance section_performanceplugin section_music section_musicplugin section_video section_videoplugin machine machineplugin)

# ---- World of Warcraft: my character next to the best of its spec, a program of its own on both systems
barch_section(section_armory BArch.Armory armory
    UI    Badge.qml Card.qml Chart.qml Tip.qml Ui.qml UiButton.qml UiCombo.qml
    PAGES ArmoryView.qml Bar.qml Carry.qml Changes.qml CollectionPage.qml DeepView.qml GearPage.qml Hint.qml HintCard.qml Icon.qml Label.qml Lanes.qml LivePage.qml MinePage.qml NoAddon.qml PatchPage.qml Picks.qml ProgressPage.qml Sheet.qml Side.qml SimPage.qml StepsPage.qml Store.qml TalentsPage.qml TimeLines.qml WeekPage.qml)
qt_add_executable(barch-armory WIN32 src/armory/main.cpp)
qt_add_qml_module(barch-armory
    URI BArch.ArmoryApp
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/BArch/ArmoryApp"
    DEPENDENCIES QtQuick
    QML_FILES qml/armory/Main.qml)
set_source_files_properties(qml/armory/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
target_link_libraries(barch-armory PRIVATE appwindow Qt6::Qml
    compat_core compat_coreplugin compat_io compat_ioplugin section_armory section_armoryplugin)

# ---- the file manager, a program of its own on both systems
add_library(files_core STATIC src/files/archive.cpp src/files/archive.h src/files/background.h src/files/core.cpp src/files/core.h src/files/folder.cpp src/files/folder.h src/files/icons.cpp src/files/icons.h src/files/trash.cpp src/files/trash.h
    src/files/engine/disk.h src/files/engine/disk_posix.cpp src/files/engine/disk_win.cpp src/files/engine/operation.cpp src/files/engine/operation.h)
set_target_properties(files_core PROPERTIES AUTOMOC ON)
target_include_directories(files_core PUBLIC src/files)
target_link_libraries(files_core PUBLIC Qt6::Core Qt6::Qml)
if(MSVC)
    target_compile_options(files_core PUBLIC /utf-8)
endif()
# any picture into a QImage; the formats Qt lacks come from the system's libraries, on Linux
add_library(picture_core STATIC src/picture/picture.cpp src/picture/picture.h)
target_include_directories(picture_core PUBLIC src/picture)
target_link_libraries(picture_core PUBLIC Qt6::Gui)
if(NOT WIN32)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PICTURES REQUIRED IMPORTED_TARGET libheif libjxl libjxl_threads libraw_r)
    target_compile_definitions(picture_core PRIVATE BARCH_PICTURES)
    target_link_libraries(picture_core PRIVATE PkgConfig::PICTURES)
endif()

# ---- what the programs with a window of their own share: small controls, what the desktop does for them, main()
qt_add_library(barch_kit STATIC src/kit/app.cpp src/kit/app.h src/files/thumbs.cpp src/files/thumbs.h)
set(kit_qml Bar.qml Commands.qml Glyph.qml Level.qml Line.qml Panel.qml Phone.qml Pop.qml Sheet.qml Sure.qml Toast.qml Tool.qml Txt.qml)
list(TRANSFORM kit_qml PREPEND qml/kit/)
foreach(f IN LISTS kit_qml)
    get_filename_component(name "${f}" NAME)
    set_source_files_properties("${f}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
qt_add_qml_module(barch_kit
    URI BArch.Kit
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/BArch/Kit"
    DEPENDENCIES QtQuick
    SOURCES src/kit/sys.cpp src/kit/sys.h
    QML_FILES ${kit_qml})
target_include_directories(barch_kit PUBLIC src/kit)
target_link_libraries(barch_kit PUBLIC appwindow files_core picture_core Qt6::Qml Qt6::Quick)
if(WIN32)
    target_sources(barch_kit PRIVATE src/reportd/toast.cpp src/reportd/toast.h)
    target_link_libraries(barch_kit PUBLIC windowsapp advapi32)
endif()

# barch_app(<target> <uri> <folder of qml/ and src/> SOURCES <with QML types> LIBS ...): every .qml of the folder goes in
function(barch_app target uri dir)
    cmake_parse_arguments(A "" "" "SOURCES;MAIN;LIBS" ${ARGN})
    file(GLOB pages RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS "qml/${dir}/*.qml")
    foreach(f IN LISTS pages)
        get_filename_component(name "${f}" NAME)
        set_source_files_properties("${f}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
    endforeach()
    list(TRANSFORM A_SOURCES PREPEND "src/${dir}/")
    list(TRANSFORM A_MAIN PREPEND "src/${dir}/")
    qt_add_executable(${target} WIN32 ${A_MAIN})
    string(REPLACE "." "/" path "${uri}")
    qt_add_qml_module(${target} URI ${uri} VERSION 1.0 OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/${path}" DEPENDENCIES QtQuick SOURCES ${A_SOURCES} QML_FILES ${pages})
    target_include_directories(${target} PRIVATE "src/${dir}")
    target_link_libraries(${target} PRIVATE barch_kit barch_kitplugin files_core appwindow Qt6::Qml Qt6::Quick
        compat_core compat_coreplugin compat_io compat_ioplugin section_ui section_uiplugin ${A_LIBS})
endfunction()

qt_add_executable(barch-files WIN32 src/files/main.cpp src/files/folders_win.h)
set(files_qml BigLook.qml Catch.qml CompareSheet.qml FileIcon.qml FilePane.qml FilterPop.qml Main.qml NameSheet.qml PasswordSheet.qml PathBar.qml PickBar.qml Place.qml Properties.qml PurgeSheet.qml PreviewPane.qml ReportSheet.qml Running.qml SideBar.qml TabPage.qml TakenSheet.qml)
list(TRANSFORM files_qml PREPEND qml/files/)
foreach(f IN LISTS files_qml)
    get_filename_component(name "${f}" NAME)
    set_source_files_properties("${f}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
qt_add_qml_module(barch-files
    URI BArch.Files
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/BArch/Files"
    DEPENDENCIES QtQuick
    SOURCES src/files/desk.cpp src/files/desk.h src/files/linuxdrive.h src/files/folderqml.h src/files/ops.cpp src/files/ops.h src/files/places.cpp src/files/places.h src/files/pick.cpp src/files/pick.h src/files/preview.cpp src/files/preview.h
    QML_FILES ${files_qml})
target_link_libraries(barch-files PRIVATE barch_kit barch_kitplugin appwindow files_core Qt6::Qml Qt6::Quick
    compat_core compat_coreplugin compat_io compat_ioplugin section_ui section_uiplugin)

if(NOT WIN32)          # what the other programs ask a file manager for, over D-Bus
    qt_add_executable(barch-files-bus src/files/bus/main.cpp src/files/bus/bus.h src/files/bus/types.h)
    target_link_libraries(barch-files-bus PRIVATE Qt6::Core Qt6::DBus)
endif()

# ---- the resource manager, on both systems
if(WIN32)
    set(monitor_system hardware_win.cpp process_win.cpp process_win.h sampler_win.cpp)
    set(monitor_libs dwmapi version setupapi cfgmgr32 user32 shell32 advapi32)
else()
    set(monitor_system hardware_linux.cpp process_linux.cpp sampler.cpp)
endif()
set(monitor_sources board.cpp board.h chip.cpp hardware.cpp hardware.h memory.cpp nvme.cpp part.h picture.cpp picture.h sampler.h table.cpp table.h ${monitor_system})
barch_app(barch-monitor BArch.Monitor monitor MAIN main.cpp SOURCES ${monitor_sources} LIBS sensors_core ${monitor_libs})
list(TRANSFORM monitor_sources PREPEND src/monitor/)
add_executable(test_monitor tests/test_monitor.cpp ${monitor_sources} src/sensors/hub.cpp src/sensors/hub.h)
target_include_directories(test_monitor PRIVATE src/monitor)
target_link_libraries(test_monitor PRIVATE barch_kit sensors_core files_core Qt6::Qml ${monitor_libs})
add_test(NAME monitor COMMAND test_monitor)
if(WIN32)
    add_executable(test_deep tests/test_deep.cpp)
    target_include_directories(test_deep PRIVATE src/deep)
    add_test(NAME deep COMMAND test_deep)
endif()

# ---- the small programs, Linux's for now
if(NOT WIN32)
    pkg_check_modules(POPPLER REQUIRED IMPORTED_TARGET poppler-cpp poppler-glib)
    barch_app(barch-view BArch.View view MAIN main.cpp SOURCES form.cpp form.h gallery.cpp gallery.h pdf.cpp pdf.h LIBS picture_core PkgConfig::POPPLER)
    add_executable(test_view tests/test_view.cpp src/view/gallery.cpp src/view/gallery.h src/view/form.cpp src/view/form.h src/view/pdf.cpp src/view/pdf.h)
    target_include_directories(test_view PRIVATE src/view)
    target_link_libraries(test_view PRIVATE barch_kit files_core picture_core PkgConfig::POPPLER Qt6::Quick)
    add_test(NAME view COMMAND test_view)
    barch_app(barch-shot BArch.Shot shot MAIN main.cpp SOURCES board.cpp board.h shapes.cpp shapes.h shots.cpp shots.h LIBS picture_core)
    barch_app(barch-pin BArch.Pin pin MAIN main.cpp SOURCES pins.cpp pins.h)          # its captures kept on the screen
    add_executable(test_shot tests/test_shot.cpp src/shot/shapes.cpp)
    target_include_directories(test_shot PRIVATE src/shot)
    target_link_libraries(test_shot PRIVATE Qt6::Gui)
    add_test(NAME shot COMMAND test_shot)
    barch_app(barch-notes BArch.Notes notes MAIN main.cpp SOURCES look.cpp look.h text.cpp text.h vault.cpp vault.h)
    add_executable(test_notes tests/test_notes.cpp src/notes/look.cpp src/notes/look.h src/notes/text.cpp src/notes/vault.cpp src/notes/vault.h)
    target_include_directories(test_notes PRIVATE src/notes)
    target_link_libraries(test_notes PRIVATE barch_kit files_core Qt6::Gui Qt6::Quick)
    add_test(NAME notes COMMAND test_notes)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    barch_app(barch-disks BArch.Disks disks MAIN main.cpp SOURCES change.cpp change.h disk.cpp disk.h probe.cpp probe.h raw.cpp raw.h speed.cpp speed.h store.cpp store.h udisks.cpp udisks.h LIBS Qt6::DBus)
    add_executable(test_disks tests/test_disks.cpp src/disks/disk.cpp src/disks/probe.cpp src/disks/raw.cpp src/disks/speed.cpp)
    target_include_directories(test_disks PRIVATE src/disks)
    target_link_libraries(test_disks PRIVATE Qt6::Core)
    add_test(NAME disks COMMAND test_disks)
    # formats and writes for real, in a virtual machine: tests/disks-vm.sh <build folder>
    add_executable(disks_vm EXCLUDE_FROM_ALL tests/disks-vm.cpp src/disks/change.cpp src/disks/disk.cpp src/disks/probe.cpp src/disks/raw.cpp src/disks/udisks.cpp)
    target_include_directories(disks_vm PRIVATE src/disks)
    target_link_libraries(disks_vm PRIVATE barch_kit files_core Qt6::DBus)
endif()

add_executable(test_files tests/test_files.cpp)
target_link_libraries(test_files PRIVATE files_core)
add_test(NAME files COMMAND test_files)
if(NOT WIN32)
    add_executable(engine_cli tests/engine_cli.cpp)          # the copy engine from a terminal, for tests/engine.sh
    target_link_libraries(engine_cli PRIVATE files_core)
    target_include_directories(engine_cli PRIVATE src/files/engine)
    add_test(NAME engine COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/engine.sh" $<TARGET_FILE:engine_cli>)
    set_tests_properties(engine PROPERTIES ENVIRONMENT "BARCH_BIG=60;BARCH_MANY=500;BARCH_SMALL=100")
endif()
if(WIN32)
    set_tests_properties(files monitor PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")
endif()

# their pictures: on Linux the desktop entries in ../apps, on Windows inside the program and on its window
foreach(app IN ITEMS barch-control barch-armory barch-files barch-monitor)
    qt_add_resources(${app} icon PREFIX /icons BASE icons FILES icons/${app}.ico)
    if(WIN32)
        target_sources(${app} PRIVATE icons/${app}.rc)
    endif()
endforeach()

if(NOT WIN32)
    foreach(app IN ITEMS barch-view barch-shot barch-notes barch-disks)
        qt_add_resources(${app} icon PREFIX /icons BASE icons FILES icons/${app}.ico)
    endforeach()
endif()

# Linux has these fonts as packages; on Windows they are fetched (pinned) and embedded.
# Noto Sans, the interface's, is not: appwindow.cpp substitutes Windows's own Segoe UI Variable.
if(WIN32)
    include(FetchContent)
    set(NF "https://github.com/ryanoasis/nerd-fonts/releases/download/v3.5.1")
    FetchContent_Declare(symbols_font URL "${NF}/NerdFontsSymbolsOnly.zip" DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
    FetchContent_Declare(mono_font URL "${NF}/Monaspace.zip" DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
    FetchContent_MakeAvailable(symbols_font mono_font)
    set(fonts "${symbols_font_SOURCE_DIR}/SymbolsNerdFont-Regular.ttf"
              "${mono_font_SOURCE_DIR}/MonaspiceNeNerdFont-Regular.otf")
    foreach(f IN LISTS fonts)
        get_filename_component(name "${f}" NAME)
        set_source_files_properties("${f}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
    endforeach()
    qt_add_resources(barch-control fonts PREFIX /fonts FILES ${fonts})
    qt_add_resources(barch-armory fonts PREFIX /fonts FILES ${fonts})
    qt_add_resources(barch-files fonts PREFIX /fonts FILES ${fonts})
    qt_add_resources(barch-monitor fonts PREFIX /fonts FILES ${fonts})
endif()

# the Claude plan's usage in the tray (on Linux the bar's robot, quickshell/claude): Qt Widgets only for the tray icon;
# its panel is Windows 11's look, not the bar's, so it takes none of the shared controls
if(WIN32)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    barch_section(section_claude BArch.Claude claude
        LOCAL qml/claude/Panel.qml)
    qt_add_executable(barch-claude WIN32 src/claudetray/main.cpp src/claudetray/levels.h src/claudetray/look.h src/claudetray/look.cpp src/claudetray/model.h src/claudetray/model.cpp src/claudetray/usage.h)
    target_link_libraries(barch-claude PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 advapi32 user32 dwmapi shcore
        section_claude section_claudeplugin)
    qt_add_resources(barch-claude fonts PREFIX /fonts FILES ${fonts})

    # what waits for a decision in the music and video pipelines (on Linux the bar's Inbox, quickshell/inbox)
    qt_add_executable(barch-inbox WIN32 src/inboxtray/main.cpp src/inboxtray/inbox.h src/inboxtray/upsicon.h src/machine/mousestate.h src/claudetray/levels.h src/claudetray/look.h src/claudetray/look.cpp)
    target_include_directories(barch-inbox PRIVATE src/claudetray src/machine)
    target_link_libraries(barch-inbox PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network advapi32 user32 dwmapi)
    qt_add_resources(barch-inbox fonts PREFIX /fonts FILES "${symbols_font_SOURCE_DIR}/SymbolsNerdFont-Regular.ttf")

    # the Linux lock screen as Windows' screensaver (src/saver/main.cpp), its shaders already compiled in the repo
    qt_add_library(compat_widgets STATIC)
    set_source_files_properties(src/compat/ClippingRectangle.qml PROPERTIES QT_RESOURCE_ALIAS ClippingRectangle.qml)
    qt_add_qml_module(compat_widgets
        URI Quickshell.Widgets
        VERSION 1.0
        OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Quickshell/Widgets"
        QML_FILES src/compat/ClippingRectangle.qml)
    target_link_libraries(compat_widgets PRIVATE Qt6::Quick)
    barch_section(section_lock BArch.Lock lock
        PAGES CipherClock.qml LockChip.qml LockScreen.qml)
    foreach(s IN ITEMS frag vert)
        set(out "${CMAKE_CURRENT_BINARY_DIR}/sections/section_lock/cipher.${s}.qsb")
        configure_file("${QS}/lock/cipher.${s}.qsb" "${out}" COPYONLY)
        set_source_files_properties("${out}" PROPERTIES QT_RESOURCE_ALIAS "cipher.${s}.qsb")
        qt_target_qml_sources(section_lock RESOURCES "${out}")
    endforeach()
    configure_file("${QS}/wallpaper/pick.js" "${CMAKE_CURRENT_BINARY_DIR}/sections/saver/pick.js" COPYONLY)
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/sections/saver/pick.js" PROPERTIES QT_RESOURCE_ALIAS pick.js)
    set_source_files_properties(qml/saver/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
    qt_add_executable(barch-saver WIN32 src/saver/main.cpp)
    qt_add_qml_module(barch-saver
        URI BArch.Saver
        VERSION 1.0
        OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/BArch/Saver"
        DEPENDENCIES QtQuick
        SOURCES src/saver/nowplaying.h src/saver/nowplaying.cpp
        QML_FILES qml/saver/Main.qml "${CMAKE_CURRENT_BINARY_DIR}/sections/saver/pick.js")
    target_include_directories(barch-saver PRIVATE src/saver)
    target_link_libraries(barch-saver PRIVATE appwindow Qt6::Qml advapi32 user32 windowsapp
        compat_core compat_coreplugin compat_io compat_ioplugin compat_widgets compat_widgetsplugin section_lock section_lockplugin)
    set_source_files_properties("${mono_font_SOURCE_DIR}/MonaspiceNeNerdFont-Bold.otf" PROPERTIES QT_RESOURCE_ALIAS MonaspiceNeNerdFont-Bold.otf)
    qt_add_resources(barch-saver fonts PREFIX /fonts FILES ${fonts} "${mono_font_SOURCE_DIR}/MonaspiceNeNerdFont-Bold.otf")
endif()

install(TARGETS barch-control RUNTIME DESTINATION bin)
