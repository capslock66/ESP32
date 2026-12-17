// Project "gant": one SG90 servo driven by a momentary push button.
// Target: ESP32-C3 Super Mini, PlatformIO, Arduino core 2.x.

#include <Arduino.h>

// Pins
constexpr uint8_t SERVO_PIN = 5;
constexpr uint8_t BUTTON_PIN = 10;  // wired to GND, active low

// Behaviour
constexpr float MOVE_SPEED_DEG_PER_S = 90.0f;  // same speed both ways
constexpr float PRESS_ANGLE_DEG = 180.0f;

// Servo calibration: narrow the range if the servo buzzes at an end stop
constexpr uint32_t SERVO_MIN_PULSE_US = 500;   // 0 degrees
constexpr uint32_t SERVO_MAX_PULSE_US = 2400;  // 180 degrees
constexpr float SERVO_RANGE_DEG = 180.0f;

// PWM
constexpr uint8_t PWM_CHANNEL = 0;
constexpr uint32_t PWM_FREQUENCY_HZ = 50;
constexpr uint8_t PWM_RESOLUTION_BITS = 14;
constexpr uint32_t PWM_PERIOD_US = 1000000UL / PWM_FREQUENCY_HZ;

// Timing
constexpr uint32_t UPDATE_INTERVAL_MS = 20;  // one step per PWM period
constexpr uint32_t DEBOUNCE_MS = 20;
constexpr uint32_t STARTUP_SETTLE_MS = 600;  // time to reach zero at full speed

static_assert(PRESS_ANGLE_DEG >= 0.0f && PRESS_ANGLE_DEG <= SERVO_RANGE_DEG,
              "PRESS_ANGLE_DEG is outside the servo range");

float currentAngle = 0.0f;
uint32_t lastUpdateMs = 0;

bool rawState = false;
bool buttonPressed = false;
uint32_t rawChangedMs = 0;
bool waitForRelease = false;  // ignore a button already held at startup

uint32_t angleToDuty(float angle) {
  const float pulseUs =
      SERVO_MIN_PULSE_US +
      (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US) * angle / SERVO_RANGE_DEG;
  return static_cast<uint32_t>(pulseUs * (1UL << PWM_RESOLUTION_BITS) / PWM_PERIOD_US);
}

void writeAngle(float angle) {
  ledcWrite(PWM_CHANNEL, angleToDuty(angle));
}

bool isButtonDown() {
  return digitalRead(BUTTON_PIN) == LOW;
}

void updateButton(uint32_t now) {
  const bool down = isButtonDown();
  if (down != rawState) {
    rawState = down;
    rawChangedMs = now;
  }
  if (now - rawChangedMs >= DEBOUNCE_MS) {
    buttonPressed = rawState;
    if (!buttonPressed) {
      waitForRelease = false;
    }
  }
}

// Moves one step toward the target; a new target takes effect immediately.
void updateServo(uint32_t now) {
  if (now - lastUpdateMs < UPDATE_INTERVAL_MS) {
    return;
  }
  const float elapsedS = (now - lastUpdateMs) / 1000.0f;
  lastUpdateMs = now;

  const float target = (buttonPressed && !waitForRelease) ? PRESS_ANGLE_DEG : 0.0f;
  if (currentAngle == target) {
    return;
  }

  const float step = MOVE_SPEED_DEG_PER_S * elapsedS;
  if (currentAngle < target) {
    currentAngle = min(currentAngle + step, target);
  } else {
    currentAngle = max(currentAngle - step, target);
  }
  writeAngle(currentAngle);
}

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // Set the duty before attaching the pin so the first pulse commands zero.
  ledcSetup(PWM_CHANNEL, PWM_FREQUENCY_HZ, PWM_RESOLUTION_BITS);
  writeAngle(currentAngle);
  ledcAttachPin(SERVO_PIN, PWM_CHANNEL);
  delay(STARTUP_SETTLE_MS);

  waitForRelease = isButtonDown();
  rawState = waitForRelease;
  buttonPressed = waitForRelease;
  lastUpdateMs = millis();
  rawChangedMs = lastUpdateMs;
}

void loop() {
  const uint32_t now = millis();
  updateButton(now);
  updateServo(now);
}
