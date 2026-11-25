// Boe-Bot line follower v2 (Arduino UNO + Board of Education Shield)
// 5 analog IR sensors on A0..A4 (left to right = S0..S4), pointing down
// Left servo on pin 13, right servo on pin 12
//
// Main ideas:
//  1. Each sensor is normalized to 0..1000 using its own calibration.
//  2. The robot keeps an estimate of the BACKGROUND level. The "line" is
//     whatever differs from the background, so black-on-white and
//     white-on-black both work without any switch in the code.
//  3. Line position (0..4000, centre = 2000) -> error -> PD steering.
//  4. Special cases:
//       4-5 sensors on line  -> crossing / wide area: go straight
//                               (if it lasts long, the background changed: re-learn it)
//       0 sensors on line    -> small error: go straight (gap, barcode)
//                               big error (sharp turn): spin toward last side
//                               very long time: stop (end of line)

//norm[]: each sensor’s reading on the same 0 to 1000 scale
//medianValue: the middle reading, used to estimate the floor
//onCount: how many sensors see the line
//position: where the line is (0 to 4000),0,1000,2000,3000,4000

#include <Servo.h>

Servo leftServo;
Servo rightServo;

const int LEFT_SERVO_PIN  = 12;
const int RIGHT_SERVO_PIN = 13;

const int NUM_SENSORS = 5;
const int sensorPins[NUM_SENSORS] = {A0, A1, A2, A3, A4};

// ================= Settings to tune =================
const int   STOP_US    = 1500;   // servo stop pulse (trim the servos so wheels do not creep);us
const int   BASE_SPEED = 100;    // forward speed (microseconds from 1500, max useful ~200)
const int   MAX_SPEED  = 200;    // limit for each wheel
const float KP = 0.05;           // steering strength
const float KD = 0.35;           // damping (reduce wobble)
const int   LOOP_MS = 5;         // control loop period: 5ms a time

const int CONTRAST = 350;        // |value - background| above this = sensor is ON the line (0..1000)
const int NOISE    = 100;        // deviations below this get no weight in the position

const int SHARP_ERROR = 1200;    // lost line + last error bigger than this = sharp turn, spin to search

const unsigned long WIDE_ADAPT_MS = 500;   // 4-5 sensors "on" longer than this = background changed
                                           // (must be longer than the time to cross a 2 cm line!)
const unsigned long LOST_STOP_MS  = 2500;  // no line for this long = end of line, stop

const float BG_ALPHA = 0.01;     // how fast the background estimate follows lighting changes,(the whole situation) 

const int CAL_TIME_MS = 5000;    // calibration time
const bool DEBUG = true;         // print values to Serial Monitor (set false for competition)
// ====================================================

int sMin[NUM_SENSORS];           //The lowest raw reading of each sensor
int sMax[NUM_SENSORS];           //The highest raw reading of each sensor
int norm[NUM_SENSORS];           // normalized sensor values 0..1000
float bg = 500;                  // estimated background level (0..1000)

int  onCount = 0;                // how many sensors see something different from the background
int  position = 2000;            // line position 0..4000
int  medianValue = 500;          // median of the 5 normalized values

int  lastError = 0;
bool havePrev = false;           // false = skip the D term for one loop
unsigned long wideSince = 0;     //The time when “4 or 5 sensors on” started (0 = not happening)
unsigned long lostSince = 0;     //The time when “no line seen” started (0 = not happening)
unsigned long lastPrint = 0;     //The last time the robot printed to the Serial Monitor
bool finished = false;           //Becomes true when the robot decides the line has ended

void setWheels(int leftSpeed, int rightSpeed) {
  // positive = forward; the right servo is mirrored
  leftSpeed  = constrain(leftSpeed,  -MAX_SPEED, MAX_SPEED);
  rightSpeed = constrain(rightSpeed, -MAX_SPEED, MAX_SPEED);
  leftServo.writeMicroseconds(STOP_US + leftSpeed);
  rightServo.writeMicroseconds(STOP_US - rightSpeed);
}
//To distinguish the line and the background by medianvalue
int medianOf5(int a[]) {
  int t[NUM_SENSORS];    //Including 5 box(t)
  for (int i = 0; i < NUM_SENSORS; i++) t[i] = a[i];
  for (int i = 1; i < NUM_SENSORS; i++) {          // insertion sort
    int key = t[i];
    int j = i - 1;
    while (j >= 0 && t[j] > key) { t[j + 1] = t[j]; j--; }
    t[j + 1] = key;
  }
  return t[NUM_SENSORS / 2];
}


