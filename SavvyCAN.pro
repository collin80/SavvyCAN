#-------------------------------------------------
#
# Project created by QtCreator 2015-04-25T22:57:44
#
#-------------------------------------------------

!versionAtLeast(QT_VERSION, 6.5.0) {
    error("Current version of Qt ($${QT_VERSION}) is too old, this project requires Qt 6.5 or newer")
}

QT = core gui printsupport qml serialbus serialport widgets help network opengl dbus

CONFIG(release, debug|release):DEFINES += QT_NO_DEBUG_OUTPUT

CONFIG += c++17
CONFIG += NO_UNIT_TESTS

DEFINES += QCUSTOMPLOT_USE_OPENGL

TARGET = SavvyCAN
TEMPLATE = app

QMAKE_INFO_PLIST = Info.plist.template
ICON = icons/SavvyIcon.icns

SOURCES += main.cpp\
    themewatcher.cpp \
    plottheme.cpp \
    canbridgewindow.cpp \
    connections/canlogserver.cpp \
    connections/canserver.cpp \
    connections/picoflexray.cpp \
    connections/picoflexrayparser.cpp \
    connections/piflexconfigdialog.cpp \
    connections/lawicel_serial.cpp \
    connections/mqtt_bus.cpp \
    dbc/dbcnodeduplicateeditor.cpp \
    framesenderobject.cpp \
    mqtt/qmqtt_client.cpp \
    mqtt/qmqtt_client_p.cpp \
    mqtt/qmqtt_frame.cpp \
    mqtt/qmqtt_message.cpp \
    mqtt/qmqtt_network.cpp \
    mqtt/qmqtt_router.cpp \
    mqtt/qmqtt_routesubscription.cpp \
    mqtt/qmqtt_socket.cpp \
    mqtt/qmqtt_ssl_socket.cpp \
    mqtt/qmqtt_timer.cpp \
    mqtt/qmqtt_websocket.cpp \
    mqtt/qmqtt_websocketiodevice.cpp \
    qcpaxistickerhex.cpp \
    re/dbccomparatorwindow.cpp \
    mainwindow.cpp \
    canframemodel.cpp \
    simplecrypt.cpp \
    triggerdialog.cpp \
    utility.cpp \
    qcustomplot.cpp \
    frameplaybackwindow.cpp \
    candatagrid.cpp \
    framesenderwindow.cpp \
    framefileio.cpp \
    lognotes.cpp \
    lognotesdialog.cpp \
    lognotespanel.cpp \
    markerpresets.cpp \
    markerpresetsdialog.cpp \
    mcp/mcpactivitywindow.cpp \
    mcp/mcpdispatcher.cpp \
    mcp/mcpfiles.cpp \
    mcp/mcpframematch.cpp \
    mcp/mcpframetap.cpp \
    mcp/mcphttp.cpp \
    mcp/mcpserver.cpp \
    mcp/mcptools.cpp \
    mcp/mcptools_control.cpp \
    mcp/mcptools_dbc.cpp \
    mcp/mcptools_transmit.cpp \
    mcp/mcptools_wait.cpp \
    mcp/mcptransmit.cpp \
    windowfit.cpp \
    shortcutcheck.cpp \
    github/githubaccountdialog.cpp \
    github/githubbrowserdialog.cpp \
    github/githubcache.cpp \
    github/githubclient.cpp \
    github/githubdeviceflow.cpp \
    github/githubsettings.cpp \
    mainsettingsdialog.cpp \
    scriptingwindow.cpp \
    scriptcontainer.cpp \
    canfilter.cpp \
    can_structs.cpp \
    motorcontrollerconfigwindow.cpp \
    connections/canconnection.cpp \
    connections/serialbusconnection.cpp \
    connections/canconfactory.cpp \
    connections/gvretserial.cpp \
    connections/socketcand.cpp \
    connections/canconmanager.cpp \
    re/sniffer/snifferitem.cpp \
    re/sniffer/sniffermodel.cpp \
    re/sniffer/snifferwindow.cpp \
    dbc/dbcmessageeditor.cpp \
    dbc/dbc_classes.cpp \
    dbc/dbc_encode.cpp \
    dbc/signalvaluesdialog.cpp \
    dbc/dbchandler.cpp \
    dbc/dbcloadsavewindow.cpp \
    dbc/dbcmaineditor.cpp \
    dbc/dbcnodeeditor.cpp \
    dbc/dbcsignaleditor.cpp \
    dbc/dbcnoderebaseeditor.cpp \
    re/discretestatewindow.cpp \
    re/filecomparatorwindow.cpp \
    re/flexrayscheduleanalysis.cpp \
    re/flexrayschedulewindow.cpp \
    re/flexrayslotcyclemodel.cpp \
    re/flowviewwindow.cpp \
    re/frameinfowindow.cpp \
    re/fuzzingwindow.cpp \
    re/isotp_interpreterwindow.cpp \
    re/rangestatewindow.cpp \
    re/udsscanwindow.cpp \
    re/obd2window.cpp \
    dashboard/dashboardcanvas.cpp \
    dashboard/dashboardwindow.cpp \
    dashboard/dashdtc.cpp \
    dashboard/dashevents.cpp \
    dashboard/dashsender.cpp \
    dashboard/dashcontrols.cpp \
    dashboard/dashtriggerdialog.cpp \
    dashboard/dtctracker.cpp \
    bus_protocols/dtc_decode.cpp \
    bus_protocols/obd2_pollset.cpp \
    dashboard/dashexpr.cpp \
    dashboard/dashgauges.cpp \
    dashboard/dashgraph.cpp \
    dashboard/dashlayout.cpp \
    dashboard/dashpanels.cpp \
    dashboard/dashre.cpp \
    dashboard/dashanalysis.cpp \
    dashboard/dashextras.cpp \
    dashboard/messagepickerdialog.cpp \
    dashboard/dashwidget.cpp \
    dashboard/dashwidgetdialog.cpp \
    dashboard/deriveddialog.cpp \
    dashboard/dashimport.cpp \
    dashboard/pastelayoutdialog.cpp \
    dashboard/pollsetdialog.cpp \
    dashboard/dashpollset.cpp \
    dashboard/signalhub.cpp \
    dashboard/frametimeline.cpp \
    dashboard/timescrubber.cpp \
    dashboard/signalpickerdialog.cpp \
    dashboard/signalref.cpp \
    connections/canbus.cpp \
    connections/canconnectionmodel.cpp \
    connections/connectionwindow.cpp \
    re/graphingwindow.cpp \
    re/newgraphdialog.cpp \
    bisectwindow.cpp \
    signalviewerwindow.cpp \
    bus_protocols/isotp_handler.cpp \
    bus_protocols/j1939_handler.cpp \
    bus_protocols/obd2_pids.cpp \
    bus_protocols/obd2_poller.cpp \
    bus_protocols/obd2_dbc.cpp \
    bus_protocols/uds_handler.cpp \
    bus_protocols/handler_factory.cpp \
    jsedit.cpp \
    frameplaybackobject.cpp \
    helpwindow.cpp \
    blfhandler.cpp \
    re/sniffer/SnifferDelegate.cpp \
    connections/newconnectiondialog.cpp \
    connections/devicescanner.cpp \
    re/temporalgraphwindow.cpp \
    re/udsfirmwareuploaderwindow.cpp \
    filterutility.cpp \
    pcaplite.cpp \
    croplogdialog.cpp \
    re/searchwindow.cpp

