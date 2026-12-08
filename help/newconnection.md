Adding a new connection
========================

![New Connection](./images/NewConnection.png)

At the moment it is possible to use any QT SerialBus compatible device and any GVRET compatible device in any of the supported operating systems. SerialBus supports socketcan on linux, passthrough on Linux and Windows 32 bit, Vector, PeakCAN, and TinyCAN on supported OS's, and CANsub on Windows and Linux.

At this time GVRET compatible devices are: EVTVDue, EVTV CANDue (1.3/2/2.1/2.2), 
Teensy 3.1-3.6, Macchina M2, Macchina A0, EVTV ESP32 Due.

You can also use a variety of network based connections to gain access to remote capture hardware.


Connecting To GVRET Devices
==============================

SavvyCAN is able to connect to GVRET compatible devices to capture new traffic. These 
devices will present as serial ports on the connected PC. To connect to a dongle select "Serial Connection." This will bring up a list of serial ports on the machine. Select the proper one and then press "Create New Connection". This will close the window and bring you back to the connection manager window. If connection succeeds the status will show "Connected" for your newly set up device.

You can also connect to some GVRET devices over the network (A0, EVTV ESP32Due). These devices broadcast their address. Once you've selected "Network Connection (GVRET)" you should see a list of IP addresses that appear to have GVRET devices on them. You can also manually enter the proper IP address but if the device did not automatically register itself it is unlikely to work with a manual entry either.


Timestamps: a GVRET device stamps each frame with its own microsecond clock, and SavvyCAN puts that on the same clock as the frames it sends. The device's timing is kept, with three things taken care of:
* the device's clock wraps every 71.6 minutes, and long captures carry on through it;
* a frame with a garbled timestamp (as a misread serial stream can give) is stamped with the time it came in;
* if the device's clock jumps, or the device starts again, SavvyCAN notices within half a second and follows it. Until then, frames are stamped with the time they came in.

SavvyCAN asks the device for its time once, when it connects, and takes only the reply that comes within 2 seconds. The GVRET protocol has no framing, so after a garbled stretch of the serial stream, frame data can read like a time reply; that's ignored rather than taken as the device's time.


Connecting to QT SerialBus Compatible Devices
=============================================

SavvyCAN can also connect to a wide variety of CAN hardware through the built-in QT
SerialBus drivers. These drivers vary by operating system but support socketcan on LINUX
and Vector tools on both LINUX and Windows. When you select "QT SerialBus Devices" you will
get a list of device types supported. Select a device type and for most devices you should see
the Port list fill out with all registered and valid ports for that driver. Socketcan devices, for
instance, are automatically detected now. Then push "Create New Connection" and you should 
see the new connection in the table on the left of the window. Note that SocketCAN devices 
don't support changing the baud rate within a program. You must do this when you set up 
the connection via console commands. This is outside the scope of this documentation. 
Consult the SocketCAN documentation for details on configuring such devices.

For CAN FD, tick "CAN FD" and pick the data phase rate before creating the connection (both can also be
changed later in the bus settings of the connection window). The CAN speed and data rate are passed to
the driver; drivers that set bit rates themselves (e.g. PEAK) use them, while for SocketCAN they are set
with "ip link" (e.g. `ip link set can0 type can bitrate 500000 dbitrate 2000000 fd on`) and only the CAN FD
setting matters. A virtual SocketCAN interface can carry CAN FD frames too: `ip link set vcan0 mtu 72`.
Received CAN FD frames show "D" in the Type column of the main frame list, "DB" with bit rate switching.

QT also includes a "virtualcan" device type. You can use this to create a bus that will loop back anything you send to it. This is useful for testing without needing to connect any devices or load any log files.

Connecting to a pico-flexray (FlexRay)
======================================

