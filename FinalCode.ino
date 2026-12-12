// EMG Visual Biofeedback Device (BENG 152 final project)
// Board: Arduino Mega 2560
//
// Wiring:
//   A1       <- 1k resistor <- 2.5 V node (10 uF cap from Vemg, two 10k divider to 5V/GND)
//   Pin 7    -> 330 ohm -> green LED  -> GND
//   Pin 8    -> 330 ohm -> yellow LED -> GND
//   Pin 9    -> 330 ohm -> red LED    -> GND
//   GND      -> common ground (bench supply 0 V, amplifier, divider)
//
// Calibration runs at power-up or when the board's reset button is pressed
// (opening the Serial Monitor/Plotter also resets the Mega):
//   2 s wait, then ~1.6 s rest (all LEDs solid), then 4 s max flex (all LEDs blink slowly).
// Serial Monitor/Plotter baud: 115200

const int EMG_PIN    = A1;
const int GREEN_PIN  = 7;
const int YELLOW_PIN = 8;
const int RED_PIN    = 9;

const float ALPHA      = 0.02;  // envelope smoothing: smaller = smoother but slower (try 0.01 if still twitchy)
const float ALPHA_PEAK = 0.02;  // envelope used to find the calibration peak (matches ALPHA)

// Level thresholds as a fraction of the user's calibrated range (rest to max flex)
const float F_GREEN  = 0.25;
const float F_YELLOW = 0.50;
const float F_RED    = 0.70;    // over-exertion alert

const unsigned long HOLD_MS = 300;  // minimum on-time for each LED level (lower = snappier, higher = steadier)

const float MIN_RANGE = 10;     // minimum rest-to-peak span (ADC counts)

const bool BAR_GRAPH = true;    // true: LEDs accumulate; false: one LED at a time (stoplight)
const int  BLINK_MS  = 80;      // red alert blink half-period in ms (larger = slower)

float env = 0, envSlow = 0;
float center = 512;             // measured DC center, replaced during calibration
float restLevel = 0, peakLevel = 1;
float tGreen = 100, tYellow = 200, tRed = 300;   // defaults until calibrated
unsigned long gUntil = 0, yUntil = 0, rUntil = 0;

// median of 3 analog readings: removes single-sample spikes
int readMedian() {
  int a = analogRead(EMG_PIN);
  int b = analogRead(EMG_PIN);
  int c = analogRead(EMG_PIN);
  if (a > b) { int t = a; a = b; b = t; }
  if (b > c) { int t = b; b = c; c = t; }
  if (a > b) { int t = a; a = b; b = t; }
  return b;
}

float readEnv() {
  int x = abs(readMedian() - (int)center);          // remove DC center and rectify
  env     = (1 - ALPHA)      * env     + ALPHA      * x;   // normal envelope
  envSlow = (1 - ALPHA_PEAK) * envSlow + ALPHA_PEAK * x;   // envelope used for calibration peak
  return env;
}

void allLeds(bool on) {
  digitalWrite(GREEN_PIN, on);
  digitalWrite(YELLOW_PIN, on);
  digitalWrite(RED_PIN, on);
}

void calibrate() {
  allLeds(HIGH);

  // 0.3 s: measure the actual DC center
  unsigned long t0 = millis();
  long csum = 0, cn = 0;
  while (millis() - t0 < 300) {
    csum += readMedian();
    cn++;
    delay(1);
  }
  center = (float)csum / cn;

  // 0.5 s: let both envelopes settle before averaging
  for (int i = 0; i < 500; i++) {
    readEnv();
    delay(1);
  }

  // 1 s rest: average the envelope
  t0 = millis();
  float sum = 0;
  long n = 0;
  while (millis() - t0 < 1000) {
    sum += readEnv();
    n++;
    delay(1);
  }
  restLevel = sum / n;

  // 4 s max contraction: all LEDs blink slowly, track the peak envelope
  peakLevel = restLevel;
  t0 = millis();
  while (millis() - t0 < 4000) {
    allLeds((millis() / 300) % 2);
    readEnv();
    if (envSlow > peakLevel) peakLevel = envSlow;
    delay(1);
  }

  float range = max(peakLevel - restLevel, MIN_RANGE);
  tGreen  = restLevel + F_GREEN  * range;
  tYellow = restLevel + F_YELLOW * range;
  tRed    = restLevel + F_RED    * range;
  allLeds(LOW);

  Serial.print("center="); Serial.print(center);
  Serial.print(" rest=");  Serial.print(restLevel);
  Serial.print(" peak=");  Serial.print(peakLevel);
  Serial.print(" tGreen="); Serial.print(tGreen);
  Serial.print(" tYellow="); Serial.print(tYellow);
  Serial.print(" tRed=");   Serial.println(tRed);
}

void setup() {
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(YELLOW_PIN, OUTPUT);
  pinMode(RED_PIN, OUTPUT);
  Serial.begin(115200);
  delay(2000);          // time to get relaxed and in position after power-up/reset
  calibrate();
}

void loop() {
  float e = readEnv();
  unsigned long now = millis();

  // each level stays on for HOLD_MS after the envelope last exceeded its threshold
  if (e > tGreen)  gUntil = now + HOLD_MS;
  if (e > tYellow) yUntil = now + HOLD_MS;
  if (e > tRed)    rUntil = now + HOLD_MS;

  bool g = now < gUntil;
  bool y = now < yUntil;
  bool r = now < rUntil;

  if (BAR_GRAPH) {
    digitalWrite(GREEN_PIN, g);
    digitalWrite(YELLOW_PIN, y);
  } else {
    digitalWrite(GREEN_PIN,  g && !y);
    digitalWrite(YELLOW_PIN, y && !r);
  }

  // red: fast blink when over the red level
  digitalWrite(RED_PIN, r ? ((millis() / BLINK_MS) % 2) : LOW);

  // Serial Plotter: envelope and red threshold
  Serial.print(e);
  Serial.print(",");
  Serial.println(tRed);

  delay(1);             // about 1 kHz sampling (a bit less with median-of-3)
}