HEADERS  += mainwindow.h \
    can_structs.h \
    canbridgewindow.h \
    canframemodel.h \
    connections/canlogserver.h \
    connections/canserver.h \
    connections/picoflexray.h \
    connections/picoflexrayparser.h \
    connections/piflexconfigdialog.h \
    connections/lawicel_serial.h \
    connections/socketcand.h \
    connections/mqtt_bus.h \
    dbc/dbcnodeduplicateeditor.h \
    dbc/dbcnoderebaseeditor.h \
    framesenderobject.h \
    mqtt/qmqtt.h \
    mqtt/qmqtt_client.h \
    mqtt/qmqtt_client_p.h \
    mqtt/qmqtt_frame.h \
    mqtt/qmqtt_global.h \
    mqtt/qmqtt_message.h \
    mqtt/qmqtt_message_p.h \
    mqtt/qmqtt_network_p.h \
    mqtt/qmqtt_networkinterface.h \
    mqtt/qmqtt_routedmessage.h \
    mqtt/qmqtt_router.h \
    mqtt/qmqtt_routesubscription.h \
    mqtt/qmqtt_socket_p.h \
    mqtt/qmqtt_socketinterface.h \
    mqtt/qmqtt_ssl_socket_p.h \
    mqtt/qmqtt_timer_p.h \
    mqtt/qmqtt_timerinterface.h \
    mqtt/qmqtt_websocket_p.h \
    mqtt/qmqtt_websocketiodevice_p.h \
    qcpaxistickerhex.h \
    re/dbccomparatorwindow.h \
    simplecrypt.h \
    triggerdialog.h \
    utility.h \
    themewatcher.h \
    plottheme.h \
    qcustomplot.h \
    frameplaybackwindow.h \
    candatagrid.h \
    framesenderwindow.h \
    can_trigger_structs.h \
    framefileio.h \
    lognotes.h \
    lognotesdialog.h \
    lognotespanel.h \
    markerpresets.h \
    markerpresetsdialog.h \
    mcp/mcpactivitywindow.h \
    mcp/mcpdispatcher.h \
    mcp/mcpfiles.h \
    mcp/mcpframematch.h \
    mcp/mcpframetap.h \
    mcp/mcphost.h \
    mcp/mcphttp.h \
    mcp/mcpserver.h \
    mcp/mcptools.h \
    mcp/mcptransmit.h \
    windowfit.h \
    shortcutcheck.h \
    github/githubaccountdialog.h \
    github/githubbrowserdialog.h \
    github/githubcache.h \
    github/githubclient.h \
    github/githubdeviceflow.h \
    github/githubhelp.h \
    github/githubsettings.h \
    config.h \
    mainsettingsdialog.h \
    scriptingwindow.h \
    scriptcontainer.h \
    canfilter.h \
    utils/HexSpinBox.h \
    utils/lfqueue.h \
    motorcontrollerconfigwindow.h \
    connections/canconnection.h \
    connections/serialbusconnection.h \
    connections/canconconst.h \
    connections/canconfactory.h \
    connections/gvretserial.h \
    connections/canconmanager.h \
    re/sniffer/snifferitem.h \
    re/sniffer/sniffermodel.h \
    re/sniffer/snifferwindow.h \
    dbc/dbc_classes.h \
    dbc/dbc_encode.h \
    dbc/signalvaluesdialog.h \
    dbc/dbchandler.h \
    dbc/dbcloadsavewindow.h \
    dbc/dbcmaineditor.h \
    dbc/dbcsignaleditor.h \
    dbc/dbcmessageeditor.h \
    dbc/dbcnodeeditor.h \
    re/discretestatewindow.h \
    re/filecomparatorwindow.h \
    re/flexrayscheduleanalysis.h \
    re/flexrayschedulewindow.h \
    re/flexrayslotcyclemodel.h \
    re/flowviewwindow.h \
    re/frameinfowindow.h \
    re/fuzzingwindow.h \
    re/isotp_interpreterwindow.h \
    re/rangestatewindow.h \
    re/udsscanwindow.h \
    re/obd2window.h \
    dashboard/dashboardcanvas.h \
    dashboard/dashboardwindow.h \
    dashboard/dashdtc.h \
    dashboard/dashevents.h \
    dashboard/dashsender.h \
    dashboard/dashcontrols.h \
    dashboard/dashtriggerdialog.h \
    dashboard/dtctracker.h \
    dashboard/pollerlink.h \
    bus_protocols/dtc_decode.h \
    bus_protocols/obd2_pollset.h \
    dashboard/dashexpr.h \
    dashboard/dashgauges.h \
    dashboard/dashgraph.h \
    dashboard/dashlayout.h \
    dashboard/dashpanels.h \
    dashboard/dashre.h \
    dashboard/dashanalysis.h \
    dashboard/dashextras.h \
    dashboard/messagepickerdialog.h \
    dashboard/dashwidget.h \
    dashboard/dashwidgetdialog.h \
    dashboard/deriveddialog.h \
    dashboard/dashimport.h \
    dashboard/pastelayoutdialog.h \
    dashboard/pollsetdialog.h \
    dashboard/dashpollset.h \
    dashboard/signalhub.h \
    dashboard/frametimeline.h \
    dashboard/timescrubber.h \
    dashboard/signalpickerdialog.h \
    dashboard/signalref.h \
    connections/canbus.h \
    connections/canconnectionmodel.h \
    connections/connectionwindow.h \
    re/graphingwindow.h \
    re/newgraphdialog.h \
    bisectwindow.h \
    signalviewerwindow.h \
    bus_protocols/isotp_handler.h \
    bus_protocols/j1939_handler.h \
    bus_protocols/obd2_pids.h \
    bus_protocols/obd2_poller.h \
    bus_protocols/obd2_dbc.h \
    bus_protocols/uds_handler.h \
    bus_protocols/handler_factory.h \
    bus_protocols/isotp_message.h \
    jsedit.h \
    frameplaybackobject.h \
    helpwindow.h \
    blfhandler.h \
    re/sniffer/SnifferDelegate.h \
    connections/newconnectiondialog.h \
    connections/devicescanner.h \
    re/temporalgraphwindow.h \
    re/udsfirmwareuploaderwindow.h \
    filterutility.h \
    pcaplite.h \
    croplogdialog.h \
    re/searchwindow.h

