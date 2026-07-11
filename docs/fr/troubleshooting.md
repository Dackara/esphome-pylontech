# Dépannage

> [🇬🇧 English version](../en/troubleshooting.md)


## Rien ne remonte

Commencez par vérifier la couche physique :

- bon port console ;
- bon adaptateur RS232 vers TTL ;
- TX/RX correctement croisés ;
- référence/masse commune si votre adaptateur en a besoin ;
- `baud_rate: 115200` ;
- pins ESP corrects.

Vérifiez ensuite que le composant parent et les blocs d’entités utilisent les mêmes IDs :

```yaml
pylontech:
  id: pylon

sensor:
  - platform: pylontech
    pylontech_id: pylon
```

## Le protocole est en ligne mais certaines entités restent indisponibles

Toutes les commandes ne sont pas activées par défaut.

- Les entités GETPWR nécessitent `enable_getpwr: true`.
- Les entités STAT nécessitent `enable_stat: true`.
- Les entités BAT nécessitent `enable_bat: true`.
- Les entités SOH nécessitent `enable_soh: true`.
- Les text sensors INFO nécessitent `enable_info: true` ou une demande INFO manuelle.

## Les valeurs système manquent en mode slave

`pwrsys` est une commande système/master. Si l’ESP est connecté à la console d’une batterie esclave, toutes les valeurs système ne sont pas forcément disponibles.

Utilisez `role: slave` pour une console slave et privilégiez les entités qui peuvent être déduites des commandes compatibles slave.

## Lignes manquantes ou réponses incomplètes

Augmentez les buffers UART et composant :

```yaml
uart:
  rx_buffer_size: 8192

pylontech:
  rx_staging_buffer_size: 8192
```

Si l’ESP est très chargé, activez un mode PSRAM sur ESP32-S3 :

```yaml
psram:

pylontech:
  memory_mode: psram
```

## Trop d’entités

Ne partez pas de l’exemple complet. L’exemple complet sert de référence des clés publiques, pas de configuration recommandée pour un ESP en production.

Commencez par l’exemple minimal ou recommandé, puis ajoutez uniquement les entités réellement utiles.

Utilisez `publish_only_changes: true` pour réduire les mises à jour inutiles vers Home Assistant.

## Le temps restant semble instable

Les temps de charge et de décharge sont des estimations basées sur le courant. Si le courant change, l’estimation change aussi. C’est normal.

Utilisez ces valeurs comme indication d’exploitation, pas comme promesse exacte.
