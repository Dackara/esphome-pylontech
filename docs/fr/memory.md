# Mémoire et PSRAM

> [🇬🇧 English version](../en/memory.md)

Le composant possède plusieurs buffers de taille importante utilisés pour recevoir, mettre en file et analyser les réponses Pylontech. Sur un petit ESP dédié, cela ne pose généralement aucun problème. Sur un gros ESP32-S3 contenant des centaines ou des milliers d’entités, préserver la RAM interne peut améliorer la stabilité de l’ensemble de la configuration ESPHome.

## Modes disponibles

| Mode | Nécessite `psram:` | Comportement |
| --- | --- | --- |
| `internal` | non | Utilise l’allocation en RAM interne pour les buffers gérés par le composant. C’est le mode par défaut. |
| `auto` | non | Utilise un allocateur qui accepte la mémoire externe ou interne et autorise le fallback selon les possibilités de la plateforme. |
| `psram` | oui | Utilise une allocation stricte en mémoire externe pour les buffers gérés par le composant. |
| `psram_aggressive` | oui | Utilise la même allocation externe stricte et réserve les capacités des gros buffers au démarrage afin de limiter les réallocations ultérieures. |

## Ce que ce réglage déplace

`memory_mode` concerne les buffers possédés par le composant Pylontech : réponses longues aux commandes, file de lignes et buffer intermédiaire de réception du composant.

Il ne déplace pas :

- les structures internes d’ESPHome ;
- les métadonnées des entités ;
- les piles de tâches FreeRTOS ;
- les buffers Wi-Fi, API ou serveur web ;
- le buffer de réception possédé par le pilote UART ESPHome.

## Choisir le mode

- Utilisez `internal` sur un ESP dédié ou lorsque la pression sur la RAM interne n’est pas un problème.
- Utilisez `auto` pour autoriser le fallback de l’allocateur sans imposer la présence de PSRAM.
- Utilisez `psram` lorsque la PSRAM est activée et que la priorité est de préserver la RAM interne.
- Utilisez `psram_aggressive` sur un très gros projet ESP32-S3 comme PVBrain lorsque des allocations anticipées et prévisibles sont préférables à des réallocations de longues chaînes pendant le fonctionnement.

## Exemple PVBrain

```yaml
psram:

pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
  memory_mode: psram_aggressive
  rx_staging_buffer_size: 8192
  publish_only_changes: true
```

La PSRAM est plus lente que la RAM interne, mais le protocole console Pylontech ne constitue pas une charge mémoire à haute fréquence. Dans ce cas d’usage, récupérer de la RAM interne pour le reste d’une configuration ESPHome proche de 2000 entités est plus utile que la faible latence supplémentaire sur les longs buffers du protocole.
