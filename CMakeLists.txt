cmake_minimum_required(VERSION 3.21)
project(SavvyCAN VERSION 1.0 LANGUAGES C CXX)

set(QT_MIN_VERSION 6.4)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/ui)

option(USE_DBUS "Enable DBus support" OFF)
option(BUILD_TESTS "Build test target" OFF)
option(USE_SANITIZER "Enable sanitizers for Debug builds" OFF)
option(USE_LIBUSB "pico-flexray (FlexRay over USB) support, if libusb-1.0 is found" ON)

find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS Core Gui PrintSupport SerialBus SerialPort Widgets Help Network OpenGL Qml)
find_package(OpenGL REQUIRED)

if(Qt6_VERSION VERSION_LESS ${QT_MIN_VERSION})
    message(FATAL_ERROR "Qt version ${Qt6_VERSION} found, but ${QT_MIN_VERSION} or higher is required")
endif()

# Function for setting debug and sanitizer flags
function(set_debug_sanitizer_options target_name)
    if(CMAKE_BUILD_TYPE STREQUAL Debug)
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -g -O0)
        if(USE_SANITIZER)
            target_compile_options(${target_name} PRIVATE -fsanitize=address -fsanitize=undefined -fno-omit-frame-pointer)
            target_link_options(${target_name} PRIVATE -fsanitize=address -fsanitize=undefined)
        endif()
    endif()
endfunction()

if(USE_DBUS AND UNIX AND NOT APPLE)
    find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS DBus)
endif()

qt_standard_project_setup()

