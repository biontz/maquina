# Adding more expanders (ESX-8CV / ESX-8GT)

Status (2026-12): the code supports **one ES-5, one ESX-8CV and one ESX-8GT**.
Planned next: a second ESX-8CV.

## Hardware limit

The ES-5 has 6 headers (GT1..GT6). GT1 is the ES-5's own 8 gates; an ESX-8GT on
GT1 mirrors them. In **safe mode** (`es5_safe_mode = 1`, the default) GT3 and
GT6 are unused (see `common/EsEncoders.hpp`), so only **GT2, GT4, GT5** take
expanders: 3 in total.

Current rack: ESX-8GT on GT2, ESX-8CV on GT4. A second ESX-8CV goes on **GT5**:
no rewiring, safe mode stays, all 16 gates kept.

Beyond 3 expanders: move the ESX-8GT to GT1 (only 8 gates), or use full mode
(GT3/GT6 too, needs a bit-exact host path; check with ES Out test modes), or
a second ES-5 on another ES-3 pair (costs two ES-3 CVs; bigger change:
`HardwareSetup::es5Pair` is a single value).

## What is hard-coded to one unit today

| Where | What |
|---|---|
| `common/CvSockets.hpp` | fixed socket ranges (ESX-8CV = 17..24, `kNumSockets = 33`); `HardwareSetup::esx8CvHeader`, `esx8CvWideRange` single values; `socketAvailable()` checks one CV header against one GT header |
| `common/CvSettings.hpp` | one `esx8cv_header` / `esx8cv_wide_range` key; `cal ESX-8CV n` names |
| `common/EsOutEngine.hpp` | `renderEs5`: one `Esx8CvEncoder fCvEnc`, one `fCvPrev[8]` |
| `common/CvBus.hpp` | `slots[kNumSockets]` (layout grows with sockets) |
| `ui/CvEditor.hpp` | socket popup: 4 fixed columns (ES-3, ES-5 GATES, ESX-8CV, ESX-8GT) |
| `plugins/es-out/UI.cpp` | socket map: 4 fixed columns; rack status line names one ESX-8CV header |

## How to add a unit

1. **Sockets** (`CvSockets.hpp`): *append* the new range at the end (indices are
   stored in presets and host projects), e.g. `kEsx8Cv2First = 33`,
   `kNumSockets = 41`. Add a `unit` to `SocketInfo`, an `esx8CvFirst(unit)`
   helper, a `kMaxEsx8Cv` constant. Names: "ESX-8CV A n", "ESX-8CV B n".
2. **Setup**: headers and wide-range flags become arrays (each unit has its own
   range jumper). `socketAvailable()`: no two expanders on one header, plus the
   existing header-1 and safe-mode rules.
3. **Settings**: keep `esx8cv_header` / `esx8cv_wide_range` as unit A (old conf
   files keep working), add `esx8cv2_header`, `esx8cv2_wide_range`. Read old
   `cal ESX-8CV n` lines as unit A.
4. **Bus**: bump `kBusVersion` (layout size changes; an old plugin still running
   then refuses the bus). `open()` already grows a smaller segment.
5. **ES Out**: one encoder and `fCvPrev[8]` per unit, each writing its own
   header byte in `renderEs5`; reset all in `reset()`.
6. **Menus**: socket parameters use `kNumSockets - 1` as max and grow by
   themselves. **Check VST3**: if DPF's VST3 state stores normalized values,
   a larger max moves old projects' Output (rescale from the old max 32).
   CLAP / LV2 store plain values.
7. **UI**: socket popup and ES Out map build their columns from a list; hide
   units whose header is 0 so a one-unit rack looks as before.
8. **Tests**: `test_esout` decodes each header back to DAC codes (each unit
   reaches only its header, a header clash disables the second unit); settings
   round trip incl. an old one-unit conf; `test_bus` version change.
   Existing tests use `kEsx8CvFirst` (stays unit A at 17).

Hardware check: ES Out Test = Walk, each ESX-8CV walks on its own jacks.
