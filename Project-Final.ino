#include <Servo.h>

// ---------- PINS ----------
const int TRIG_PIN        = 12;
const int ECHO_PIN        = 11;

const int JAW_SERVO_PIN   = 9;
const int BROW_SERVO_PIN  = 10;
const int HAND_SERVO_PIN  = 6;

const int LDR_PIN         = A0;   // photoresistor divider

// ---------- OBJECTS ----------
Servo jawServo;
Servo browServo;
Servo handServo;

// ---------- ULTRASONIC SETTINGS ----------
const int DISTANCE_THRESHOLD    = 10;      // cm – trigger distance
const unsigned long COOLDOWN_MS = 8000;    // ms between triggers

// ---------- JAW ANGLES ----------
const int JAW_CLOSED = 90;
const int JAW_MEDIUM = 70;
const int JAW_WIDE   = 60;

// ---------- EYEBROW ANGLES ----------
const int BROW_NEUTRAL = 90;
const int BROW_HIGH    = 105;

// ---------- HAND ANGLES ----------
const int HAND_MIN_ANGLE = 0;
const int HAND_MAX_ANGLE = 90;

// ---------- AUDIO TIMELINE KEYFRAMES (0–10 s ORIGINAL) ----------
struct FaceKeyframe {
  unsigned long t;   // time from start (ms) BEFORE scaling
  int jawAngle;
  int browAngle;
};

FaceKeyframe frames[] = {
  // "The courageous fallen, the anguished fallen."
  {   0, JAW_CLOSED, BROW_NEUTRAL},
  { 200, JAW_MEDIUM, BROW_NEUTRAL},
  { 400, JAW_CLOSED, BROW_NEUTRAL},
  { 600, JAW_MEDIUM, BROW_NEUTRAL},
  { 900, JAW_WIDE,   BROW_HIGH},
  {1200, JAW_CLOSED, BROW_NEUTRAL},

  // "Their lives have meaning because we the living refuse to forget them."
  {1500, JAW_MEDIUM, BROW_NEUTRAL},
  {1900, JAW_CLOSED, BROW_NEUTRAL},
  {2200, JAW_MEDIUM, BROW_NEUTRAL},
  {2600, JAW_WIDE,   BROW_HIGH},
  {3000, JAW_CLOSED, BROW_NEUTRAL},

  // "And as we ride to certain death, we trust our successors to do the same for us."
  {3400, JAW_MEDIUM, BROW_NEUTRAL},
  {3800, JAW_WIDE,   BROW_HIGH},
  {4200, JAW_MEDIUM, BROW_NEUTRAL},
  {4600, JAW_CLOSED, BROW_NEUTRAL},
  {4900, JAW_MEDIUM, BROW_NEUTRAL},
  {5200, JAW_WIDE,   BROW_HIGH},
  {5600, JAW_CLOSED, BROW_NEUTRAL},

  // "Because my soldiers do not buckle or yield when faced with the cruelty of this world."
  {5900, JAW_MEDIUM, BROW_NEUTRAL},
  {6200, JAW_WIDE,   BROW_HIGH},
  {6600, JAW_MEDIUM, BROW_NEUTRAL},
  {6900, JAW_CLOSED, BROW_NEUTRAL},
  {7200, JAW_WIDE,   BROW_HIGH},
  {7600, JAW_CLOSED, BROW_NEUTRAL},

  // "My soldiers push forward. My soldiers scream out. My soldiers rage!"
  {7900, JAW_MEDIUM, BROW_NEUTRAL},
  {8200, JAW_WIDE,   BROW_HIGH},
  {8500, JAW_CLOSED, BROW_NEUTRAL},
  {8800, JAW_WIDE,   BROW_HIGH},
  {9100, JAW_CLOSED, BROW_NEUTRAL},
  {9400, JAW_WIDE,   BROW_HIGH},
  {9800, JAW_CLOSED, BROW_NEUTRAL}
};

const int NUM_FRAMES = sizeof(frames) / sizeof(FaceKeyframe);
const unsigned long BASE_DURATION_MS = 10000;  // 0–10 s original