[pico-flexray](https://github.com/dynm/pico-flexray) is a Raspberry Pi Pico based FlexRay capture and man-in-the-middle board. Select "pico-flexray (FlexRay, USB)". The port list shows the serial numbers of the connected boards (they start with "picoflex"); leave it empty to use the first one found. The board appears as a Panda (USB VID 0x3801, PID 0xddcc).

- **Windows:** the board needs the WinUSB driver. Install it once with [Zadig](https://zadig.akeo.ie/): Options > List All Devices, pick the "panda" device (interface 0), choose WinUSB and press Install Driver.
- **Linux:** the user needs access to the USB device, e.g. a udev rule such as `SUBSYSTEM=="usb", ATTR{idVendor}=="3801", ATTR{idProduct}=="ddcc", MODE="0666"`.
- The option is greyed out if SavvyCAN was built without libusb-1.0.

Captured frames go to bus 0 (FR1) and bus 1 (FR2) of the connection and show "F" in the Type column. The ID is the FlexRay slot ID; the slot ID and the cycle count (0-63) also have their own **Slot** and **Cycle** columns (blank for non-FlexRay frames). The data shown is the FlexRay payload (up to 254 bytes); the cycle count is kept as a separate field, not a data byte, so the reverse-engineering tools don't count it as payload. DBC decoding still multiplexes on the cycle count: SavvyCAN rebuilds the "cycle count byte then payload" layout for the decoder, so the FlexRay DBC files used with pico-flexray (for example its `dbc/lateral.dbc`), which multiplex on the cycle count in byte 0, decode the frames unchanged. Null frames are kept and show "FN" in the Type column; they carry no valid data, so they aren't decoded with a DBC or graphed. Frames the board found a payload CRC error in show "F!".

Timestamps: with firmware that supports record format 2 (see the pico-flexray README), SavvyCAN asks for it when it connects, and each frame is stamped with the board's own microsecond clock at the end of the frame, mapped onto SavvyCAN's clock. Frame-to-frame timing is then the board's, good enough to see the slot schedule. With stock firmware, frames are stamped by the PC when each USB transfer arrives, so frames that arrive together share a timestamp. The debug console says which one you have.

FlexRay frames are saved in SavvyCAN's native CSV format with "FR" in the flags column after the data. The Frame Info window's per-byte statistics cover the first 8 bytes and Flow View shows the first 64 bytes of longer frames.

Connecting to gs_usb (candleLight) devices
==========================================

On Windows, SavvyCAN can connect to **gs_usb / candleLight** devices — CANable, CANtact, CAN Bus Debugger and similar — over their native USB protocol (no serial/slcan layer). They are detected automatically (they appear in the "Detected devices" list), or you can pick "gs_usb (candleLight: CANable, CANtact, ...)" under Manual setup. The Port list shows the connected gs_usb devices and the CAN speed list is read from each device's own supported bit-timings (e.g. "500000 (SP: 87.6%)").

- **Windows only:** the backend links the LGPL `candle_api.dll`, which is shipped next to `SavvyCAN.exe`. The gs_usb option is hidden on other platforms (on Linux, gs_usb is a SocketCAN kernel driver — use "QT SerialBus Devices" there).
- **Driver:** the device must present the **gs_usb WinUSB interface** (GUID `c15b4308-04d3-11e6-b3ea-6057189e6443`). candleLight firmware installs this automatically. If the device was previously set up with a *generic* WinUSB driver (e.g. via Zadig) it won't be found — reinstall so Windows binds the gs_usb interface, or add that interface GUID to the device.
- **Speed:** the bit rate is chosen from the device's supported timings at connect time and can be changed later in the connection window's bus settings.
- Received frames show "C" (classic CAN) in the Type column. Firmware that only advertises classic CAN will reject outgoing frames longer than 8 bytes.

Connecting to Socketcand
========================

This is a LINUX only solution which allows one to connect to a socketcan device that is registered on the local network. You can also set up SSH tunnels or VPN to expand the reach over the internet. It should fill out a list of any available socketcand interfaces. Setting up socketcand is outside the scope of this help file but may your GoogleFu be strong.

Connecting over MQTT
====================

Lastly, it is possible to connect to an MQTT broker to send and receive CAN traffic over the internet. This is much like socketcand but more cross platform and also supports easy broadcasting. For instance, for capture the flag events, it would be possible to connect the device over MQTT and have multiple participants and/or watchers all connected at once. Connection to the MQTT broker is set up in the main SavvyCAN preferences. In this window you merely select the topic name to subscribe to. There is currently no automatic way to list these topics so you will need to know the topic to subscribe to ahead of time. It should be noted that the bidirectional nature of this interface means that everyone is on equal footing. You can create an MQTT interface that others can connect to or you can connect to a topic that is currently being sent to from elsewhere and get the traffic. Additionally, the SavvyCAN source code at GitHub has a python script which can be used to connect a socketcan interface to MQTT. You can use this script on a remote system to connect it to the internet so that you can run SavvyCAN somewhere apart from the device under test.
