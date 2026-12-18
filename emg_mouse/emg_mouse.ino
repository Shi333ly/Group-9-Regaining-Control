/*
  EMG mouse - Regaining Control (MPHY0010 Scenario 4)
  Board: Arduino Leonardo (native USB mouse)

  Hardware of each channel:
    electrodes -> INA129 (gain about 19) -> TL082 half A (high-pass + gain)
    -> TL082 half B (precision rectifier) -> RC envelope -> 4.7 kOhm + clamps

  Inputs are EMG envelopes (0-5 V) from the analogue circuit:
    A0  Ch1  wrist flexors    -> LEFT   (and CLICK in DEMO 1)
    A1  Ch2  biceps           -> UP
    A2  Ch3  triceps          -> DOWN
    A3  Ch4  wrist extensors  -> RIGHT
    A4  Ch5  deltoid          -> CLICK  (only when CLICK_MODE == CLICK_CH5)

  Safety switch on D2 (internal pull-up):
    jumper from D2 to GND  -> mouse control ON (board LED on)
    jumper removed         -> mouse control OFF (pull the wire to stop at once)
  The sketch also waits 3 s after reset before it can move the mouse,
  which leaves time to upload a new version.

  Thresholds are ADC counts (0-1023, 1 count = 4.9 mV). Measure them with
  emg_signal_test.ino and copy them into section 3 below.
*/

#include <Mouse.h>

// ===================== 1. What to run =====================
// 1 = click only with Ch1           (Demo 1)
// 2 = left / right with Ch1 and Ch4 (Demo 2)
// 3 = full 5 degrees of freedom     (Demo 3)
// 4 = up / down only with Ch2 and Ch3 (test, ignores the forearm channels)
#define DEMO 3

// How to click in DEMO 3
#define CLICK_COCONTRACT 0   // squeeze: Ch1 and Ch4 high together
#define CLICK_CH5        1   // separate channel on the deltoid
#define CLICK_UPPER      2   // tense the whole arm: Ch2 (biceps) and Ch3 (triceps) high together
#define CLICK_MODE CLICK_CH5

// 1 = print channel values for the Serial Plotter while running
#define DEBUG 0

// ===================== 2. Pins =====================
const int PIN_SWITCH  = 2;
const int PIN_FLEX    = A0;
const int PIN_BICEPS  = A1;
const int PIN_TRICEPS = A2;
const int PIN_EXT     = A3;
const int PIN_CH5     = A4;

// ===================== 3. Thresholds (measured, see the commit messages) =====================
// on  = level where the action starts
// off = level where it stops (lower than on, "hysteresis", stops flicker)
struct Threshold {
  int on;
  int off;
};

// Remembers the direction of one axis and when that movement started.
struct Ramp {
  int dir;
  unsigned long since;
};
Ramp rampX = {0, 0};
Ramp rampY = {0, 0};

// Demo 1 was assessed with v1.1 (thrFlex 30, 15) and Demo 2 with v1.4 (thrFlex 35, 15;
// thrExt 60, 35), on the circuits and electrode sites of that day.
Threshold thrFlex    = {40, 25};    // measured 17 Dec, four-muscle test: rest 0-7, fist 47-146; often 28-38 during other actions
Threshold thrBiceps  = {45, 20};    // rest 1-16, pull up 68-250, 27 or less during the other three actions; raised from 35 after trying it
Threshold thrTriceps = {40, 22};    // rest 2-8, push down 111-149, 25 or less during the other three actions
Threshold thrExt     = {38, 22};    // rest 0-5, wrist extension 64-87, usually below 39 during other actions
Threshold thrCh5     = {80, 25};    // deltoid: rest 2-31, lateral raise 114-140, up to 55 during other actions

// Co-contraction click: both channels above this level, starting within
// CC_WINDOW_MS of each other. Higher than the "on" levels above.
const int CC_LEVEL = 45;
const unsigned long CC_WINDOW_MS = 300;

// ===================== 4. Timing and speed =====================
const unsigned long PERIOD_MS      = 10;   // read channels every 10 ms
const unsigned long REFRACTORY_MS  = 600;  // no second click within this time
const unsigned long CLICK_FREEZE_MS = 500; // cursor stays still at least this long after a click
const unsigned long START_DELAY_MS = 3000; // time to re-upload after a reset

