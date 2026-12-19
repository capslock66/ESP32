// Projet « gant » : un servo SG90 piloté par un bouton poussoir momentané.
// Cible : ESP32-C3 Super Mini, PlatformIO, core Arduino 2.x.
//
// Comportement :
//   - Au démarrage, le servo est commandé à 0 degré.
//   - Tant que le bouton est maintenu, le servo va à PRESS_ANGLE_DEG.
//   - Au relâchement du bouton, le servo revient à 0 degré.
//   - Les deux mouvements ont la même vitesse (MOVE_SPEED_DEG_PER_S).

#include <Arduino.h>

// ---- Broches ----

// Broche GPIO du signal de commande du servo (fil orange du SG90).
constexpr uint8_t SERVO_PIN = 5;

// Broche GPIO du bouton poussoir, relié à GND : lue à LOW quand le bouton est appuyé
// (pull-up interne activé dans setup()).
constexpr uint8_t BUTTON_PIN = 10;

// ---- Comportement ----

// Vitesse du servo, en degrés par seconde, identique à l'aller et au retour.
// Avec 120, un mouvement de 90 degrés dure environ 0,75 s. Le SG90 ne dépasse guère
// 600 degrés par seconde : au-delà, il ne suit plus la consigne.
constexpr float MOVE_SPEED_DEG_PER_S = 120.0f;

// Angle cible, en degrés, tant que le bouton est appuyé. Doit rester compris entre 0 et
// SERVO_RANGE_DEG (vérifié à la compilation par le static_assert ci-dessous).
constexpr float PRESS_ANGLE_DEG = 80.0f;

// ---- Calibration du servo ----
// MIN correspond à 0 degré et MAX à SERVO_RANGE_DEG ; les angles intermédiaires sont
// interpolés linéairement. MIN est relevé à 800 µs (nominal SG90 : 500 µs) car le servo
// tremblait contre sa butée mécanique à 500 µs. Si le servo tremble encore à 0 degré,
// augmenter MIN (par pas de 50 à 100 µs, soit environ 5 à 9 degrés). MAX ne fixe ici que
// l'échelle : avec PRESS_ANGLE_DEG à 90 degrés, la largeur d'impulsion maximale
// réellement envoyée est d'environ 1600 µs.

// Largeur d'impulsion, en microsecondes, qui correspond à 0 degré.
constexpr uint32_t SERVO_MIN_PULSE_US = 800;

// Largeur d'impulsion, en microsecondes, qui correspond à SERVO_RANGE_DEG (échelle).
constexpr uint32_t SERVO_MAX_PULSE_US = 2400;

// Angle, en degrés, associé à SERVO_MAX_PULSE_US. Borne haute de tous les angles du programme.
constexpr float SERVO_RANGE_DEG = 180.0f;

// ---- PWM (périphérique LEDC de l'ESP32) ----

// Numéro du canal LEDC utilisé pour le signal du servo.
constexpr uint8_t PWM_CHANNEL = 0;

// Fréquence du signal PWM, en hertz : 50 Hz est la norme des servos (période de 20 ms).
constexpr uint32_t PWM_FREQUENCY_HZ = 50;

// Résolution du rapport cyclique, en bits : 14 bits donnent 16384 pas par période,
// soit environ 1,2 µs par pas.
constexpr uint8_t PWM_RESOLUTION_BITS = 14;

// Durée d'une période PWM, en microsecondes, déduite de la fréquence (20000 µs à 50 Hz).
constexpr uint32_t PWM_PERIOD_US = 1000000UL / PWM_FREQUENCY_HZ;

// ---- Temporisation ----

// Intervalle minimal entre deux pas du servo, en millisecondes : un pas par période PWM,
// car le servo ne lit qu'une nouvelle consigne toutes les 20 ms.
constexpr uint32_t UPDATE_INTERVAL_MS = 20;

// Durée, en millisecondes, pendant laquelle la lecture du bouton doit rester stable avant
// d'être acceptée (filtre anti-rebond).
constexpr uint32_t DEBOUNCE_MS = 20;

// Pause au démarrage, en millisecondes, pour laisser le servo atteindre la position zéro
// à sa propre vitesse (le SG90 n'a pas de retour de position).
constexpr uint32_t STARTUP_SETTLE_MS = 600;

// Vérification à la compilation : l'angle d'appui doit rester dans la plage du servo.
static_assert(PRESS_ANGLE_DEG >= 0.0f && PRESS_ANGLE_DEG <= SERVO_RANGE_DEG,
              "PRESS_ANGLE_DEG is outside the servo range");

// ---- État du servo ----

// Dernier angle envoyé au servo, en degrés (0 au démarrage). Sert de position estimée :
// le SG90 ne renvoie pas sa position réelle.
float currentAngle = 0.0f;

// Instant, en millisecondes (millis()), du dernier pas du servo. Sert à calculer le temps
// écoulé et donc la taille du prochain pas.
uint32_t lastUpdateMs = 0;

// ---- État du bouton ----

// Dernière lecture brute du bouton, avant filtrage (true = appuyé).
bool rawState = false;

// État du bouton après filtre anti-rebond (true = appuyé). C'est cet état qui pilote le servo.
bool buttonPressed = false;

// Instant, en millisecondes (millis()), du dernier changement de la lecture brute.
// Sert à mesurer la durée de stabilité pour le filtre anti-rebond.
uint32_t rawChangedMs = 0;

// true tant qu'un bouton déjà maintenu au démarrage n'a pas été relâché : le servo l'ignore
// pour ne pas bouger sans nouvel appui.
bool waitForRelease = false;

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
