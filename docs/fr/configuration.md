# Référence de configuration

> [🇬🇧 English version](../en/configuration.md)

## Composant parent

Le composant parent se déclare sous `pylontech:`.

```yaml
pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
```

| Option | Type | Défaut | Description |
| --- | --- | --- | --- |
| `id` | ID ESPHome | obligatoire | Identifiant du composant parent. Toutes les plateformes d’entités Pylontech le référencent avec `pylontech_id`. |
| `uart_id` | ID ESPHome | obligatoire | UART connecté à la console Pylontech. |
| `role` | `master` / `slave` | `master` | Sélectionne le comportement console attendu par le composant. |
| `update_interval` | durée | `5s` | Intervalle de la boucle rapide hérité du `PollingComponent` ESPHome. |
| `enable_getpwr` | booléen | `false` | Ajoute GETPWR à la séquence rapide régulière. Nécessaire pour les valeurs cellule GETPWR détaillées et les extrêmes cellule du rack. |
| `enable_info` | booléen | `false` | Active les séquences INFO périodiques. |
| `info_interval` | durée | `24h` | Délai entre deux séquences INFO automatiques. |
| `info_startup_delay` | durée | `0s` | Délai entre la première réponse rapide réussie et la première séquence INFO automatique. Ce délai n’est pas compté directement depuis le démarrage. |
| `enable_stat` | booléen | `false` | Active STAT dans la séquence lente. |
| `enable_bat` | booléen | `false` | Active BAT dans la séquence lente. |
| `enable_soh` | booléen | `false` | Active SOH dans la séquence lente. |
| `slow_interval` | durée | `300s` | Intervalle entre les séquences lentes automatiques contenant les familles STAT, BAT et SOH activées. |
| `publish_only_changes` | booléen | `false` | Évite de republier une valeur sensor ou text sensor identique lorsque le composant peut la comparer à la publication précédente. |
| `enable_login_debug_recovery` | booléen | `false` | Active la récupération automatique `login debug` après plusieurs échecs des commandes rapides. |
| `login_debug_failure_threshold` | entier | `3` | Nombre d’échecs consécutifs des commandes rapides avant de planifier la récupération automatique. Valeur autorisée : 1 à 20. |
| `login_debug_recovery_interval` | durée | `24h` | Délai minimum entre deux tentatives automatiques de récupération `login debug`. |
| `enable_us2000b_initialization` | booléen | `false` | Lance automatiquement après le démarrage la séquence spécifique US2000B. À utiliser uniquement lorsque la batterie connectée en a besoin. |
| `memory_mode` | enum | `internal` | Mode d’allocation utilisé pour les gros buffers possédés par ce composant. |
| `rx_staging_buffer_size` | entier | `4096` | Taille en octets du buffer intermédiaire de réception UART géré par le composant. Valeur autorisée : 512 à 65535. |
| `command_gap` | durée | `250ms` | Espacement minimum appliqué entre deux commandes console en attente. |

## Choix du rôle

Utilisez `role: master` lorsque l’ESP est connecté à la console de la batterie maître du rack. Utilisez `role: slave` lorsqu’il est connecté à une console esclave. Les deux modes sont pris en charge ; la différence concerne le chemin de commandes utilisé par la boucle rapide et la disponibilité des données globales comme PWRSYS.

Les text sensors optionnels `configured_role`, `observed_role` et `role_validation` décrivent la configuration à l’exécution et le format de réponse réellement observé par le composant.

## Familles de commandes

La boucle rapide gère les données PWR/PWRSYS et GETPWR optionnelles. Elle est destinée aux valeurs d’exploitation utilisées dans les dashboards et les automatisations.

INFO possède son propre intervalle long. STAT, BAT et SOH partagent `slow_interval`. Activez uniquement les familles nécessaires aux entités déclarées. Les boutons manuels permettent de demander ponctuellement n’importe quelle famille sans activer son polling périodique.

## Options de récupération

`enable_login_debug_recovery` est destiné aux consoles ou firmwares qui cessent d’accepter certaines commandes rapides tant que `login debug` n’a pas été envoyé. Le composant compte les échecs des commandes rapides, attend `login_debug_failure_threshold`, puis planifie la commande de récupération si le délai défini par `login_debug_recovery_interval` est écoulé.

L’UART configuré doit utiliser 115200 bauds, 8 bits de données, aucune parité et 1 bit d’arrêt (115200 8N1). ESPHome rejette désormais les configurations incompatibles dès la validation YAML, avant compilation. La séquence temporaire US2000B à 1200 bauds ne change pas cette exigence YAML.

`enable_us2000b_initialization` exécute une séquence de démarrage spécifique au modèle : l’UART passe temporairement à 1200 bauds, une trame d’initialisation est envoyée, puis le fonctionnement normal à 115200 bauds et `login debug` sont rétablis. Ne l’activez pas sur les autres modèles par simple précaution.

## Mode mémoire

`memory_mode` accepte :

```yaml
memory_mode: internal
memory_mode: auto
memory_mode: psram
memory_mode: psram_aggressive
```

`psram` et `psram_aggressive` nécessitent la présence de `psram:` dans la configuration ESPHome. Consultez [mémoire et PSRAM](memory.md) pour le comportement exact des allocations.

## Plateformes d’entités

Toutes les plateformes d’entités utilisent `platform: pylontech` et référencent le parent avec `pylontech_id`.

Entité système :

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    system_soc:
      name: "Pylontech SOC système"
```

Entité batterie :

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    soc:
      name: "Pylontech Batterie 1 SOC"
```

`battery` est obligatoire pour chaque entité propre à une batterie et accepte les adresses de 1 à 16. Les entités système n’utilisent pas `battery:`.
