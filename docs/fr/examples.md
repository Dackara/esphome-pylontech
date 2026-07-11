# Choisir un exemple

> [🇬🇧 English version](../en/examples.md)

Le dossier `examples/` propose plusieurs niveaux de configuration. Il n’est pas nécessaire de partir de l’exemple de référence complet.

| Exemple | Utilisation recommandée |
| --- | --- |
| `minimal-one-battery.yaml` | Valider le câblage, l’UART et les valeurs essentielles avec une seule batterie. |
| `recommended-one-battery.yaml` | Usage normal : capteurs importants et informations optionnelles utiles sans multiplier excessivement les entités. |
| `two-batteries-packages.yaml` | Rack à deux batteries utilisant des packages réutilisables. |
| `three-batteries-packages.yaml` | Rack à trois batteries utilisant le même package réutilisable. |
| `pvbrain-psram.yaml` | ESP32-S3 très chargé avec PSRAM, notamment PVBrain. |
| `full-public-entities.yaml` | Référence contenant toutes les clés canoniques d’entités publiques. Ce fichier n’est pas destiné à être copié tel quel dans chaque installation. |

## Méthode conseillée

1. Commencez par l’exemple minimal.
2. Vérifiez que `protocol_online` et `battery_online` passent en ligne.
3. Contrôlez la tension, le courant, le SOC et la température.
4. Passez à l’exemple recommandé.
5. Activez INFO, STAT, BAT ou SOH uniquement lorsque les données correspondantes sont utiles.
6. Utilisez les packages dès que plusieurs batteries doivent exposer la même structure d’entités.

Toutes les entités sont optionnelles. Déclarer moins d’entités réduit le nombre d’entités Home Assistant et les métadonnées qu’ESPHome doit conserver pour elles.
