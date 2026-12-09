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
const int   MIN_SPEED  = 45;     // slowest forward speed inside a sharp turn
const int   MAX_SPEED  = 200;    // limit for each wheel
const float KP = 0.05;           // steering strength
const float KD = 0.35;           // damping (reduce wobble)
const int   LOOP_MS = 5;         // control loop period: 5ms a time

const int CONTRAST = 350;        // |value - background| above this = sensor is ON the line (0..1000)
const int NOISE    = 100;        // deviations below this get no weight in the position

const int SIDE_ERROR   = 500;    // |error| above this: remember the side where the line is
const int CENTER_ERROR = 250;    // |error| below this: forget the side (line is centred)

const unsigned long WIDE_ADAPT_MS     = 500;   // 5 sensors "on" longer than this = background changed (fallback)
const unsigned long LOST_STOP_MS      = 2500;  // no line for this long (after a line was seen) = end of line, stop
const unsigned long START_ZONE_MAX_MS = 8000;  // safety: no line found at all within this time = stop
const int FLIP_CONFIRM = 3;                    // loops that must agree before the colour change is accepted

const float BG_ALPHA = 0.01;     // how fast the background estimate follows lighting changes,(the whole situation) 

const int CAL_TIME_MS = 5000;    // calibration time
const bool DEBUG = true;         // print values to Serial Monitor (set false for competition)
// ====================================================

int sMin[NUM_SENSORS];           //The lowest raw reading of each sensor
int sMax[NUM_SENSORS];           //The highest raw reading of each sensor
int norm[NUM_SENSORS];           // normalized sensor values 0..1000
float bg = 500;                  // estimated background level (0..1000)

int  onCount = 0;                // how many sensors see something different from the background
byte mask = 0;                   // which sensors are on (bit i = sensor Si)
byte lastMask = 0;               // mask of the last normal line frame
int  position = 2000;            // line position 0..4000
int  medianValue = 500;          // median of the 5 normalized values

int  lastError = 0;
float dFiltered = 0;
bool havePrev = false;           // false = skip the D term for one loop
int   lastSide = 0;              // -1 line was on the left, +1 on the right, 0 centred/unknown
bool  lineSeen = false;          // true after the first normal line frame
int   flipCount = 0;
char  mode = '-';

unsigned long startTime = 0;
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

void goStraight() {
  setWheels(BASE_SPEED, BASE_SPEED);
}

//To distinguish the line and the background by medianvalue
int medianOf5(int a[]) {
  int t[NUM_SENSORS];    //Including 5 box(t)
  for (int i = 0; i < NUM_SENSORS; i++) t[i] = a[i];
  for (int i = 1; i < NUM_SENSORS; i++) {          
    int key = t[i];
    int j = i - 1;
    while (j >= 0 && t[j] > key) { t[j + 1] = t[j]; j--; }
    t[j + 1] = key;
  }
  return t[NUM_SENSORS / 2];
}

// Averaged raw reading of one sensor (dummy read + 4 readings)
int readRaw(int i) {
  analogRead(sensorPins[i]);                       // dummy read (lets the ADC settle)
  long sum = 0;
  for (int s = 0; s < 4; s++) sum += analogRead(sensorPins[i]);
  return (int)(sum / 4);
}

// Fills norm[] with values 0..1000
void sampleSensors() {
  for (int i = 0; i < NUM_SENSORS; i++) {
    int raw = readRaw(i);
    int range = sMax[i] - sMin[i];
    if (range < 1) range = 1;
    norm[i] = constrain((long)(raw - sMin[i]) * 1000L / range, 0, 1000);
  }
}

// Reads all sensors, normalizes them, and updates onCount, position, medianValue
void readSensors() {
  sampleSensors();
  medianValue = medianOf5(norm);
  
  long weighted = 0;
  long totalW = 0;
  onCount = 0;
  mask = 0;
  for (int i = 0; i < NUM_SENSORS; i++) {
    int absDev = abs(norm[i] - (int)bg);
    if (absDev > CONTRAST) { onCount++; mask |= (1 << i); }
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
      int v = readRaw(i);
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
    sampleSensors();
    sum += medianOf5(norm);
    n++;
    delay(5);
  }
  bg = (float)sum / n;
}