FORMS    += ui/candatagrid.ui \
    triggerdialog.ui \
    ui/canbridgewindow.ui \
    ui/dbcnodeduplicateeditor.ui \
    ui/dbccomparatorwindow.ui \
    ui/dbcmessageeditor.ui \
    ui/connectionwindow.ui \
    ui/dbcloadsavewindow.ui \
    ui/dbcmaineditor.ui \
    ui/dbcnoderebaseeditor.ui \
    ui/dbcsignaleditor.ui \
    ui/dbcnodeeditor.ui \
    ui/discretestatewindow.ui \
    ui/filecomparatorwindow.ui \
    ui/flexrayschedulewindow.ui \
    ui/flowviewwindow.ui \
    ui/frameinfowindow.ui \
    ui/frameplaybackwindow.ui \
    ui/framesenderwindow.ui \
    ui/fuzzingwindow.ui \
    ui/graphingwindow.ui \
    ui/isotp_interpreterwindow.ui \
    ui/mainsettingsdialog.ui \
    ui/mainwindow.ui \
    ui/motorcontrollerconfigwindow.ui \
    ui/newgraphdialog.ui \
    ui/rangestatewindow.ui \
    ui/scriptingwindow.ui \
    ui/snifferwindow.ui \
    ui/udsscanwindow.ui \
    ui/bisectwindow.ui \
    ui/signalviewerwindow.ui \
    ui/helpwindow.ui \
    ui/newconnectiondialog.ui \
    ui/temporalgraphwindow.ui \
    ui/udsfirmwareuploaderwindow.ui \
    ui/searchwindow.ui
    