qt_add_executable(SavvyCAN WIN32 MACOSX_BUNDLE
    bisectwindow.cpp bisectwindow.h
    blfhandler.cpp blfhandler.h
    croplogdialog.cpp croplogdialog.h
    bus_protocols/isotp_handler.cpp bus_protocols/isotp_handler.h
    bus_protocols/handler_factory.cpp bus_protocols/handler_factory.h
    bus_protocols/isotp_message.h
    bus_protocols/j1939_handler.cpp bus_protocols/j1939_handler.h
    bus_protocols/obd2_pids.cpp bus_protocols/obd2_pids.h
    bus_protocols/obd2_poller.cpp bus_protocols/obd2_poller.h
    bus_protocols/obd2_dbc.cpp bus_protocols/obd2_dbc.h
    bus_protocols/uds_handler.cpp bus_protocols/uds_handler.h
    can_structs.cpp can_structs.h
    can_trigger_structs.h
    canbridgewindow.cpp canbridgewindow.h
    candatagrid.cpp candatagrid.h
    canfilter.cpp canfilter.h
    canframemodel.cpp canframemodel.h
    config.h
    connections/canbus.cpp connections/canbus.h
    connections/canconconst.h
    connections/canconfactory.cpp connections/canconfactory.h
    connections/canconmanager.cpp connections/canconmanager.h
    connections/canconnection.cpp connections/canconnection.h
    connections/canconnectionmodel.cpp connections/canconnectionmodel.h
    connections/canlogserver.cpp connections/canlogserver.h
    connections/canserver.cpp connections/canserver.h
    connections/picoflexray.cpp connections/picoflexray.h
    connections/picoflexrayparser.cpp connections/picoflexrayparser.h
    connections/piflexconfigdialog.cpp connections/piflexconfigdialog.h
    connections/connectionwindow.cpp connections/connectionwindow.h
    connections/gvretserial.cpp connections/gvretserial.h
    connections/lawicel_serial.cpp connections/lawicel_serial.h
    connections/mqtt_bus.cpp connections/mqtt_bus.h
    connections/newconnectiondialog.cpp connections/newconnectiondialog.h
    connections/devicescanner.cpp connections/devicescanner.h
    connections/serialbusconnection.cpp connections/serialbusconnection.h
    connections/socketcand.cpp connections/socketcand.h
    dbc/dbc_classes.cpp dbc/dbc_classes.h
    dbc/dbc_encode.cpp dbc/dbc_encode.h
    dbc/signalvaluesdialog.cpp dbc/signalvaluesdialog.h
    dbc/dbchandler.cpp dbc/dbchandler.h
    dbc/dbcloadsavewindow.cpp dbc/dbcloadsavewindow.h
    dbc/dbcmaineditor.cpp dbc/dbcmaineditor.h
    dbc/dbcmessageeditor.cpp dbc/dbcmessageeditor.h
    dbc/dbcnodeduplicateeditor.cpp dbc/dbcnodeduplicateeditor.h
    dbc/dbcnodeeditor.cpp dbc/dbcnodeeditor.h
    dbc/dbcnoderebaseeditor.cpp dbc/dbcnoderebaseeditor.h
    dbc/dbcsignaleditor.cpp dbc/dbcsignaleditor.h
    filterutility.cpp filterutility.h
    re/udsfirmwareuploaderwindow.cpp re/udsfirmwareuploaderwindow.h
    framefileio.cpp framefileio.h
    lognotes.cpp lognotes.h
    lognotesdialog.cpp lognotesdialog.h
    lognotespanel.cpp lognotespanel.h
    markerpresets.cpp markerpresets.h
    markerpresetsdialog.cpp markerpresetsdialog.h
    mcp/mcpactivitywindow.cpp mcp/mcpactivitywindow.h
    mcp/mcpdispatcher.cpp mcp/mcpdispatcher.h
    mcp/mcpfiles.cpp mcp/mcpfiles.h
    mcp/mcpframematch.cpp mcp/mcpframematch.h
    mcp/mcpframetap.cpp mcp/mcpframetap.h
    mcp/mcphost.h
    mcp/mcphttp.cpp mcp/mcphttp.h
    mcp/mcpserver.cpp mcp/mcpserver.h
    mcp/mcptools.cpp mcp/mcptools.h
    mcp/mcptools_control.cpp
    mcp/mcptools_dbc.cpp
    mcp/mcptools_transmit.cpp
    mcp/mcptools_wait.cpp
    mcp/mcptransmit.cpp mcp/mcptransmit.h
    windowfit.cpp windowfit.h
    shortcutcheck.cpp shortcutcheck.h
    frameplaybackobject.cpp frameplaybackobject.h
    frameplaybackwindow.cpp frameplaybackwindow.h
    framesenderobject.cpp framesenderobject.h
    framesenderwindow.cpp framesenderwindow.h
    github/githubaccountdialog.cpp github/githubaccountdialog.h
    github/githubbrowserdialog.cpp github/githubbrowserdialog.h
    github/githubcache.cpp github/githubcache.h
    github/githubclient.cpp github/githubclient.h
    github/githubdeviceflow.cpp github/githubdeviceflow.h
    github/githubhelp.h
    github/githubsettings.cpp github/githubsettings.h
    helpwindow.cpp helpwindow.h
    highlightitemdelegate.cpp highlightitemdelegate.h
    highlightoverviewbar.cpp highlightoverviewbar.h
    candataitemdelegate.cpp candataitemdelegate.h
    jsedit.cpp jsedit.h
    main.cpp
    mainsettingsdialog.cpp mainsettingsdialog.h
    mainwindow.cpp mainwindow.h
    motorcontrollerconfigwindow.cpp motorcontrollerconfigwindow.h
    mqtt/qmqtt.h
    mqtt/qmqtt_client.cpp mqtt/qmqtt_client.h mqtt/qmqtt_client_p.cpp mqtt/qmqtt_client_p.h
    mqtt/qmqtt_frame.cpp mqtt/qmqtt_frame.h
    mqtt/qmqtt_global.h
    mqtt/qmqtt_message.cpp mqtt/qmqtt_message.h mqtt/qmqtt_message_p.h
    mqtt/qmqtt_network.cpp mqtt/qmqtt_network_p.h
    mqtt/qmqtt_networkinterface.h
    mqtt/qmqtt_routedmessage.h
    mqtt/qmqtt_router.cpp mqtt/qmqtt_router.h
    mqtt/qmqtt_routesubscription.cpp mqtt/qmqtt_routesubscription.h
    mqtt/qmqtt_socket.cpp mqtt/qmqtt_socket_p.h
    mqtt/qmqtt_socketinterface.h
    mqtt/qmqtt_ssl_socket.cpp mqtt/qmqtt_ssl_socket_p.h
    mqtt/qmqtt_timer.cpp mqtt/qmqtt_timer_p.h
    mqtt/qmqtt_timerinterface.h
    mqtt/qmqtt_websocket.cpp mqtt/qmqtt_websocket_p.h
    mqtt/qmqtt_websocketiodevice.cpp mqtt/qmqtt_websocketiodevice_p.h
    pcaplite.cpp pcaplite.h
    qcpaxistickerhex.cpp qcpaxistickerhex.h
    qcustomplot.cpp qcustomplot.h
    re/dbccomparatorwindow.cpp re/dbccomparatorwindow.h
    re/discretestatewindow.cpp re/discretestatewindow.h
    re/filecomparatorwindow.cpp re/filecomparatorwindow.h
    re/flexrayscheduleanalysis.cpp re/flexrayscheduleanalysis.h
    re/flexrayschedulewindow.cpp re/flexrayschedulewindow.h
    re/flexrayslotcyclemodel.cpp re/flexrayslotcyclemodel.h
    re/flowviewwindow.cpp re/flowviewwindow.h
    re/frameinfowindow.cpp re/frameinfowindow.h
    re/fuzzingwindow.cpp re/fuzzingwindow.h
    re/graphingwindow.cpp re/graphingwindow.h
    re/isotp_interpreterwindow.cpp re/isotp_interpreterwindow.h
    re/newgraphdialog.cpp re/newgraphdialog.h
    re/rangestatewindow.cpp re/rangestatewindow.h
    re/searchwindow.cpp re/searchwindow.h
    re/sniffer/SnifferDelegate.cpp re/sniffer/SnifferDelegate.h
    re/sniffer/snifferitem.cpp re/sniffer/snifferitem.h
    re/sniffer/sniffermodel.cpp re/sniffer/sniffermodel.h
    re/sniffer/snifferwindow.cpp re/sniffer/snifferwindow.h
    re/temporalgraphwindow.cpp re/temporalgraphwindow.h
    re/udsscanwindow.cpp re/udsscanwindow.h
    re/obd2window.cpp re/obd2window.h
    dashboard/dashboardcanvas.cpp dashboard/dashboardcanvas.h
    dashboard/dashboardwindow.cpp dashboard/dashboardwindow.h
    dashboard/dashdtc.cpp dashboard/dashdtc.h
    dashboard/dashevents.cpp dashboard/dashevents.h
    dashboard/dashsender.cpp dashboard/dashsender.h
    dashboard/dashcontrols.cpp dashboard/dashcontrols.h
    dashboard/dashtriggerdialog.cpp dashboard/dashtriggerdialog.h
    dashboard/dtctracker.cpp dashboard/dtctracker.h
    dashboard/pollerlink.h
    bus_protocols/dtc_decode.cpp bus_protocols/dtc_decode.h
    bus_protocols/obd2_pollset.cpp bus_protocols/obd2_pollset.h
    dashboard/dashexpr.cpp dashboard/dashexpr.h
    dashboard/dashgauges.cpp dashboard/dashgauges.h
    dashboard/dashgraph.cpp dashboard/dashgraph.h
    dashboard/dashlayout.cpp dashboard/dashlayout.h
    dashboard/dashpanels.cpp dashboard/dashpanels.h
    dashboard/dashre.cpp dashboard/dashre.h
    dashboard/dashanalysis.cpp dashboard/dashanalysis.h
    dashboard/dashextras.cpp dashboard/dashextras.h
    dashboard/messagepickerdialog.cpp dashboard/messagepickerdialog.h
    dashboard/dashwidget.cpp dashboard/dashwidget.h
    dashboard/dashwidgetdialog.cpp dashboard/dashwidgetdialog.h
    dashboard/deriveddialog.cpp dashboard/deriveddialog.h
    dashboard/dashimport.cpp dashboard/dashimport.h
    dashboard/pastelayoutdialog.cpp dashboard/pastelayoutdialog.h
    dashboard/pollsetdialog.cpp dashboard/pollsetdialog.h
    dashboard/dashpollset.cpp dashboard/dashpollset.h
    dashboard/signalhub.cpp dashboard/signalhub.h
    dashboard/frametimeline.cpp dashboard/frametimeline.h
    dashboard/timescrubber.cpp dashboard/timescrubber.h
    dashboard/signalpickerdialog.cpp dashboard/signalpickerdialog.h
    dashboard/signalref.cpp dashboard/signalref.h
    scriptcontainer.cpp scriptcontainer.h
    scriptingwindow.cpp scriptingwindow.h
    signalviewerwindow.cpp signalviewerwindow.h
    simplecrypt.cpp simplecrypt.h
    triggerdialog.cpp triggerdialog.h triggerdialog.ui
    plottheme.cpp plottheme.h
    themewatcher.cpp themewatcher.h
    utility.cpp utility.h
    utils/HexSpinBox.h
    utils/lfqueue.h
    images.qrc icons.qrc
    ui/bisectwindow.ui ui/canbridgewindow.ui ui/candatagrid.ui ui/connectionwindow.ui ui/dbccomparatorwindow.ui ui/dbcloadsavewindow.ui ui/dbcmaineditor.ui ui/dbcmessageeditor.ui ui/dbcnodeduplicateeditor.ui ui/dbcnodeeditor.ui ui/dbcnoderebaseeditor.ui ui/dbcsignaleditor.ui ui/discretestatewindow.ui ui/filecomparatorwindow.ui ui/flexrayschedulewindow.ui ui/udsfirmwareuploaderwindow.ui ui/flowviewwindow.ui ui/frameinfowindow.ui ui/frameplaybackwindow.ui ui/framesenderwindow.ui ui/fuzzingwindow.ui ui/graphingwindow.ui ui/helpwindow.ui ui/isotp_interpreterwindow.ui ui/mainsettingsdialog.ui ui/mainwindow.ui ui/motorcontrollerconfigwindow.ui ui/newconnectiondialog.ui ui/newgraphdialog.ui ui/rangestatewindow.ui ui/scriptingwindow.ui ui/searchwindow.ui ui/signalviewerwindow.ui ui/snifferwindow.ui ui/temporalgraphwindow.ui ui/udsscanwindow.ui
)