void steer(int error){
  int derivative = 0;
  if (havePrev) derivative = error - lastError;
  else dFiltered = 0;
  dFiltered += D_FILTER * (derivative - dFiltered);
  
  int correction = (int)(KP * error + KD * derivative);
  if (error > EDGE_ERROR)       correction += EDGE_BOOST;
  else if (error < -EDGE_ERROR) correction -= EDGE_BOOST;

  // Slow down when the line is far from the centre
  int speed = BASE_SPEED - (int)(SLOWDOWN * abs(error));
  if (speed < MIN_SPEED) speed = MIN_SPEED;

  // Remember on which side the line was (used when the line is lost)
  if (error >= SIDE_ERROR)            lastSide = 1;
  else if (error <= -SIDE_ERROR)      lastSide = -1;
  else if (abs(error) < CENTER_ERROR) lastSide = 0;
  
  lastError = error;
  havePrev = true;

  // Line on the right (error > 0): left wheel faster, right wheel slower.
  setWheels(BASE_SPEED + correction, BASE_SPEED - correction);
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
  startTime = millis();
}

void loop() {
  if (finished) { setWheels(0, 0); return; }

  readSensors();
  unsigned long now = millis();

  // Colour change: the sensors that were on the line are now off, and 3-4 others are on
  bool fieldChange = (onCount >= 3 && onCount <= 4 && lastMask != 0 && (mask & lastMask) == 0);

  if (fieldChange) {
    // ---- Line changed colour (for example, entering or leaving the black rectangle) ----
    mode = 'F';
    lostSince = 0;
    wideSince = 0;
    flipCount++;
    goStraight();
    havePrev = false;
    if (flipCount >= FLIP_CONFIRM) {
      bg = medianValue;            // learn the new background at once
      flipCount = 0;
      lastMask = 0;
    }

  } else {
    flipCount = 0;

  if (onCount >= 1 && onCount <= 3) {
    // ---- Normal following ----
    wideSince = 0;
    lostSince = 0;
    lineSeen = true;
    steer(position - 2000);
    lastMask = mask;
    bg += BG_ALPHA * (medianValue - bg);           // slowly follow lighting drift

  } else if (onCount == 4) {
      // ---- 4 sensors on: a corner arm lying along the sensor array ----
      mode = 'K';
      wideSince = 0;
      lostSince = 0;
      lineSeen = true;
      int error = position - 2000;
      if ((mask & 0x10) == 0)      error = -2000;  // S4 off: the arm goes to the left
      else if ((mask & 0x01) == 0) error = 2000;   // S0 off: the arm goes to the right
      steer(error);

  } else if (onCount == 5) {
      // ---- All 5 on: crossing (or a new field): go straight ----
      mode = 'C';
      lostSince = 0;
      if (wideSince == 0) wideSince = now;
      if (now - wideSince > WIDE_ADAPT_MS) {
        bg = medianValue;                          // fallback: field changed colour
        wideSince = 0;
      }
      goStraight();
      lastError = 0;
      lastSide = 0;
      havePrev = false;

  }  else {
    // ---- No line seen ----
    wideSince = 0;
    bg += BG_ALPHA * (medianValue - bg);         // follow the floor in blank areas
    
    if (!lineSeen) {
      // Start zone: no line yet, just drive straight (with a safety limit)
      mode = 'S';
      goStraight();
      if (now - startTime > START_ZONE_MAX_MS) finished = true;
    } else {
      mode = 'L';
      if (lostSince == 0) lostSince = now;
      if (lastSide > 0)      setWheels(SPIN_SPEED, -SPIN_SPEED);   // spin right
      else if (lastSide < 0) setWheels(-SPIN_SPEED, SPIN_SPEED);   // spin left
      else                   goStraight();                         // gap, barcode, or end of line
    havePrev = false;
    if (now - lostSince > LOST_STOP_MS) finished = true;                             // end of line (add a visual signal here)
    }
  }
 }

 
  if (DEBUG && now - lastPrint > 200) {
    lastPrint = now;
    for (int i = 0; i < NUM_SENSORS; i++) { Serial.print(norm[i]); Serial.print(' '); }
    Serial.print(F("| bg=")); Serial.print((int)bg);
    Serial.print(F(" on=")); Serial.print(onCount);
    Serial.print(F(" pos=")); Serial.println(position);
    Serial.print(F(" mode=")); Serial.print(mode);
    Serial.print(F(" side=")); Serial.println(lastSide);
  }

  delay(LOOP_MS);
}
