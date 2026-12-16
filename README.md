# EMG mouse (MPHY0010 Regaining Control)

Arduino Leonardo code for a 4-channel surface-EMG mouse. Each channel's
analogue front end outputs a 0–5 V envelope; the Arduino reads the envelopes
every 10 ms and turns them into mouse movement and clicks.

| Channel | Muscle | Pin |
|---|---|---|
| Ch1 | Forearm flexors (inner forearm) | A0 |
| Ch2 | Biceps | A1 |
| Ch3 | Triceps | A2 |
| Ch4 | Forearm extensors (outer forearm) | A3 |
| Ch5 (optional) | spare | A4 |

D2 is the safety switch: the mouse is only controlled while D2 is connected to GND.

## Sketches

- `emg_signal_test/`: prints the four envelopes over serial (115200 baud) for the
  Serial Plotter. It never moves the mouse. Use it to measure rest and maximum
  values for each muscle.
- `emg_mouse/`: mouse control. `#define DEMO` selects the demo (1 = click,
  2 = two channels, 3 = five actions). Thresholds are at the top of the file.

## Versions

Every change to thresholds or logic is a separate commit whose message says
what changed and why (for example the measured rest and maximum values).

## AI use

Parts of this code were drafted with AI assistance (Claude). See the technical
portfolio for the full AI-use declaration.
