// Projet « gant » : un servo SG90 piloté par un bouton poussoir momentané.
// Cible : ESP32-C3 Super Mini, PlatformIO, core Arduino 2.x.
//
// Comportement :
//   - Au démarrage, le servo est commandé à 0 degré.
//   - Tant que le bouton est maintenu, le servo va à PRESS_ANGLE_DEG.
//   - Au relâchement du bouton, le servo revient à 0 degré.
//   - Les deux mouvements ont la même vitesse (MOVE_SPEED_DEG_PER_S).

#include <Arduino.h>

// Broches
constexpr uint8_t SERVO_PIN = 5;
constexpr uint8_t BUTTON_PIN = 10;  // relié à GND, actif à l'état bas

// Comportement
constexpr float MOVE_SPEED_DEG_PER_S = 120.0f;  // même vitesse à l'aller et au retour
constexpr float PRESS_ANGLE_DEG = 180.0f;

// Calibration du servo : la plage est volontairement réduite pour que le servo ne
// force pas contre ses butées mécaniques (il tremblait à 500 µs). Si le servo
// tremble encore, augmenter MIN (par pas de 50 à 100 µs, environ 5 à 9 degrés)
// ou diminuer MAX. Pour retrouver toute la course, revenir à 500 / 2400.
constexpr uint32_t SERVO_MIN_PULSE_US = 800;   // position « 0 degré » du programme
constexpr uint32_t SERVO_MAX_PULSE_US = 2400;  // position « 180 degrés » du programme
constexpr float SERVO_RANGE_DEG = 180.0f;

// PWM
constexpr uint8_t PWM_CHANNEL = 0;
constexpr uint32_t PWM_FREQUENCY_HZ = 50;
constexpr uint8_t PWM_RESOLUTION_BITS = 14;
constexpr uint32_t PWM_PERIOD_US = 1000000UL / PWM_FREQUENCY_HZ;

// Temporisation
constexpr uint32_t UPDATE_INTERVAL_MS = 20;  // un pas par période PWM
constexpr uint32_t DEBOUNCE_MS = 20;
constexpr uint32_t STARTUP_SETTLE_MS = 600;  // temps pour atteindre zéro à pleine vitesse

static_assert(PRESS_ANGLE_DEG >= 0.0f && PRESS_ANGLE_DEG <= SERVO_RANGE_DEG,
              "PRESS_ANGLE_DEG is outside the servo range");

// État du servo
float currentAngle = 0.0f;   // dernier angle envoyé au servo, en degrés
uint32_t lastUpdateMs = 0;   // instant du dernier pas du servo

// État du bouton
bool rawState = false;        // dernière lecture brute (true = appuyé)
bool buttonPressed = false;   // état filtré anti-rebond (true = appuyé)
uint32_t rawChangedMs = 0;    // instant du dernier changement brut
bool waitForRelease = false;  // ignore un bouton déjà maintenu au démarrage

//----------------------------------------------------------------------------------------------
/**
 * Convertit un angle de servo en valeur de rapport cyclique PWM.
 *
 * L'angle est converti linéairement en largeur d'impulsion entre
 * SERVO_MIN_PULSE_US et SERVO_MAX_PULSE_US, puis exprimé en fraction de la
 * période PWM.
 *
 * @param angle Angle du servo en degrés, de 0 à SERVO_RANGE_DEG.
 * @return Valeur de rapport cyclique pour ledcWrite(), sur PWM_RESOLUTION_BITS bits.
 */
uint32_t angleToDuty(float angle) {
  const float pulseUs =
      SERVO_MIN_PULSE_US +
      (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US) * angle / SERVO_RANGE_DEG;
  return static_cast<uint32_t>(pulseUs * (1UL << PWM_RESOLUTION_BITS) / PWM_PERIOD_US);
}

//----------------------------------------------------------------------------------------------

/**
 * Envoie un angle au servo.
 *
 * Écrit seulement le rapport cyclique PWM. Ne met pas à jour currentAngle.
 *
 * @param angle Angle du servo en degrés, de 0 à SERVO_RANGE_DEG.
 */
void sendAngleToServo(float angle) {
  ledcWrite(PWM_CHANNEL, angleToDuty(angle));
}

//----------------------------------------------------------------------------------------------

/**
 * Lit la broche du bouton, sans anti-rebond.
 *
 * @return true si le bouton est appuyé (broche tirée à GND), false sinon.
 */
bool isButtonDown() {
  return digitalRead(BUTTON_PIN) == LOW;
}

//----------------------------------------------------------------------------------------------

/**
 * Met à jour l'état filtré du bouton. À appeler à chaque tour de loop().
 *
 * Un changement n'est retenu dans buttonPressed qu'après que la lecture brute
 * est restée stable pendant DEBOUNCE_MS. Au relâchement du bouton,
 * waitForRelease est remis à false : un bouton maintenu au démarrage est donc
 * ignoré jusqu'à son relâchement.
 *
 * @param now Instant courant en millisecondes, fourni par millis().
 */
void debounceButton(uint32_t now) {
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

//----------------------------------------------------------------------------------------------

/**
 * Fait avancer le servo d'un pas vers sa cible. À appeler à chaque tour de loop().
 *
 * La cible est PRESS_ANGLE_DEG tant que le bouton est appuyé (sauf s'il était
 * déjà maintenu au démarrage), et 0 degré sinon. Un pas est fait au plus toutes
 * les UPDATE_INTERVAL_MS, et sa taille vaut MOVE_SPEED_DEG_PER_S multiplié par
 * le temps écoulé. Une nouvelle cible est prise en compte immédiatement, même
 * en plein mouvement.
 *
 * @param now Instant courant en millisecondes, fourni par millis().
 */
void stepServoTowardTarget(uint32_t now) {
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
  sendAngleToServo(currentAngle);
}

//----------------------------------------------------------------------------------------------

/**
 * Point d'entrée Arduino, appelé une fois au démarrage.
 *
 * Configure le port série, l'entrée du bouton (pull-up interne) et le canal
 * PWM. Le rapport cyclique de 0 degré est défini avant d'attacher la broche,
 * pour que la première impulsion commande déjà zéro, puis il est réécrit
 * après l'attachement : l'attachement peut réinitialiser le canal, et la
 * boucle n'écrit plus rien tant que l'angle courant égale la cible. Attend
 * ensuite STARTUP_SETTLE_MS que le servo atteigne zéro (à sa propre vitesse :
 * le SG90 n'a pas de retour de position). Un bouton déjà maintenu est
 * ignoré jusqu'à son relâchement.
 */
void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // Définir le rapport cyclique avant d'attacher la broche : la première impulsion commande zéro.
  ledcSetup(PWM_CHANNEL, PWM_FREQUENCY_HZ, PWM_RESOLUTION_BITS);
  sendAngleToServo(currentAngle);
  ledcAttachPin(SERVO_PIN, PWM_CHANNEL);
  sendAngleToServo(currentAngle);  // réécrit après l'attachement, au cas où il réinitialise le canal
  delay(STARTUP_SETTLE_MS);

  waitForRelease = isButtonDown();
  rawState = waitForRelease;
  buttonPressed = waitForRelease;
  lastUpdateMs = millis();
  rawChangedMs = lastUpdateMs;
}

//----------------------------------------------------------------------------------------------

/**
 * Boucle principale Arduino, appelée en continu après setup().
 *
 * Non bloquante : lit le bouton, puis fait avancer le servo d'un pas si
 * l'intervalle est écoulé.
 */
void loop() {
  const uint32_t now = millis();
  debounceButton(now);
  stepServoTowardTarget(now);
}