// ---------- TIMING SCALE FOR AUDIO ----------
const float TIME_SCALE   = 2.5;          // adjust so BASE_DURATION_MS * TIME_SCALE ≈ audio length
const unsigned long START_DELAY_MS = 1000; // time to hit PLAY after trigger

unsigned long ANIM_DURATION_MS = (unsigned long)(BASE_DURATION_MS * TIME_SCALE);

// ---------- STATE (FACE ANIMATION) ----------
unsigned long lastTriggerTime = 0;
bool animationRunning = false;
unsigned long animStartTime = 0;
int currentFrame = 0;
bool framesScaled = false;

// ---------- STATE (HAND / LDR) ----------
int lightThreshold = 500;   // auto‑tuned in setup

void setup() {
  Serial.begin(9600);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  jawServo.attach(JAW_SERVO_PIN);
  browServo.attach(BROW_SERVO_PIN);
  handServo.attach(HAND_SERVO_PIN);

  jawServo.write(JAW_CLOSED);
  browServo.write(BROW_NEUTRAL);
  handServo.write(HAND_MIN_ANGLE);

  // Quick ambient-light calibration for LDR
  long sum = 0;
  for (int i = 0; i < 20; i++) {
    sum += analogRead(LDR_PIN);
    delay(10);
  }
  int ambient = sum / 20;
  lightThreshold = ambient - 100;
  if (lightThreshold < 50) lightThreshold = 50;

  Serial.print("LDR ambient = ");
  Serial.print(ambient);
  Serial.print(", threshold = ");
  Serial.println(lightThreshold);

  Serial.println("Full animatronic (jaw + brow + hand) ready.");
}

void loop() {
  unsigned long now = millis();

  // ----- 1) FACE: ULTRASONIC-TRIGGERED AUDIO ANIMATION -----
  if (!animationRunning) {
    int d = getDistanceCm();
    if (d > 0 && d < DISTANCE_THRESHOLD &&
        (now - lastTriggerTime) > COOLDOWN_MS) {

      Serial.print("Person detected at ");
      Serial.print(d);
      Serial.println(" cm");
      Serial.println("START AUDIO ON LAPTOP NOW!");

      startFaceAnimation();
      lastTriggerTime = now;
    }
  } else {
    updateFaceAnimation();
  }

  // ----- 2) HAND: PHOTORESISTOR-CONTROLLED SERVO (INDEPENDENT) -----
  int lightValue = analogRead(LDR_PIN);

  if (lightValue < lightThreshold) {
    handServo.write(HAND_MAX_ANGLE);  // hand up when covered
  } else {
    handServo.write(HAND_MIN_ANGLE);  // hand down in normal light
  }

  delay(20);
}

// ---------- ULTRASONIC ----------
int getDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  if (duration == 0) return -1;

  int distance = duration * 0.034 / 2;
  return distance;
}

// ---------- FACE ANIMATION CONTROL ----------
void startFaceAnimation() {
  if (!framesScaled) {
    for (int i = 0; i < NUM_FRAMES; i++) {
      frames[i].t = (unsigned long)(frames[i].t * TIME_SCALE);
    }
    ANIM_DURATION_MS = (unsigned long)(BASE_DURATION_MS * TIME_SCALE);
    framesScaled = true;
  }

  animationRunning = true;
  animStartTime = millis() + START_DELAY_MS;  // delay so you can press PLAY
  currentFrame = 0;

  jawServo.write(JAW_CLOSED);
  browServo.write(BROW_NEUTRAL);
}

void updateFaceAnimation() {
  long elapsed = (long)millis() - (long)animStartTime;

  if (elapsed < 0) {
    jawServo.write(JAW_CLOSED);
    browServo.write(BROW_NEUTRAL);
    return;
  }

  if ((unsigned long)elapsed > ANIM_DURATION_MS) {
    animationRunning = false;
    jawServo.write(JAW_CLOSED);
    browServo.write(BROW_NEUTRAL);
    Serial.println("Face animation finished; ready for next person.");
    return;
  }

  while (currentFrame < NUM_FRAMES &&
         (unsigned long)elapsed >= frames[currentFrame].t) {

    jawServo.write(frames[currentFrame].jawAngle);
    browServo.write(frames[currentFrame].browAngle);
    currentFrame++;
  }
}