get_filename_component(QT_TRANSLATIONS_DIR "${QT6_INSTALL_TRANSLATIONS}"
    ABSOLUTE BASE_DIR "${QT6_INSTALL_PREFIX}")
set(QT_STANDARD_TRANSLATIONS)
foreach(LANGUAGE de tr pt_BR)
    set(TRANSLATION_FILE "${QT_TRANSLATIONS_DIR}/qtbase_${LANGUAGE}.qm")
    if(EXISTS "${TRANSLATION_FILE}")
        list(APPEND QT_STANDARD_TRANSLATIONS "${TRANSLATION_FILE}")
    else()
        message(WARNING "Qt standard translation not found: ${TRANSLATION_FILE}")
    endif()
endforeach()
if(QT_STANDARD_TRANSLATIONS)
    qt_add_resources(SavvyCAN qt_standard_translations
        PREFIX "/translations"
        BASE "${QT_TRANSLATIONS_DIR}"
        FILES ${QT_STANDARD_TRANSLATIONS}
    )
endif()

if(APPLE)
    set(APP_ICON_MACOS "${CMAKE_CURRENT_SOURCE_DIR}/icons/SavvyIcon.icns")
    set_source_files_properties(${APP_ICON_MACOS} PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
    target_sources(SavvyCAN PRIVATE ${APP_ICON_MACOS})
    set_target_properties(SavvyCAN PROPERTIES
        MACOSX_BUNDLE_ICON_FILE SavvyIcon.icns
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.cmake"
    )
endif()

target_include_directories(SavvyCAN PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/mqtt
    ${CMAKE_CURRENT_SOURCE_DIR}/utils
    ${CMAKE_CURRENT_SOURCE_DIR}/bus_protocols
    ${CMAKE_CURRENT_SOURCE_DIR}/connections
)

target_compile_definitions(SavvyCAN PRIVATE
    QCUSTOMPLOT_USE_OPENGL
)

if(CMAKE_BUILD_TYPE STREQUAL Release)
    target_compile_definitions(SavvyCAN PRIVATE QT_NO_DEBUG_OUTPUT)
endif()

set_debug_sanitizer_options(SavvyCAN)

target_link_libraries(SavvyCAN PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::PrintSupport
    Qt6::SerialBus
    Qt6::SerialPort
    Qt6::Widgets
    Qt6::Help
    Qt6::Network
    Qt6::OpenGL
    Qt6::Qml # for QJSEngine
    OpenGL::GL
)

if(USE_DBUS AND UNIX AND NOT APPLE)
    target_link_libraries(SavvyCAN PRIVATE Qt6::DBus)
endif()

# libusb-1.0 for the pico-flexray connection: pkg-config first, then a plain search (vcpkg, or set
# LIBUSB_INCLUDE_DIR/LIBUSB_LIBRARY by hand). Without it, SavvyCAN builds without pico-flexray support.
if(USE_LIBUSB)
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(LIBUSB QUIET IMPORTED_TARGET libusb-1.0)
    endif()
    if(LIBUSB_FOUND)
        target_link_libraries(SavvyCAN PRIVATE PkgConfig::LIBUSB)
    else()
        find_path(LIBUSB_INCLUDE_DIR libusb.h PATH_SUFFIXES libusb-1.0)
        find_library(LIBUSB_LIBRARY NAMES usb-1.0 libusb-1.0)
        if(LIBUSB_INCLUDE_DIR AND LIBUSB_LIBRARY)
            set(LIBUSB_FOUND TRUE)
            target_include_directories(SavvyCAN PRIVATE ${LIBUSB_INCLUDE_DIR})
            target_link_libraries(SavvyCAN PRIVATE ${LIBUSB_LIBRARY})
        endif()
    endif()
    if(LIBUSB_FOUND)
        target_compile_definitions(SavvyCAN PRIVATE HAVE_LIBUSB)
        message(STATUS "libusb-1.0 found: pico-flexray support enabled")
    else()
        message(STATUS "libusb-1.0 not found: pico-flexray support disabled")
    endif()
endif()

if(WIN32)
    set_target_properties(SavvyCAN PROPERTIES WIN32_EXECUTABLE TRUE)
    target_sources(SavvyCAN PRIVATE icons/SavvyIcon.rc)

    # gs_usb (candleLight) backend — Windows only. Ports collin80/SavvyCAN#835 by BennyEvans.
    # Build the LGPLv3 candle_api WinUSB driver from vendored source (libs/candle_api/src)
    # as a shared library and dynamically link SavvyCAN against it (GPLv3 + LGPL DLL is
    # license-compatible). candle_api depends only on Windows SDK libs (SetupApi/winusb/Ole32).
    # See libs/candle_api/README.md.
    add_library(candle_api SHARED
        libs/candle_api/src/candle.c
        libs/candle_api/src/candle_ctrl_req.c
    )
    target_compile_definitions(candle_api PRIVATE
        CANDLE_API_LIBRARY UNICODE NTDDI_VERSION=NTDDI_VISTA _WIN32_WINNT=_WIN32_WINNT_VISTA
    )
    set_target_properties(candle_api PROPERTIES PREFIX "" AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(candle_api PRIVATE SetupApi winusb Ole32)

    target_sources(SavvyCAN PRIVATE
        connections/gs_usb_driver/gs_usb.cpp connections/gs_usb_driver/gs_usb.h
        connections/gs_usb_driver/gs_usb_reader.cpp connections/gs_usb_driver/gs_usb_reader.h
        connections/gs_usb_driver/gs_usb_definitions.h
        connections/gs_usb_driver/gs_usb_functions.h
    )
    target_compile_definitions(SavvyCAN PRIVATE GS_USB_DRIVER_ENABLED)
    target_link_libraries(SavvyCAN PRIVATE candle_api)

    # Put candle_api.dll next to SavvyCAN.exe so it is found at run time and by packaging.
    add_custom_command(TARGET SavvyCAN POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:candle_api> $<TARGET_FILE_DIR:SavvyCAN>
        VERBATIM
    )
endif()

if(UNIX AND NOT APPLE)
    if(NOT DEFINED PREFIX)
        set(PREFIX "/usr/local")
    endif()
    install(TARGETS SavvyCAN RUNTIME DESTINATION ${PREFIX}/bin)
    install(FILES SavvyCAN.desktop DESTINATION ${PREFIX}/share/applications)
    install(DIRECTORY icons/hicolor DESTINATION ${PREFIX}/share/icons)
    install(DIRECTORY examples DESTINATION ${PREFIX}/share/savvycan)
    install(DIRECTORY help DESTINATION ${PREFIX}/share/savvycan)
endif()

install(TARGETS SavvyCAN
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(BUILD_TESTS)
    find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS Test)
    qt_add_executable(SavvyCAN_tests
        test/main.cpp
        test/tst_lfqueue.cpp test/tst_lfqueue.h
        test/tst_cancon.cpp test/tst_cancon.h
        connections/canconfactory.cpp connections/canconfactory.h
        connections/canconnection.cpp connections/canconnection.h
        connections/gvretserial.cpp connections/gvretserial.h
        connections/socketcand.cpp connections/socketcand.h
        connections/canconconst.h
        connections/canbus.cpp connections/canbus.h
        utils/lfqueue.h
    )
    target_include_directories(SavvyCAN_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/mqtt
        ${CMAKE_CURRENT_SOURCE_DIR}/utils
        ${CMAKE_CURRENT_SOURCE_DIR}/bus_protocols
        ${CMAKE_CURRENT_SOURCE_DIR}/connections
    )
    target_link_libraries(SavvyCAN_tests PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::SerialBus
        Qt6::Widgets
        Qt6::Test
    )
    set_debug_sanitizer_options(SavvyCAN_tests)

    # MCP (AI agent access) tests: protocol, HTTP parsing and the live frame recorder. No GUI needed.
    qt_add_executable(SavvyCAN_mcp_tests
        test/tst_mcp.cpp
        mcp/mcpdispatcher.cpp mcp/mcpdispatcher.h
        mcp/mcpfiles.cpp mcp/mcpfiles.h
        mcp/mcpframematch.cpp mcp/mcpframematch.h
        mcp/mcphttp.cpp mcp/mcphttp.h
        mcp/mcpframetap.cpp mcp/mcpframetap.h
        mcp/mcptransmit.cpp mcp/mcptransmit.h
        can_structs.cpp can_structs.h
    )
    target_include_directories(SavvyCAN_mcp_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(SavvyCAN_mcp_tests PRIVATE
        Qt6::Core
        Qt6::SerialBus
        Qt6::Test
    )
    set_debug_sanitizer_options(SavvyCAN_mcp_tests)
    install(TARGETS SavvyCAN_tests
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()