// Speeds are in pixels per update; 1 pixel per update = 100 pixels per second.
const int MIN_SPEED   = 2;   // just above threshold
const int SPEED_DIV   = 20;  // every 20 counts above "on" adds 1 pixel
const int MAX_SPEED_X = 6;   // left / right limit
const int MAX_SPEED_Y = 5;   // up / down limit (the screen is less tall than wide)

// Acceleration: slow at first for small corrections, faster while the muscle is held.
const unsigned long RAMP_DELAY_MS = 300;  // normal speed for this long
const unsigned long RAMP_TIME_MS  = 900;  // then rises to full speed over this time
const int RAMP_MAX_PERCENT = 270;         // full speed = 270 % of normal speed

// ===================== state =====================
unsigned long lastUpdate = 0;
unsigned long lastClick = 0;
bool clickLatched = false;  // true after a click until the muscle relaxes

bool actFlex = false, actBiceps = false, actTriceps = false, actExt = false;

bool aHigh = false, bHigh = false;         // co-contraction: first and second muscle
unsigned long aHighSince = 0, bHighSince = 0;

// ---------------------------------------------------------------
// true while the switch jumper connects D2 to GND
bool mouseEnabled() {
  return digitalRead(PIN_SWITCH) == LOW;
}

// Hysteresis: becomes active above t.on, stays active until below t.off.
bool updateActive(int value, Threshold t, bool &active) {
  if (!active && value > t.on) {
    active = true;
  } else if (active && value < t.off) {
    active = false;
  }
  return active;
}

// Proportional speed: the harder the contraction, the faster the cursor.
int speedFor(int value, int onLevel) {
  int excess = value - onLevel;
  if (excess < 0) {
    excess = 0;
  }
  return MIN_SPEED + excess / SPEED_DIV;
}

// One axis from an antagonist pair. Positive = "pos" muscle direction.
// If both are active, the stronger one wins when it is at least 1.5 times as strong,
// measured as (value / its own "on" level). Otherwise the cursor stops.
int axisMove(int vPos, bool posActive, Threshold tPos,
             int vNeg, bool negActive, Threshold tNeg) {
  if (posActive && negActive) {
    // vPos / tPos.on compared with vNeg / tNeg.on, multiplied out to avoid division
    long pos = (long)vPos * tNeg.on;
    long neg = (long)vNeg * tPos.on;
    if (2 * pos >= 3 * neg) {
      negActive = false;
    } else if (2 * neg >= 3 * pos) {
      posActive = false;
    }
  }
  if (posActive && !negActive) {
    return speedFor(vPos, tPos.on);
  }
  if (negActive && !posActive) {
    return -speedFor(vNeg, tNeg.on);
  }
  return 0;
}

// Speeds up a movement that is held in one direction. Stopping or turning starts again slowly.
int accelerate(int speed, Ramp &r, int maxSpeed) {
  int dir = (speed > 0) - (speed < 0);
  if (dir != r.dir) {
    r.dir = dir;
    r.since = millis();
  }
  unsigned long held = millis() - r.since;
  long percent = 100;
  if (held > RAMP_DELAY_MS) {
    percent += (RAMP_MAX_PERCENT - 100) * (long)(held - RAMP_DELAY_MS) / (long)RAMP_TIME_MS;
  }
  if (percent > RAMP_MAX_PERCENT) {
    percent = RAMP_MAX_PERCENT;
  }
  long fast = speed * percent / 100;
  return constrain(fast, -maxSpeed, maxSpeed);
}

void doClick() {
  Mouse.click(MOUSE_LEFT);
  lastClick = millis();
  clickLatched = true;
}

// Click from one channel: one click per contraction, with a refractory period.
void singleChannelClick(int value, Threshold t) {
  if (!clickLatched && value > t.on && millis() - lastClick > REFRACTORY_MS) {
    doClick();
  } else if (clickLatched && value < t.off) {
    clickLatched = false;   // muscle relaxed: ready for the next click
  }
}