RESOURCES += \
    icons.qrc \
    images.qrc

win32-msvc* {
   LIBS += opengl32.lib
}

# libusb-1.0 for the pico-flexray connection (optional: without it SavvyCAN builds without pico-flexray support)
packagesExist(libusb-1.0) {
   CONFIG += link_pkgconfig
   PKGCONFIG += libusb-1.0
   DEFINES += HAVE_LIBUSB
}

win32-g++ {
   LIBS += libopengl32
}

# gs_usb (candleLight) backend — Windows only. Ports collin80/SavvyCAN#835 by BennyEvans.
# The LGPLv3 candle_api WinUSB driver source (libs/candle_api/src, LICENSE + README in
# libs/candle_api/) is compiled in here; it depends only on Windows SDK libs. GPLv3 + LGPL
# is license-compatible. NOTE: the CMake build (used by CI) instead builds candle_api as a
# separate dynamically-linked DLL — see CMakeLists.txt.
win32 {
   DEFINES += GS_USB_DRIVER_ENABLED CANDLE_API_LIBRARY UNICODE NTDDI_VERSION=NTDDI_VISTA _WIN32_WINNT=_WIN32_WINNT_VISTA
   SOURCES += connections/gs_usb_driver/gs_usb.cpp \
              connections/gs_usb_driver/gs_usb_reader.cpp \
              libs/candle_api/src/candle.c \
              libs/candle_api/src/candle_ctrl_req.c
   HEADERS += connections/gs_usb_driver/gs_usb.h \
              connections/gs_usb_driver/gs_usb_reader.h \
              connections/gs_usb_driver/gs_usb_definitions.h \
              connections/gs_usb_driver/gs_usb_functions.h
   LIBS += -lSetupApi -lwinusb -lOle32
}

unix {
   isEmpty(PREFIX) {
      PREFIX=/usr/local
   }
   target.path = $$PREFIX/bin
   shortcutfiles.files=SavvyCAN.desktop
   shortcutfiles.path = $$PREFIX/share/applications
   INSTALLS += shortcutfiles
   DISTFILES += SavvyCAN.desktop
}

windows {
RC_ICONS=icons/SavvyIcon.ico
}

examplefiles.files=examples
examplefiles.path = $$PREFIX/share/savvycan/examples
INSTALLS += examplefiles

iconfiles.files=icons
iconfiles.path = $$PREFIX/share
INSTALLS += iconfiles

helpfiles.files=help/*
helpfiles.path = $$PREFIX/share/savvycan/help
INSTALLS += helpfiles

INSTALLS += target

# undocumented magic to avoid relative filenames in temporary makefiles
QMAKE_PROJECT_DEPTH = 0

TRANSLATIONS += \
    translations/SavvyCAN_de.ts \
    translations/SavvyCAN_en.ts \
    translations/SavvyCAN_pt_BR.ts \
    translations/SavvyCAN_tr.ts

qt_standard_translations.prefix = /translations
qt_standard_translations.base = $$[QT_INSTALL_TRANSLATIONS]
for(language, $$list(de tr pt_BR)) {
    translation_file = $$[QT_INSTALL_TRANSLATIONS]/qtbase_$${language}.qm
    exists($$translation_file) {
        qt_standard_translations.files += $$translation_file
    } else {
        warning("Qt standard translation not found: $$translation_file")
    }
}
!isEmpty(qt_standard_translations.files): RESOURCES += qt_standard_translations

DISTFILES += \
    translations/pt_BR.qph

