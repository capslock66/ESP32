# Exigences : déclenchement d'un servo (projet « gant »)

Dernière mise à jour : 2026-12-18

## Langue
- Documentation du projet : français.
- Code (noms de variables et de fonctions) : anglais.
- Commentaires dans le code : français.

## Fonction
- Un bouton poussoir commande le servo. Ce n'est pas un interrupteur d'alimentation.
- Un seul servo (trois auparavant).

## Comportement
1. **Au démarrage** : le programme commande la position zéro. Si le servo n'y est pas déjà, il s'y rend à pleine vitesse (limite du SG90).
2. **Appui sur le bouton** : le servo avance de 180°. La vitesse et l'angle sont deux constantes.
3. **Relâchement du bouton** : le servo revient à la position zéro, à la même vitesse qu'à l'aller.

## Constantes du programme
| Constante              | Rôle                           | Valeur     |
|------------------------|--------------------------------|------------|
| `MOVE_SPEED_DEG_PER_S` | Vitesse à l'aller et au retour | À définir  |
| `PRESS_ANGLE_DEG`      | Angle d'avance à l'appui       | 180        |

## Matériel
- ESP32-C3 Super Mini (2x8 broches, USB-C)
- 1 servo SG90 (fils : orange = signal, rouge = +5V, brun = GND)
- 1 bouton poussoir momentané
- 1 condensateur électrolytique 500 µF / 20 V
- 1 breakout USB-C mâle/femelle traversant
- Powerbank USB

## Affectation des broches
| Fonction        | Broche | Remarques                 |
|-----------------|--------|---------------------------|
| Signal du servo | GPIO5  | PWM, 50 Hz                |
| Bouton poussoir | GPIO10 | Vers GND, `INPUT_PULLUP`  |

## Alimentation et câblage
- Usage normal : powerbank -> breakout (femelle) -> carte (fiche mâle).
- Programmation : le câble USB du PC remplace celui de la powerbank. Jamais les deux.
- VBUS du breakout relié directement au rail +5V du servo (pas de power switch).
- GND commun : broche G de la carte, fil brun du servo, condensateur (-), bouton, GND du breakout.
- Le courant de retour du servo va au rail GND, sans traverser la carte.
- Condensateur entre +5V et GND, près du connecteur du servo.
- Schéma de câblage : [servo_wiring.svg](servo_wiring.svg)

## Contraintes et limites connues
- Le SG90 ne transmet pas sa position au C3 : un retour lent au démarrage ne peut pas être garanti.
- La course réelle d'un SG90 peut différer de 180°. Calibrer les largeurs d'impulsion pour éviter de forcer en butée.
- Sur PC, le servo est alimenté par le port USB. Un servo bloqué peut provoquer un reset de la carte ou une coupure du port.

## À définir
- Valeur de la vitesse
- Relâchement avant d'atteindre 180° : retour immédiat (proposition) ou fin de l'aller
- Bouton déjà enfoncé au démarrage : comportement attendu
