# SavvyCAN dashboard layout format (`.sdash`)

A SavvyCAN dashboard is saved as a `.sdash` file: JSON that describes pages of widgets placed on a grid, each widget
showing DBC signals. This document is for people and for AIs (Claude, ChatGPT, a local model) writing such files.

- The JSON Schema is [`sdash.schema.json`](sdash.schema.json) (draft 2020-12).
- Complete examples are in [`sdash-examples/`](sdash-examples/). Between them they use every widget type.
- In SavvyCAN, **Dashboard > Copy Signal List for AI** copies the loaded DBC files' signals as compact text with a
  pointer to this page, and **Paste Layout...** (Dashboard menu, or Options in the dashboard window) reads a layout
  back, repairs what it can and reports what it changed before applying it.

## Quick rules for writing a layout

1. The top level is `{"format": "savvycan-dashboard", "version": 1, "pages": [...]}`.
2. A page is `{"name": "...", "columns": 12, "widgets": [...]}`. Twelve columns is the default and works well.
3. A widget is `{"type": "...", "x": 0, "y": 0, "w": 3, "h": 2, "title": "...", "signals": [...]}` plus the settings
   of its type, **directly in the widget object** (not in a nested object).
4. `x`, `y`, `w`, `h` are whole grid cells. `x + w` must not exceed the page's `columns`. Rows are unlimited.
   **No two widgets may overlap.** Lay widgets out row by row.
5. A signal is `{"file": "ev.dbc", "message": "BMS_Status", "signal": "Pack_V"}`, with the names exactly as in the
   signal list. A derived signal is `{"derived": "Power"}`.
6. Use only the widget types and setting keys listed below. Leave settings out to get their defaults.
7. Controls (`button`, `toggle`, `slider`, `numberbox`, `periodic`) send frames on the bus. Add them only when asked,
   and give their signals a `bus`. SavvyCAN never arms them on loading: the user does that.
8. Output plain JSON: no comments, no trailing commas.

## A minimal file

```json
{
  "format": "savvycan-dashboard",
  "version": 1,
  "pages": [
    {
      "name": "Main",
      "columns": 12,
      "widgets": [
        {"type": "gauge", "x": 0, "y": 0, "w": 3, "h": 3, "title": "Engine speed",
         "signals": [{"file": "engine.dbc", "message": "ENGINE", "signal": "RPM"}],
         "min": 0, "max": 8000},
        {"type": "value", "x": 3, "y": 0, "w": 3, "h": 2,
         "signals": [{"file": "engine.dbc", "message": "VEHICLE", "signal": "Speed"}]}
      ]
    }
  ]
}
```