// Click when two opposite muscles are active together, which none of the
// four directions does. Both must rise within CC_WINDOW_MS of each other.
void coContractionClick(int vA, Threshold tA, int vB, Threshold tB) {
  unsigned long now = millis();
  bool a = vA > CC_LEVEL;
  bool b = vB > CC_LEVEL;

  if (a && !aHigh) aHighSince = now;   // remember when each one rose
  if (b && !bHigh) bHighSince = now;
  aHigh = a;
  bHigh = b;

  if (!clickLatched && a && b && now - lastClick > REFRACTORY_MS) {
    unsigned long gap = (aHighSince > bHighSince) ? aHighSince - bHighSince
                                                  : bHighSince - aHighSince;
    if (gap < CC_WINDOW_MS) {
      doClick();
    }
  }
  if (clickLatched && vA < tA.off && vB < tB.off) {
    clickLatched = false;   // both relaxed: ready for the next click
  }
}

void printValues(int a, int b, int c, int d, int e) {
  Serial.print("flex:");     Serial.print(a);
  Serial.print(" biceps:");  Serial.print(b);
  Serial.print(" triceps:"); Serial.print(c);
  Serial.print(" ext:");     Serial.print(d);
  Serial.print(" ch5:");     Serial.println(e);
}

// ---------------------------------------------------------------
void setup() {
  pinMode(PIN_SWITCH, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
#if DEBUG
  Serial.begin(115200);
#endif
  delay(START_DELAY_MS);
  Mouse.begin();
}

void loop() {
  unsigned long now = millis();
  if (now - lastUpdate < PERIOD_MS) {
    return;
  }
  lastUpdate = now;

  int vFlex    = analogRead(PIN_FLEX);
  int vBiceps  = analogRead(PIN_BICEPS);
  int vTriceps = analogRead(PIN_TRICEPS);
  int vExt     = analogRead(PIN_EXT);
  int vCh5     = analogRead(PIN_CH5);

#if DEBUG
  printValues(vFlex, vBiceps, vTriceps, vExt, vCh5);
#endif

  bool on = mouseEnabled();
  digitalWrite(LED_BUILTIN, on ? HIGH : LOW);   // LED on = mouse control active
  if (!on) {
    clickLatched = false;
    return;                                      // switch off: never touch the mouse
  }

#if DEMO == 1
  // ---- Demo 1: single-channel click ----
  singleChannelClick(vFlex, thrFlex);

#elif DEMO == 2
  // ---- Demo 2: left / right with the two forearm channels ----
  updateActive(vFlex, thrFlex, actFlex);
  updateActive(vExt, thrExt, actExt);
  int right = axisMove(vExt, actExt, thrExt, vFlex, actFlex, thrFlex);
  right = accelerate(right, rampX, MAX_SPEED_X);
  if (right != 0) {
    Mouse.move(right, 0, 0);                     // extensors = right, flexors = left
  }

#elif DEMO == 4
  // ---- Test: up / down with the two upper-arm channels ----
  updateActive(vBiceps, thrBiceps, actBiceps);
  updateActive(vTriceps, thrTriceps, actTriceps);
  int up = axisMove(vBiceps, actBiceps, thrBiceps, vTriceps, actTriceps, thrTriceps);
  up = accelerate(up, rampY, MAX_SPEED_Y);
  if (up != 0) {
    Mouse.move(0, -up, 0);                       // screen y grows downwards
  }

#else
  // ---- Demo 3: five degrees of freedom ----
#if CLICK_MODE == CLICK_UPPER
  coContractionClick(vBiceps, thrBiceps, vTriceps, thrTriceps);
#elif CLICK_MODE == CLICK_COCONTRACT
  coContractionClick(vFlex, thrFlex, vExt, thrExt);
#else
  singleChannelClick(vCh5, thrCh5);
#endif

  updateActive(vFlex, thrFlex, actFlex);
  updateActive(vExt, thrExt, actExt);
  updateActive(vBiceps, thrBiceps, actBiceps);
  updateActive(vTriceps, thrTriceps, actTriceps);

  int right = axisMove(vExt, actExt, thrExt, vFlex, actFlex, thrFlex);
  int up    = axisMove(vBiceps, actBiceps, thrBiceps, vTriceps, actTriceps, thrTriceps);

  // The cursor stays still while the click muscle is still raised and for a short time
  // after the click, so the crosstalk of a lateral raise does not drag it off the target.
  if (clickLatched || (aHigh && bHigh) || millis() - lastClick < CLICK_FREEZE_MS) {
    right = 0;
    up = 0;
  }
  right = accelerate(right, rampX, MAX_SPEED_X);
  up    = accelerate(up, rampY, MAX_SPEED_Y);

  if (right != 0 || up != 0) {
    Mouse.move(right, -up, 0);
  }
#endif
}
