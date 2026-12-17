# PlatformIO

2026-12-13

VS Code étant installé, ce guide couvre PlatformIO pour le projet « gant » sur ESP32-C3 Super Mini.

## 1. Installer ou mettre à jour PlatformIO

L'extension s'appelle **PlatformIO IDE**. Elle contient PlatformIO Core, qui n'est pas à installer séparément ([guide officiel](https://docs.piolabs.com/guides/ide/vscode)).

### Installation

1. Vérifier que Git est présent : `git --version` dans un terminal. Sinon, l'installer.
2. Dans VS Code, ouvrir la vue Extensions (`Ctrl+Shift+X`).
3. Chercher `PlatformIO IDE` (éditeur : PlatformIO) et cliquer sur **Install**.
4. Attendre la fin de l'installation de PlatformIO Core, puis redémarrer VS Code si demandé.
5. Contrôle : l'icône PlatformIO apparaît dans la barre latérale et la barre d'état montre les boutons Build et Upload.

### Ouvrir un terminal PlatformIO

La commande `pio` n'est pas disponible dans les terminaux ordinaires de VS Code (PowerShell, cmd, Git Bash). Elle l'est dans un terminal ouvert par PlatformIO :

1. Cliquer sur l'icône **PlatformIO** dans la barre latérale.
2. Dans **Quick Access**, ouvrir le groupe **Miscellaneous**.
3. Cliquer sur **New Terminal** (ou **PlatformIO Core CLI**).

Dans ce terminal, `pio --version` doit afficher la version de PlatformIO Core.

### Mise à jour

| Élément | Comment |
| --- | --- |
| Extension | Vue Extensions > PlatformIO IDE > **Update** (si le bouton est présent), puis recharger VS Code |
| PlatformIO Core | Icône PlatformIO > Quick Access > Miscellaneous > **Upgrade PlatformIO Core**, ou `pio upgrade` dans un terminal PlatformIO |
| Plateformes et bibliothèques du projet | Dans un terminal PlatformIO, dossier du projet : `pio pkg update` |

## 2. Configurer le projet pour l'ESP32-C3 Super Mini

La Super Mini se configure avec la carte **ESP32-C3-DevKitM-1** ([fiche PlatformIO](https://docs.platformio.org/en/latest/boards/espressif32/esp32-c3-devkitm-1.html)), plus deux options pour le port USB natif.

### Créer le projet

1. Cliquer sur **PlatformIO Home** (barre d'état), puis **New Project**.
2. Name : `gant`.
3. Board : `Espressif ESP32-C3-DevKitM-1`.
4. Framework : `Arduino`.
5. Choisir l'emplacement, puis **Finish**. Le premier téléchargement des outils peut être long.

Boîte de dialogue **Project Wizard** renseignée :

![Project Wizard : Name, Board ESP32-C3-DevKitM-1, Framework Arduino](images/project_wizard.png)

Pour un projet PlatformIO existant : **File > Open Folder** sur le dossier qui contient `platformio.ini`.

### platformio.ini

Remplacer le contenu du fichier :

```ini
[env:esp32c3_supermini]
platform = espressif32
board = esp32-c3-devkitm-1
framework = arduino

; Serial over the native USB port
build_flags =
    -DARDUINO_USB_MODE=1
    -DARDUINO_USB_CDC_ON_BOOT=1

monitor_speed = 115200

; Debug through the built-in USB-JTAG
debug_tool = esp-builtin
debug_init_break = tbreak setup
```

### Structure

| Chemin | Contenu |
| --- | --- |
| `platformio.ini` | Configuration ci-dessus |
| `src/main.cpp` | Code du programme |
| `include/` | Fichiers d'en-tête |
| `lib/` | Bibliothèques propres au projet |

La plateforme officielle `espressif32` utilise le core Arduino 2.x. Pour le PWM, utiliser `ledcSetup` et `ledcAttachPin`, et non `ledcAttach` (core 3.x). Aucune bibliothèque servo n'est nécessaire.

## 3. Tutoriel : compiler, téléverser, déboguer

Un seul câble USB-C de données suffit pour les trois opérations. Débrancher la powerbank avant de connecter le PC.

### Programme de test

Dans `src/main.cpp` :

```cpp
#include <Arduino.h>

constexpr uint8_t LED_PIN = 8;  // onboard LED on most Super Mini boards

uint32_t counter = 0;

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
}

void loop() {
  counter++;
  digitalWrite(LED_PIN, counter % 2);
  Serial.println(counter);
  delay(500);
}
```

### Compiler

1. Cliquer sur **Build** (coche dans la barre d'état) ou `Ctrl+Alt+B`.
2. Le terminal doit afficher `SUCCESS`.

### Téléverser et lire la console

1. Brancher la carte au PC.
2. Cliquer sur **Upload** (flèche) ou `Ctrl+Alt+U`. Le port est détecté automatiquement.
3. Ouvrir **Serial Monitor** (`Ctrl+Alt+S`) : le compteur défile.

Si la connexion échoue : maintenir **BOOT**, appuyer brièvement sur **RST**, relâcher **BOOT**, puis relancer l'upload. Appuyer sur **RST** après le téléversement.

### Déboguer

L'ESP32-C3 intègre un JTAG sur son port USB : aucune sonde externe n'est nécessaire. Il faut une puce de révision 0.3 ou plus récente ([Espressif](https://docs.espressif.com/projects/esp-idf/en/v5.2.8/esp32c3/api-guides/jtag-debugging/index.html)). La révision s'affiche pendant l'upload. PlatformIO demande un compte PlatformIO (gratuit) pour déboguer.

1. Cliquer sur une marge à gauche de `counter++;` pour poser un point d'arrêt.
2. Ouvrir la vue **Run and Debug** (`Ctrl+Shift+D`), choisir **PIO Debug**, puis `F5`.
3. L'exécution s'arrête d'abord sur `setup()`. `F5` pour continuer jusqu'au point d'arrêt.
4. `F10` avance d'une ligne, `F11` entre dans une fonction, `Shift+F5` arrête.
5. Observer `counter` dans le panneau **Variables** ou **Watch**.

### Dépannage

| Symptôme | Action |
| --- | --- |
| Aucun port détecté | Essayer un autre câble (certains ne font que la charge) ou brancher la carte en direct, sans le breakout |
| Console vide | Vérifier les deux `build_flags`, puis téléverser à nouveau |
| `LIBUSB_ERROR_NOT_FOUND` au débogage (Windows) | Installer le pilote JTAG selon [Espressif](https://docs.espressif.com/projects/esp-idf/en/v6.0/esp32c3/api-guides/jtag-debugging/configure-builtin-jtag.html). Avec Zadig, ne modifier que l'interface 2 (l'interface 0 est le port série) |
| Reset ou port coupé quand le servo bouge | Débrancher le servo pendant les essais : le port USB du PC l'alimente |