## Top level

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `format` | string | required | Always `"savvycan-dashboard"`. |
| `version` | integer | required | Always `1`. A file with a higher version is refused by Open (Paste Layout reads it anyway). |
| `pages` | array of pages | one empty page | The pages, shown as tabs, in order. |
| `derived` | array | none | Derived signals: values worked out by formula. See [Derived signals](#derived-signals). |
| `triggers` | array | none | Conditions and what to do when they come true. See [Triggers](#triggers). |
| `dtc` | object | defaults | Where DTC lists read trouble codes. See [DTC settings](#dtc-settings). |
| `obd2` | object | none | What the OBD-II Poller should poll for this dashboard, offered when the file opens. See [OBD-II polling](#obd-ii-polling). |
| `dbcFiles` | array of strings | none | The DBC files the signals come from. SavvyCAN writes it on save to name missing files; it is not needed when writing a layout. |

Any other key is kept as it is when SavvyCAN loads and saves the file, but does nothing.

## Pages and the grid

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `name` | string | `"Page N"` | The tab's name. Triggers switch pages by this name. |
| `columns` | integer 1-48 | 12 | How many columns the grid has. Cells stretch with the window. |
| `widgets` | array of widgets | empty | The widgets on the page. |

The grid has `columns` columns and as many rows as needed. A widget covers the cells from (`x`, `y`) to
(`x + w - 1`, `y + h - 1`); (0, 0) is the top left. Cells are roughly square on a typical window, so a widget 3 wide
and 3 high is a square dial. Leave no overlaps: SavvyCAN's Open keeps widgets where the file puts them, and
overlapping widgets draw over each other until moved (Paste Layout moves them for you).

## Widgets

Every widget has these keys:

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `type` | string | `"value"` | One of the types below. |
| `x`, `y` | integer ≥ 0 | 0 | The top left cell. |
| `w`, `h` | integer ≥ 1 | 3, 2 | Size in cells. Each type has a default size, listed with it below. |
| `title` | string | the signal's name | Shown at the top. |
| `signals` | array of signal references | empty | What it shows. Most types take one; see each type. |
| `staleMs` | integer 0-600000 | 2000 | Greyed out ("stale") when no new value has come for this long. 0: never. |

Then the settings of its type, in the same object. A key a type doesn't read is kept but ignored.

### Signal references

A DBC signal:

```json
{"file": "ev_bms.dbc", "message": "BMS_Pack", "signal": "Pack_V", "bus": -1}
```

| Key | Meaning |
| --- | --- |
| `file` | The DBC file name with its extension, as the DBC File Manager lists it (no folder). |
| `message` | The message name. Case is ignored. |
| `signal` | The signal name, in its exact case. |
| `bus` | Optional, default -1: decode frames from whatever bus the DBC file is attached to. 0 and up: only frames from that bus. A control sends on this bus, so give controls a bus of 0 or more. |

A derived signal (see [Derived signals](#derived-signals)): `{"derived": "Power"}`.

Paste Layout also accepts a bare name, `"Pack_V"`, a `"Message.Signal"` string, or an object without `file` and
`message`, and fills them in when the name is found in exactly one place. Written to a file, references always have
all three names.

### Message references

The raw message and message rate widgets look at a message by ID rather than at a signal:

```json
"message": {"id": 416, "bus": 0}
```

`id` is a JSON number in **decimal** (0x1A0 is 416; 29-bit IDs go up to 536870911). `bus` -1 means any bus.

### Colours and zones

Colours are strings: `"#rrggbb"`, `"#aarrggbb"`, or an SVG colour name such as `"red"` or `"orange"`.

`zones` is a list of value ranges, each with a colour:

```json
"zones": [
  {"from": 0, "to": 15, "colour": "#d03030"},
  {"from": 15, "to": 30, "colour": "#e0a020"}
]
```

Both ends are included; where zones overlap the later one wins. The spelling is `colour`. A value, gauge, bar and
cell grid colour the value by its zone; a gauge and compass draw the zones on the dial; an indicator lights in the
zone's colour and stays dark outside every zone (for one value of a value table make `from` and `to` the same, for
example `3` to `3` for `"Drive"`); a timeline and histogram colour bands and bars.

### Settings shared by many types

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals` | integer -1 to 6 | -1 | Decimal places. -1 works them out from the DBC factor and offset (3 for floating point signals). |
| `showUnit` | boolean | true | Show the unit after the number. |
| `unit` | string | the DBC's | A unit to show instead of the DBC's. |
| `zones` | array | none | Colour zones, above. |
| `min`, `max` | numbers | the DBC's range | The range of a dial, bar, graph axis, cell bars or a control. Give both or neither; `max` must be greater than `min`. Without them the DBC's minimum and maximum are used, or what the signal's bits can hold when the DBC leaves both at 0. A graph without them fits its axis to the lines. |
| `seconds` | integer 1-3600 | per type | The time span shown or summarised. |

## Widget types

The types, in the order of SavvyCAN's Add menu. "Default size" is what SavvyCAN gives a new one (w × h).

### `value`

One signal as a large number with its unit (or its value-table name, such as `Drive`).
Signals: 1. Default size 3 × 2.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones` | | | Shared settings. |
| `sparkline` | boolean | false | A small line of the last `seconds` under the number. |
| `seconds` | integer 1-3600 | 30 | The sparkline's span. |

### `gauge`

A round dial with a needle, ticks and the number underneath. Up to 3 signals: the second and third are extra
needles (orange, blue) on the first one's range. Default size 3 × 3.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones`, `min`, `max` | | | Shared settings. |
| `smooth` | boolean | true | The needle eases to each new value. |
| `sweep` | integer 90-330 | 240 | How far round the dial goes, in degrees. 180 is a half circle. |

### `bar`

A bar filled up to the value, with the number beside it. A range from below zero to above it fills from zero.
Signals: 1. Default size 4 × 2.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones`, `min`, `max` | | | Shared settings. |
| `smooth` | boolean | true | The bar eases to each new value. |
| `orientation` | `"horizontal"` or `"vertical"` | `"horizontal"` | Which way it fills. |

### `indicator`

A lamp for switches, states and warnings. Without zones it lights whenever the value isn't 0; with zones it lights
in the colour of the zone the value is in. Signals: 1. Default size 2 × 2.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones` | | | Shared settings. |
| `litColour` | colour | `"#2eb84b"` | The lamp's colour when lit without zones. |
| `showValue` | boolean | true | The value as text under the lamp. |

### `graph`

One or more signals over time, a line each, with each signal's current value in the legend.
Signals: 1 or more. Default size 6 × 3.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `min`, `max` | | | Shared settings (`min`/`max`: the vertical axis; fitted without them). |
| `seconds` | integer 1-3600 | 30 | How many seconds the graph spans, ending at the newest frame. |

### `stats`

One signal's value with its lowest, average and highest over a span. Signals: 1. Default size 3 × 3.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones` | | | Shared settings. |
| `seconds` | integer 1-3600 | 60 | The span covered. |

### `table`

Many signals as rows of name and value. Signals: 1 or more. Default size 4 × 4.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones` | | | Shared settings. |

### `dtclist`

The diagnostic trouble codes the ECUs report (OBD-II, UDS, KWP2000, J1939), read passively from replies on the bus.
Signals: none. Default size 8 × 4.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `presentOnly` | boolean | false | List only codes still present. |
| `dtcSource` | `"all"`, `"obd"`, `"uds"`, `"kwp"`, `"j1939"`, `"broadcast"` | `"all"` | Which kinds of codes. `"broadcast"`: the codes of the messages named in the DTC settings' `broadcast`. |

### `eventlog`

What happened, newest first: triggers acting, DTCs appearing and going, frames the controls sent.
Signals: none. Default size 6 × 4.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `triggerEvents` | boolean | true | List triggers acting. |
| `dtcEvents` | boolean | true | List DTCs appearing and going. |
| `controlEvents` | boolean | true | List frames sent by controls, and arming. |

### `rawmessage`

A message's latest bytes as a grid of bits or as hex; bits that change light up and fade. Loaded DBC signals in the
message are outlined over the bits. Signals: none; it needs `message`. Default size 6 × 4.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `message` | message reference | required | The message to show. |
| `view` | `"bits"` or `"hex"` | `"bits"` | Bits grid or hex bytes. |
| `fadeMs` | integer 0-10000 | 1500 | How long a changed bit stays lit. 0: off. |
| `bitOrder` | `"msb"` or `"lsb"` | `"msb"` | Bit 7 or bit 0 on the left. |

### `msgrate`

How often a message comes: frames per second, period, jitter, longest gap, and MISSING when it stops.
Signals: none; it needs `message`. Default size 3 × 3.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `message` | message reference | required | The message to watch. |
| `decimals` | integer -1 to 6 | -1 | Shared setting. |
| `seconds` | integer 1-3600 | 10 | The span the figures cover. |
| `missingPeriods` | integer 1-100 | 3 | MISSING after this many periods without a frame. |
| `expectedMs` | integer 0-3600000 | 0 | The expected period in ms. 0: the average seen. |

### `flags`

Status and fault words as small lamps. One signal of several bits: a lamp per bit, bit 0 first. Several signals: a
lamp each, lit when not 0. Signals: 1 or more. Default size 4 × 2.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `labels` | array of strings | from the DBC | A label per bit or signal, bit 0 first. `""` keeps the DBC's (its value-table name, or the signal's name). |
| `activeLow` | boolean | false | Light the lamps when the bit is 0. |
| `columns` | integer 0-32 | 0 | Lamps per row. 0: fitted to the widget. |
| `litColour` | colour | `"#2eb84b"` | The lamps' colour when lit. |

### `cells`

Many alike signals (a battery's 96 cell voltages) as a grid of small bars, with min, max, average and spread.
Signals: 1 or more, usually found by `pattern`. Default size 8 × 4.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones`, `min`, `max` | | | Shared settings (`min`/`max`: the bars' range; without them the bars span the values seen). |
| `pattern` | string | none | How the cells were picked: `"Cell_V_*"` (signal names in any message) or `"BMS_Cells.*"` (every signal of a message); `*` and `?` wildcards, case ignored. SavvyCAN uses it to fill the signal list again in Properties; the widget shows what is in `signals`, so list them there too. |
| `columns` | integer 0-32 | 0 | Cells per row. 0: fitted. |

### `xy`

Exactly two signals against each other, the first on X and the second on Y, as a trail that fades with age.
Signals: exactly 2. Default size 5 × 4.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `min`, `max` | | | Shared settings (`min`/`max`: the Y axis). |
| `xMin`, `xMax` | numbers | fitted | The X axis range. Give both or neither. |
| `seconds` | integer 1-3600 | 10 | How long the trail is. |

### `timeline`

Signals with states (gear, contactor, BMS state) as coloured bands over time, labelled with the value-table name.
Signals: 1 or more, a row each. Default size 8 × 3.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `zones` | | | Shared settings (zones give values their colours). |
| `seconds` | integer 1-3600 | 30 | The span shown. |

### `histogram`

How often one signal had each value over a span, with the current value as a red line. Signals: 1. Default size
4 × 3.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones` | | | Shared settings. |
| `seconds` | integer 1-3600 | 60 | The span covered. |
| `binWidth` | number ≥ 0 | 0 | Width of each bar. 0: fitted to the values, never finer than one step of the signal. |

### `label`

Text with no signal: a heading over a group of widgets, or a note. It has no frame. Signals: none. Default size
4 × 1.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `text` | string | empty | The text; `\n` starts a new line. |
| `textSize` | integer 0-400 | 0 | Size in pixels. 0: as large as fits. |
| `align` | `"left"`, `"center"`, `"right"` | `"center"` | Alignment. |
| `textColour` | colour | the theme's | Text colour. |

### `compass`

A dial that goes all the way round: 0 at the top, clockwise, wrapping at 360. For a heading or a steering angle.
Zones are in degrees clockwise from the top (350 to 370 crosses 0). Signals: 1. Default size 3 × 3.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `zones` | | | Shared settings. |
| `smooth` | boolean | true | The needle takes the short way round to each new value. |
| `compassPoints` | boolean | true | N, E, S, W round the ring; false: degrees every 30. |

### Controls

The next five types **send frames**: each writes a value into a DBC signal and sends that signal's message on the
signal's `bus`. They do nothing until the user clicks Arm Controls, which is off whenever a dashboard is opened or
pasted. Values are written as strings: a number in the signal's unit (`"12.5"`) or a name from its value table
(`"On"`). The rest of the frame is the last frame of that message seen on the bus, or the DBC's start values.

### `button`

Sends a value when clicked. With `releaseValue` it is held instead: it sends `pressValue` when pressed and
`releaseValue` when let go. Signals: 1. Default size 3 × 2.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `pressValue` | string | `"1"` | What a click (or press) sends. |
| `releaseValue` | string | none | What letting go sends; makes the button held. |
| `confirm` | boolean | true | Ask before sending (a held button: once per arming). |

### `toggle`

Sends `onValue` and `offValue` in turn. Signals: 1. Default size 3 × 2.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit` | | | Shared settings, for the value shown. |
| `onValue` | string | `"1"` | Sent when switched on. |
| `offValue` | string | `"0"` | Sent when switched off. |
| `confirm` | boolean | true | Ask before each send. |

### `slider`

Sends a number picked on a slider. Signals: 1. Default size 4 × 2.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `decimals`, `showUnit`, `unit`, `min`, `max` | | | Shared settings (`min`/`max`: the slider's range, else the DBC's). |
| `step` | number ≥ 0 | 0 | Values snap to this step from `min`. 0: the DBC factor. |
| `sendWhileHeld` | boolean | false | Keep sending while held, `holdRate` times a second; false: once, when let go. |
| `holdRate` | integer 1-10 | 5 | Frames a second while held. |
| `confirm` | boolean | true | Ask before sending (while held: once per arming). |

### `numberbox`

A number stepped with - and + or typed in, then sent. Signals: 1. Default size 3 × 2. Same settings as `slider`
(`decimals`, `showUnit`, `unit`, `min`, `max`, `step`, `sendWhileHeld`, `holdRate`, `confirm`).

### `periodic`

A keep-alive: sends one message every `intervalMs` from when it is clicked until it is clicked again, for an ECU
that needs a wake-up or network message on the bench. Signals: 1 or more, all in the same message. Default size
3 × 2.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `values` | array of strings | blanks | A value for each signal, in the order of `signals`. `""` leaves that signal as the base frame has it; `"counter"` makes it a rolling counter that goes up one step with each frame, from its lowest value to its highest, then round again. |
| `intervalMs` | integer 100-60000 | 500 | How often it sends, in ms. |
| `confirm` | boolean | true | Ask each time it starts. |

## Derived signals

A derived signal is worked out from others with a formula, and widgets show it like any other signal.

```json
"derived": [
  {"name": "Power", "expression": "Pack_V * Pack_I / 1000", "unit": "kW", "min": -80, "max": 160}
]
```

| Key | Type | Meaning |
| --- | --- | --- |
| `name` | string, required | Unique; widgets refer to it as `{"derived": "Power"}`. |
| `expression` | string, required | The formula. |
| `unit` | string | Its unit. |
| `min`, `max` | numbers | A range for gauges and bars (both or neither). |
| `inputs` | array | Each name in the formula tied to a DBC signal: `{"name": "Pack_V", "file": ..., "message": ..., "signal": ..., "bus": -1}`. SavvyCAN writes it; Paste Layout fills it in when it is left out. |

Formulas name signals as `Pack_V`, as `Message.Signal` when the name is in more than one message, or in brackets for
names with spaces or symbols: `[Pack V]`. They can use `+ - * / %`, `^` for powers, comparisons `< <= > >= == !=`
and logic `&& || !` (giving 1 or 0), `a ? b : c`, `& | << >>` on whole numbers, the functions `abs min max sqrt pow
round floor ceil clamp log log10 exp sin cos tan atan2 sign if`, and the constants `pi` and `e`.

## Triggers

A trigger watches for a condition and acts when it comes true.

```json
"triggers": [
  {"name": "Pack hot", "condition": "formula", "expression": "Pack_Temp_Max > 55", "holdMs": 2000,
   "severity": "alarm", "sound": true}
]
```

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `name` | string | | Its name; the alert text when `message` is empty. |
| `enabled` | boolean | true | Off: kept, but does nothing. |
| `condition` | `"formula"`, `"dtc"`, `"missing"` | `"formula"` | What it watches. |
| `expression`, `inputs` | | | `formula`: true while it isn't 0. Written as for derived signals. |
| `dtcPattern` | string | any | `dtc`: codes to watch, such as `"P03*, U0100, SPN 110"`. |
| `dtcNewOnly` | boolean | false | `dtc`: only codes not seen before. |
| `missingMessage` | message reference | | `missing`: the message that stops coming. |
| `missingPeriods` | integer 1-100 | 3 | `missing`: after this many periods. |
| `missingExpectedMs` | integer | 0 | `missing`: the period; 0 the average seen. |
| `when` | `"becomes"` or `"while"` | `"becomes"` | Once as it becomes true, or again (at most once a second) while true. |
| `holdMs` | integer 0-3600000 | 0 | True for this long before acting. |
| `cooldownMs` | integer 0-86400000 | 0 | Not again for this long. |
| `alert` | boolean | true | A banner and an event log entry. |
| `severity` | `"info"`, `"warning"`, `"alarm"` | `"warning"` | The banner's colour. |
| `message` | string | the name | The alert text. |
| `alertSeconds` | integer 0-86400 | 0 | The banner goes after this long; 0: until acknowledged. |
| `sound` | boolean | false | Beep. |
| `flash` | boolean | true | Flash the widgets showing its signals. |
| `marker` | boolean | false | A marker in the log notes. |
| `showPage` | string | | Switch to the page of this name. |
| `snapshotFile` | string | | Append every dashboard signal's value to this CSV file. |
| `logging`, `logFile` | `"start"`/`"stop"`, string | | Start continuous logging to `logFile`, or stop it. |

Triggers never send frames.

## DTC settings

```json
"dtc": {"obd11Bit": true, "obd29Bit": true, "extraIds": "0x7A8-0x7AF", "extendedAddressing": false,
        "descriptions": "C:/codes.csv", "j1939": true}
```

`obd11Bit` reads replies on 0x7E8-0x7EF, `obd29Bit` on 0x18DAF1xx, `extraIds` adds reply IDs in hex (single IDs or
ranges), `extendedAddressing` is for ECUs that put an address byte first, `descriptions` is a CSV file of code
descriptions, and `j1939` reads DM1 and DM2. All are optional.

A `descriptions` file named without a folder (or with a relative one) is looked for beside the `.sdash` file, so the
two can be kept together.

### Codes an ECU broadcasts

Some ECUs send their trouble code in a message of their own, with no request and no diagnostic protocol: a few
bytes are the code, one value means "no code", and an ECU with several codes sends them in turn. `broadcast` names
those messages, and the DTC list then keeps every code it sees, with how often and when:

```json
"dtc": {"broadcast": "EMS = 0x18AAFAF1 @0; BMS 1 = 0x18AA2701 @0; BMS 2 = 0x18AA2701 @2",
        "descriptions": "codes.csv"}
```

Each entry is `name = ID` (hex; an ID over 0x7FF or written with more than three digits is 29-bit), then optionally
`@1` for one bus only, `bytes 0-2` for where the code is (the first three bytes when left out; up to four, the
most significant first) and `none FFFFFF` for the value that means no code (0 when left out). Entries are apart by
semicolons. The name is shown as the ECU. The code is written in hex with all its digits (`C10987`), which is how
the descriptions file and DTC triggers name it; in the descriptions file the ECU column is the message ID.

In the list these codes sit in the order of their numbers, the cleared ones below the present ones.

A code counts as present while its ECU keeps coming back to it. It goes when the ECU says "no code", has been
round its other codes twice without it, or has sent one other code alone for 5 s.

## OBD-II polling

A car's OBD-II port answers only when asked, so a dashboard showing OBD-II PIDs needs the OBD-II Poller running. The
`obd2` object says what to ask; opening the file offers it (it never starts by itself):

```json
"obd2": {
  "bus": 0,
  "addressing": "11-bit",
  "maxRequestRate": 20,
  "items": [{"ecu": "0x7E8", "pid": "0x0C", "intervalMs": 0},
            {"ecu": "0x7E8", "pid": "0x05", "intervalMs": 2000}],
  "dtcIntervalMs": 5000,
  "udsEcus": [{"name": "BCM", "request": "0x7E2", "reply": "0x7EA"}],
  "udsStatusMask": "0xFF",
  "onOpen": "ask"
}
```

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `bus` | integer | 0 | The bus to poll on. |
| `addressing` | string | `"11-bit"` | `"11-bit"` (requests on 0x7DF, replies 0x7E8-0x7EF) or `"29-bit"` (0x18DB33F1, replies 0x18DAF1xx). |
| `maxRequestRate` | integer | the poller's | The most requests a second. |
| `items` | array | none | The Mode 01 PIDs to poll. `ecu` is the reply ID of the ECU to ask (`"0x7E8"`), or `"all"` (also when left out) for a request to every ECU; `pid` is the PID; `intervalMs` how often, 0 for as often as the rate allows. |
| `dtcIntervalMs` | integer | 0 | Read the trouble codes (Modes 03, 07 and 0A, and the UDS ECUs' 19 02) this often while polling; 0 for not at all. |
| `udsEcus` | array | none | UDS ECUs to read codes from: a `name`, the `request` ID and the `reply` ID. |
| `udsStatusMask` | string | `"0xFF"` | The status mask for 19 02. |
| `onOpen` | string | `"ask"` | `"ask"` offers the poll set in a bar when the file opens; `"off"` doesn't. There is no value that starts polling without asking. |

IDs and PIDs may be hex strings with or without `0x` (`"0x0C"`, `"0C"`) or plain numbers (`12`). These are the keys
of a `.obd` poll set saved from the OBD-II Poller, without its `format` and `version`. A poll set can only name PIDs,
how often to read codes and UDS ECUs: it can't clear codes or ask anything else. The signals come from a DBC file made
with the poller's **Make DBC** (messages `OBD2_ECU_7E8`, signals `PID_0C_EngineSpeed`); see
[`sdash-examples/obd2-poll.sdash`](sdash-examples/obd2-poll.sdash).

A file without an `obd2` key whose signals are such PIDs (on widgets, derived signals' inputs or triggers' inputs) is
offered a poll set worked out from those names when it opens: one item per ECU and PID with `intervalMs` 0, on the
bus with the most of them, and `dtcIntervalMs` 5000 when the file has a DTC list, an event log with DTC events or a
DTC trigger. That poll set isn't written into the file unless it is saved from Options > OBD-II Polling.... With
`"onOpen": "off"` nothing is offered.

## What SavvyCAN does with a file

**Open** reads the file as written. It keeps widgets inside the page's columns (a widget too wide is narrowed, one
past the right edge is moved left), drops signal references missing a file, message or signal name, and keeps every
key it doesn't know so that saving writes it back. A signal that isn't in a loaded DBC file shows "not found". An
OBD-II PID signal (see [OBD-II polling](#obd-ii-polling)) that the OBD-II Poller isn't polling shows "not polled",
and a file with such signals and no `obd2` key is offered a poll set worked out from them; the file isn't changed.

**Paste Layout...** is forgiving, for layouts written by an AI or by hand. It accepts a whole file, a single page
(`{"name", "columns", "widgets"}`), a list of pages or a bare list of widgets, also inside a Markdown code block with
text around it, and with commas before a closing bracket. It then:

- fills in what is missing: `format` and `version`, each type's default size, a place in the first free cells;
- matches type names without regard to case or punctuation (`"Bit Flags"`, `"keep-alive"`); an unknown type becomes a
  value, and is reported;
- matches signal names without regard to case, and fills in `file` and `message` when only a name (or
  `"Message.Signal"`) is given and it is found once; for a name it can't find it reports the closest one;
- moves widgets that overlap or leave the grid into free cells, and narrows ones wider than the page;
- puts right values in the wrong form (`"12"` for 12, `"Vertical"`, `"yes"`), takes settings from a nested `"extra"`
  object, `color` for `colour`, and `"range": [min, max]`;
- keeps keys it doesn't know in the widget, and names them;
- ties derived signals' and triggers' formulas to signals;
- lists every control, the signal it sends and its bus, and arms nothing;
- reads an `obd2` poll set forgivingly and stores it: besides the forms Open accepts, `"pids": ["0C", "0D"]` is read
  as items for those PIDs from all ECUs and `"dtcSeconds": 5` as `"dtcIntervalMs": 5000`; an `onOpen` other than
  `"ask"` or `"off"` is left out (so the poll set is offered) and reported; other keys are kept and named. Added as
  pages, the pasted poll set joins the dashboard's when both are on the same bus and addressing, else the dashboard's
  is kept and the report says so; Replace takes the pasted one. Pasting never starts polling (the saved file's offer,
  or Options > OBD-II Polling..., does).

It shows all of this before anything changes, then adds the result as new pages or replaces the dashboard.

## Asking an AI for a layout

1. Load the DBC files in SavvyCAN, then **Dashboard > Copy Signal List for AI**.
2. Paste it into the chat with what you want, for example: "Write a SavvyCAN dashboard (.sdash JSON) with one page
   for the battery: pack voltage and current as gauges, state of charge as a bar, the cell voltages as a cell grid,
   and a graph of voltage and current over two minutes. Reply with the JSON only."
3. Copy the reply, then **Paste Layout...** in the dashboard window (it starts with the clipboard), read the report,
   and click Apply.

An AI that can read web pages can be given this document's address too; the signal list already points to it.

For a dashboard of OBD-II PIDs, load the DBC made by the OBD-II Poller's **Make DBC** first. The signal list then
tells the AI to add an `obd2` poll set (see [OBD-II polling](#obd-ii-polling)) with an example taken from that DBC,
for instance `"obd2": {"bus": 0, "items": [{"ecu": "0x7E8", "pid": "0x0C"}], "dtcIntervalMs": 5000}`. Paste Layout
also reads the shorter `"pids": ["0C", "0D"]` and `"dtcSeconds": 5`. Without an `obd2` key SavvyCAN works the poll
set out from the `PID_xx_` signals. Either way SavvyCAN asks before it polls.
