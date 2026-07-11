# Commandes et modèle de polling

> [🇬🇧 English version](../en/commands.md)

Le composant sépare les commandes d’exploitation fréquentes des commandes plus longues d’information et de maintenance. Il envoie une seule commande console à la fois, attend la fin de la réponse et le retour du prompt, puis applique `command_gap` avant l’envoi suivant.

## Boucle rapide

La boucle rapide est pilotée par `update_interval`, fixé à `5s` par défaut.

| Commande | Utilité |
| --- | --- |
| `pwrsys` | Données globales du rack lorsque la connexion utilise le mode master. |
| `pwr` | Données d’exploitation régulières des batteries. |
| `getpwr` | Données détaillées de puissance et de cellules lorsque `enable_getpwr` est activé. |

Le composant suit le chemin de commandes adapté à `role: master` ou `role: slave`. Les valeurs rapides constituent la source normale pour les dashboards et les automatisations.

## Planification de INFO

`enable_info` active les séquences INFO automatiques. INFO fournit notamment l’identité, la carte, le firmware, le code-barres et les informations de ports.

La première demande INFO n’est jamais envoyée aveuglément au démarrage. `info_startup_delay` ne commence qu’après la première réponse rapide réussie. Les séquences INFO suivantes utilisent `info_interval`, fixé à `24h` par défaut.

## Boucle lente

STAT, BAT et SOH partagent le planificateur lent contrôlé par `slow_interval`, fixé à `300s` par défaut.

| Commande | Option d’activation | Utilité |
| --- | --- | --- |
| `stat` | `enable_stat` | Compteurs historiques et statistiques longue durée. |
| `bat` | `enable_bat` | Données détaillées de batterie et d’état par cellule. |
| `soh` | `enable_soh` | Données SOH par cellule. |

N’activez une famille que si au moins une entité déclarée utilise ses données.

## Boutons de demande manuelle

| Clé du bouton | Action |
| --- | --- |
| `request_info` | Demande une séquence INFO. |
| `request_getpwr` | Demande une séquence GETPWR. |
| `request_stat` | Demande une séquence STAT. |
| `request_bat` | Demande une séquence BAT. |
| `request_soh` | Demande une séquence SOH. |

Si une autre séquence est active, la demande est placée en attente. Un bouton peut demander ponctuellement une famille désactivée sans activer son polling périodique.

```yaml
button:
  - platform: pylontech
    pylontech_id: pylon
    request_info:
      name: "Pylontech Demande INFO"
    request_getpwr:
      name: "Pylontech Demande GETPWR"
    request_stat:
      name: "Pylontech Demande STAT"
    request_bat:
      name: "Pylontech Demande BAT"
    request_soh:
      name: "Pylontech Demande SOH"
```

## Login Debug

Le bouton `login_debug` envoie manuellement la commande console. La récupération automatique peut être activée ainsi :

```yaml
pylontech:
  enable_login_debug_recovery: true
  login_debug_failure_threshold: 3
  login_debug_recovery_interval: 24h
```

Le chemin automatique compte les échecs consécutifs des commandes rapides. Lorsque le seuil est atteint, `login debug` n’est planifié que si le délai de récupération configuré est écoulé. Après la commande, la séquence rapide est relancée.

## Initialisation US2000B

Le bouton `initialize_us2000b` lance ponctuellement la séquence spécifique au modèle. `enable_us2000b_initialization: true` l’exécute automatiquement peu après le démarrage.

La séquence passe temporairement l’UART à 1200 bauds, envoie la trame d’initialisation US2000B, rétablit 115200 bauds, envoie `login debug`, puis reprend le polling normal. Utilisez-la uniquement sur une installation US2000B qui exige ce comportement.

## Espacement des commandes

`command_gap` vaut `250ms` par défaut et empêche l’envoi immédiat de plusieurs commandes console en attente. Conservez cette valeur tant qu’aucune mesure sur la batterie connectée ne justifie de la modifier.

```yaml
pylontech:
  command_gap: 250ms
```

## Changement de rôle à l’exécution

Le switch optionnel `force_slave_mode` change le rôle du composant à l’exécution. Les séquences actives et en attente sont annulées avant l’application du nouveau rôle, puis le polling redémarre avec le chemin de commandes correspondant.
