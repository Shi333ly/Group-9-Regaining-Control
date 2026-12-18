# EMG mouse (MPHY0010 Regaining Control)

Arduino Leonardo code for a 5-channel surface-EMG mouse, all electrodes on one arm. Each channel's
analogue front end outputs a 0–5 V envelope; the Arduino reads the envelopes
every 10 ms and turns them into mouse movement and clicks.

| Channel | Muscle | Pin | Action (DEMO 3) |
|---|---|---|---|
| Ch1 | Forearm flexors (inner forearm), make a fist | A0 | Left |
| Ch2 | Biceps, pull up | A1 | Up |
| Ch3 | Triceps, push down | A2 | Down |
| Ch4 | Forearm extensors (outer forearm), lift the back of the hand | A3 | Right |
| Ch5 | Deltoid, lateral raise | A4 | Left click |

Reference electrode: one pad on the bony point of the elbow, shared by all channels.

D2 is the safety switch: the mouse is only controlled while D2 is connected to GND.

## Sketches

- `emg_signal_test/`: prints the five envelopes over serial (115200 baud) for the
  Serial Plotter. It never moves the mouse. Use it to measure rest and maximum
  values for each muscle.
- `emg_mouse/`: mouse control. `#define DEMO` selects the demo (1 = click,
  2 = left / right with Ch1 and Ch4, 3 = five actions, 4 = up / down test).
  `CLICK_MODE` selects the click in DEMO 3. Thresholds are at the top of the file.

## How the mouse logic works

- Each channel is "active" above its `on` level and stays active until it falls
  below its lower `off` level (hysteresis), so noise near one level does not flicker.
- Opposite muscles share an axis (flexors / extensors = left / right, biceps /
  triceps = up / down). If both are active, the one that is at least 1.5 times
  stronger, relative to its own `on` level, wins; otherwise the cursor stops.
- Speed grows with how far the envelope is above `on`, and with how long the
  movement is held (slow for 0.3 s, then up to 2.7 times faster over 0.9 s).
- A lateral raise above 80 counts gives one click; the next click needs the
  shoulder to relax below 25 and at least 600 ms. The cursor stays still until
  the shoulder relaxes, and for at least 500 ms after a click, so the arm
  muscles that tense during a lateral raise do not move it.

## Versions

Every change to thresholds or logic is a separate commit whose message says
what changed and why (for example the measured rest and maximum values).

## AI use

Parts of this code were drafted with AI assistance (Claude). See the technical
portfolio for the full AI-use declaration.
