/*
  EMG signal test - Regaining Control (MPHY0010 Scenario 4)
  Board: Arduino Leonardo

  Hardware of each channel:
    electrodes -> INA129 (gain about 19) -> TL082 half A (high-pass + gain)
    -> TL082 half B (precision rectifier) -> RC envelope -> 4.7 kOhm + clamps
  So each analogue pin already carries the EMG envelope (0-5 V).

  Shows the envelope of every EMG channel in the Serial Plotter so the
  group can read rest / contraction levels and choose thresholds.
  This sketch never uses the Mouse library, so it is always safe to upload.

  How to use:
    1. Upload, then open Tools > Serial Plotter, baud 115200.
    2. Subject relaxes 10 s, then contracts each muscle 3 times.
    3. Read the rest level and the contraction level of each channel
       (ADC counts 0-1023, 1 count = 4.9 mV) into the lab book.

  Wiring: envelope outputs (after the 4.7 kOhm protection resistor) go to
  A0..A4. Arduino GND must be connected to the circuit GND.
*/

const int USED_CH = 4;                        // channels wired so far (1-5)
const int CH_PIN[5] = {A0, A1, A2, A3, A4};
const char *CH_NAME[5] = {"Ch1_flexor", "Ch2_biceps", "Ch3_triceps",
                          "Ch4_extensor", "Ch5_deltoid"};

const unsigned long PERIOD_MS = 10;           // one reading every 10 ms
unsigned long lastSample = 0;

void setup() {
  Serial.begin(115200);
}

void loop() {
  unsigned long now = millis();
  if (now - lastSample < PERIOD_MS) {
    return;                                   // not time for the next reading yet
  }
  lastSample = now;

  // Serial Plotter format:  name:value name:value ...
  for (int i = 0; i < USED_CH; i++) {
    Serial.print(CH_NAME[i]);
    Serial.print(':');
    Serial.print(analogRead(CH_PIN[i]));
    if (i < USED_CH - 1) {
      Serial.print(' ');
    }
  }
  Serial.println();
}