// Reads all sensors, normalizes them, and updates onCount, position, medianValue
void readSensors() {
  long weighted = 0;
  long totalW = 0;

  for (int i = 0; i < NUM_SENSORS; i++) {
    analogRead(sensorPins[i]);                      // dummy read (lets the ADC settle)
    long sum = 0;
     for (int s = 0; s < 4; s++) sum += analogRead(sensorPins[i]);
     int raw = sum / 4;                              // average of 4 readings
    //int raw = analogRead(sensorPins[i]);
    int range = sMax[i] - sMin[i];
    if (range < 1) range = 1;
    norm[i] = constrain((long)(raw - sMin[i]) * 1000L / range, 0, 1000);
  }
  medianValue = medianOf5(norm);

  onCount = 0;
  for (int i = 0; i < NUM_SENSORS; i++) {
    int absDev = abs(norm[i] - (int)bg);
    if (absDev > CONTRAST) onCount++;
    int w = absDev - NOISE;
    if (w < 0) w = 0;
    weighted += (long)w * i * 1000L;
    totalW += w;
  }
  position = (totalW > 0) ? (int)(weighted / totalW) : 2000;
}


void calibrate() {
  for (int i = 0; i < NUM_SENSORS; i++) { sMin[i] = 1023; sMax[i] = 0; }
  Serial.println(F("CALIBRATION: slide the robot by hand across the line and the floor..."));
  unsigned long start = millis();
  while (millis() - start < CAL_TIME_MS) {
    for (int i = 0; i < NUM_SENSORS; i++) {
      int v = analogRead(sensorPins[i]);
      if (v < sMin[i]) sMin[i] = v;
      if (v > sMax[i]) sMax[i] = v;
    }
  }
  for (int i = 0; i < NUM_SENSORS; i++) {
    Serial.print(F("S")); Serial.print(i);
    Serial.print(F(" min=")); Serial.print(sMin[i]);
    Serial.print(F(" max=")); Serial.println(sMax[i]);
    if (sMax[i] - sMin[i] < 80) Serial.println(F("  WARNING: small range! Lower the sensor or check wiring."));
  }
}


// Learn the starting background: robot is standing still on the start line
void learnBackground() {
  long sum = 0;
  int n = 0;
  unsigned long start = millis();
  while (millis() - start < 500) {
    int tmp[NUM_SENSORS];
    for (int i = 0; i < NUM_SENSORS; i++) {
      int raw = analogRead(sensorPins[i]);
      int range = max(sMax[i] - sMin[i], 1);
      tmp[i] = constrain((long)(raw - sMin[i]) * 1000L / range, 0, 1000);
    }
    sum += medianOf5(tmp);
    n++;
    delay(5);
  }
  bg = (float)sum / n;
}



void followLine() {
  int error = position - 2000;                     // negative = line on the left
  int derivative = havePrev ? (error - lastError) : 0;
  int correction = (int)(KP * error + KD * derivative);

  lastError = error;
  havePrev = true;

  // Line on the right (error > 0): left wheel faster, right wheel slower.
  // For large errors the inner wheel can reverse (sharp turn).
  setWheels(BASE_SPEED + correction, BASE_SPEED - correction);
}

void goStraight() {
  setWheels(BASE_SPEED, BASE_SPEED);
}



void setup() {
  Serial.begin(115200);
  leftServo.attach(LEFT_SERVO_PIN);
  rightServo.attach(RIGHT_SERVO_PIN);
  setWheels(0, 0);

  delay(1000);
  calibrate();
  Serial.println(F("Place the robot on the start line, centred. Starting in 3 s."));
  delay(2500);
  learnBackground();
  Serial.print(F("Background level = ")); Serial.println(bg);
}

void loop() {
  if (finished) { setWheels(0, 0); return; }

  readSensors();
  unsigned long now = millis();

  if (onCount >= 1 && onCount <= 3) {
    // ---- Normal following ----
    wideSince = 0;
    lostSince = 0;
    followLine();
    bg += BG_ALPHA * (medianValue - bg);           // slowly follow lighting drift

  } else if (onCount >= 4) {
    // ---- Crossing or wide area: keep going straight ----
    lostSince = 0;
    if (wideSince == 0) wideSince = now;
    if (now - wideSince > WIDE_ADAPT_MS) {
      bg = medianValue;                            // field changed colour: learn the new background
      wideSince = 0;
    }
    goStraight();
    lastError = 0;
    havePrev = false;

  } else {
    // ---- No line seen ----
    wideSince = 0;
    if (lostSince == 0) lostSince = now;

    if (abs(lastError) >= SHARP_ERROR) {
      // Line left the sensor array at one side: sharp turn, spin toward that side
      if (lastError > 0) setWheels(BASE_SPEED, -BASE_SPEED);   // spin right
      else               setWheels(-BASE_SPEED, BASE_SPEED);   // spin left
    } else {
      goStraight();                                // gap, barcode, or end of line
    }
    havePrev = false;

    if (now - lostSince > LOST_STOP_MS) {
      finished = true;                             // end of line (add a visual signal here)
    }
  }

  if (DEBUG && now - lastPrint > 200) {
    lastPrint = now;
    for (int i = 0; i < NUM_SENSORS; i++) { Serial.print(norm[i]); Serial.print(' '); }
    Serial.print(F("| bg=")); Serial.print((int)bg);
    Serial.print(F(" on=")); Serial.print(onCount);
    Serial.print(F(" pos=")); Serial.println(position);
  }

  delay(LOOP_MS);
}
