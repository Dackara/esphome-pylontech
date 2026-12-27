# Composant ESPHome Pylontech

[🇬🇧 **English Documentation**](README.md)

Composant externe ESPHome permettant de superviser un rack de batteries Pylontech depuis le **port console UART** de la batterie. Les informations système, batteries et cellules sont exposées sous forme d’entités ESPHome natives directement utilisables dans Home Assistant.

---

# Communauté et support

📺 **YouTube :** [https://youtube.com/@DackaraDemo](https://youtube.com/@DackaraDemo)  
💬 **Discord :** [https://discord.gg/DAeEtv4e7k](https://discord.gg/DAeEtv4e7k)  
☕ **Buy Me a Coffee :** [https://github.com/sponsors/Dackara](https://github.com/sponsors/Dackara)

---

# État du projet

**Version actuelle :** `v1.1.0`

La version actuelle a été testée en continu pendant près de deux semaines sur le même ESP32-S3 que **PVBrain**, au sein d’une configuration ESPHome contenant près de **2000 entités**. Cet environnement réel particulièrement chargé confirme que le composant, y compris ses modes mémoire optionnels orientés PSRAM, peut fonctionner de manière fiable dans un très gros projet ESPHome.

---

# Sommaire

- [À quoi sert ce projet](#à-quoi-sert-ce-projet)
- [Fonctionnalités principales](#fonctionnalités-principales)
- [Fonctionnement du composant](#fonctionnement-du-composant)
- [Matériel et connexion console](#matériel-et-connexion-console)
- [Installation](#installation)
- [Configuration minimale](#configuration-minimale)
- [Options du composant parent](#options-du-composant-parent)
- [Choisir les familles de commandes à activer](#choisir-les-familles-de-commandes-à-activer)
- [Entités système et entités par batterie](#entités-système-et-entités-par-batterie)
- [Plusieurs batteries](#plusieurs-batteries)
- [Énergie estimée et temps restant](#énergie-estimée-et-temps-restant)
- [Modes mémoire et PVBrain](#modes-mémoire-et-pvbrain)
- [Packages et exemples](#packages-et-exemples)
- [Documentation](#documentation)
- [Liste de vérification en cas de problème](#liste-de-vérification-en-cas-de-problème)
- [Remerciements](#remerciements)

---

# À quoi sert ce projet

Ce composant communique directement avec les batteries Pylontech par leur protocole console et transforme les réponses en entités ESPHome normales.

Il est destiné aux utilisateurs qui souhaitent :

- surveiller un rack Pylontech sans pont MQTT ni service de polling externe ;
- garder la communication et le parsing directement dans ESPHome ;
- n’exposer que les entités dont ils ont réellement besoin ;
- surveiller les informations globales du rack et chaque batterie individuellement ;
- récupérer les tensions cellules, températures, états et compteurs historiques lorsqu’ils sont disponibles ;
- utiliser le même composant sur un petit ESP dédié ou sur un très gros projet ESP32-S3 ;
- réduire la pression sur la RAM interne en plaçant les gros buffers gérés par le composant en PSRAM.

Le composant n’impose pas un dashboard figé. Toutes les entités sont optionnelles. Une installation minimale peut ne publier que la tension, le courant et le SOC, tandis qu’une installation orientée maintenance peut également publier les cellules, les informations firmware, les événements et les compteurs STAT.

---

# Fonctionnalités principales

- Composant externe ESPHome natif.
- Communication UART avec le protocole console utilisé par les batteries Pylontech.
- Rôles de fonctionnement `master` et `slave`.
- Un seul composant de communication partagé avec des entités séparées pour chaque adresse batterie.
- Données d’exploitation rapides par `pwrsys`, `pwr` et `getpwr` optionnel.
- Données plus lentes et optionnelles par `info`, `stat`, `bat` et `soh`.
- Tension, courant, SOC, SOH, capacité restante et capacité pleine au niveau système.
- Tension, courant, SOC, température et capacité pour chaque batterie.
- Tensions cellules, températures cellules et listes d’états lorsqu’elles sont disponibles.
- Calcul de puissance, énergie restante, énergie manquante et capacité manquante.
- Estimation du temps de charge et du temps de décharge.
- Tension cellule minimale, maximale, delta et index au niveau de chaque batterie.
- Extrêmes de tension et température cellule sur l’ensemble du rack avec numéro de batterie et index de cellule.
- Comparaison des batteries : écarts de tension, courant, SOC et température.
- Publication optionnelle uniquement lorsque la valeur change.
- Espacement des commandes et buffer de réception intermédiaire configurables.
- Modes d’allocation compatibles PSRAM, dont un mode destiné aux très grosses installations de type PVBrain.
- Boutons de commande manuelle et entités normales de suivi du protocole utiles à l’utilisateur.
- Exemples avec packages réutilisables pour une, deux, trois batteries ou davantage.

---

# Fonctionnement du composant

Le composant sépare les données d’exploitation fréquentes des informations plus lourdes qui n’ont pas besoin d’être interrogées toutes les quelques secondes.

## Boucle rapide

La boucle rapide utilise le `update_interval` ESPHome, fixé à `5s` par défaut.

| Commande | Rôle |
| --- | --- |
| `pwrsys` | Récupère les informations globales du rack depuis la console master. |
| `pwr` | Récupère les données d’exploitation régulières de chaque batterie. |
| `getpwr` | Récupère davantage de détails sur la puissance et les cellules lorsque `enable_getpwr` est activé. |

Ces valeurs sont les plus adaptées aux dashboards et aux automatisations.

## Boucle lente

La boucle lente utilise `slow_interval`, fixé à `300s` par défaut.

| Commande | Option YAML | Utilité |
| --- | --- | --- |
| `info` | `enable_info` | Identité, carte, firmware, code-barres et informations descriptives. |
| `stat` | `enable_stat` | Compteurs longue durée et statistiques historiques. |
| `bat` | `enable_bat` | Informations détaillées sur la batterie et l’état de chaque cellule. |
| `soh` | `enable_soh` | Informations SOH par cellule. |

Ces commandes sont optionnelles parce qu’elles produisent des réponses plus longues et n’ont généralement pas besoin d’être interrogées en temps réel.

La première séquence `info` automatique n’est pas envoyée aveuglément au démarrage. Même avec `info_startup_delay: 0s`, elle n’est planifiée qu’après la réception et la validation de la première réponse rapide.

---

# Matériel et connexion console

Le composant utilise le **port console** de la batterie Pylontech. Il ne remplace pas et n’intercepte pas la liaison CAN ou RS485 utilisée par un onduleur.

La console batterie fonctionne normalement avec des niveaux RS232, et non directement en TTL 3,3 V. Un convertisseur RS232 vers TTL adapté, par exemple un module à base de MAX3232, est généralement nécessaire entre la console Pylontech et l’ESP.

Points importants :

- vérifier le brochage du modèle exact avant de câbler ;
- croiser TX et RX à travers le bon convertisseur ;
- relier les masses du côté convertisseur/ESP lorsque l’interface l’exige ;
- ne jamais connecter directement des niveaux RS232 sur un GPIO de l’ESP ;
- pour surveiller un rack depuis la console master, se connecter à la console de la batterie qui joue réellement le rôle de master ;
- laisser les ports de communication de l’onduleur inchangés.

Consultez [le guide d’installation](docs/fr/installation.md) pour la procédure complète.

---

# Installation

Ajoutez le dépôt comme composant externe ESPHome :

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/Dackara/esphome-pylontech
    components: [pylontech]
```

Déclarez l’UART connecté à la console Pylontech :

```yaml
uart:
  id: pylon_uart
  tx_pin: GPIO17
  rx_pin: GPIO18
  baud_rate: 115200
  data_bits: 8
  parity: NONE
  stop_bits: 1
  rx_buffer_size: 8192
```

Les GPIO sont uniquement des exemples. Ils doivent être adaptés à la carte et au câblage utilisés.

Déclarez ensuite le composant parent :

```yaml
pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
```

Le parent gère la communication et le séquencement des commandes. Les entités ESPHome sont déclarées séparément sous `sensor:`, `text_sensor:`, `binary_sensor:`, `button:` et `switch:` avec `platform: pylontech`.

---

# Configuration minimale

L’exemple suivant expose volontairement uniquement les valeurs principales du rack et un petit ensemble de valeurs pour la batterie 1 :

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/Dackara/esphome-pylontech
    components: [pylontech]

uart:
  id: pylon_uart
  tx_pin: GPIO17
  rx_pin: GPIO18
  baud_rate: 115200
  rx_buffer_size: 8192

pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
  enable_getpwr: true
  publish_only_changes: true

sensor:
  - platform: pylontech
    pylontech_id: pylon
    system_voltage:
      name: "Pylontech Tension système"
    system_current:
      name: "Pylontech Courant système"
    system_power:
      name: "Pylontech Puissance système"
    system_soc:
      name: "Pylontech SOC système"
    system_remaining_energy:
      name: "Pylontech Énergie restante"
    system_discharge_time_seconds:
      name: "Pylontech Temps de décharge estimé"

  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    voltage:
      name: "Pylontech Batterie 1 Tension"
    current:
      name: "Pylontech Batterie 1 Courant"
    soc:
      name: "Pylontech Batterie 1 SOC"
    temperature:
      name: "Pylontech Batterie 1 Température"
    getpwr_cell_voltage_delta:
      name: "Pylontech Batterie 1 Delta tension cellules"

binary_sensor:
  - platform: pylontech
    pylontech_id: pylon
    protocol_online:
      name: "Pylontech Protocole en ligne"
```

Un nœud ESPHome complet doit évidemment contenir sa configuration habituelle `esphome:`, carte, Wi-Fi/API, logger et OTA.

---

# Options du composant parent

| Option | Valeur par défaut | Explication |
| --- | --- | --- |
| `id` | obligatoire | ID utilisé par toutes les plateformes d’entités Pylontech. |
| `uart_id` | obligatoire | UART connecté à la console batterie. |
| `role` | `master` | Rôle attendu de la console : `master` ou `slave`. |
| `update_interval` | `5s` | Intervalle de la boucle de polling rapide. |
| `enable_getpwr` | `false` | Ajoute `getpwr` à la séquence régulière. Nécessaire pour les valeurs GETPWR détaillées des cellules. |
| `enable_info` | `false` | Active la récupération automatique de INFO. |
| `info_interval` | `24h` | Intervalle entre deux séquences INFO automatiques. |
| `info_startup_delay` | `0s` | Délai appliqué après la première réponse rapide réussie, et non directement après le boot. |
| `enable_stat` | `false` | Active STAT dans la boucle lente. |
| `enable_bat` | `false` | Active BAT dans la boucle lente. |
| `enable_soh` | `false` | Active SOH dans la boucle lente. |
| `slow_interval` | `300s` | Intervalle entre les familles de commandes lentes activées. |
| `publish_only_changes` | `false` | Évite de republier les valeurs inchangées lorsque cela est pris en charge. |
| `memory_mode` | `internal` | Mode d’allocation des gros buffers possédés par le composant. |
| `rx_staging_buffer_size` | `4096` | Taille en octets du buffer intermédiaire de réception du composant. |
| `command_gap` | `250ms` | Espacement minimum entre deux commandes placées dans la file. |
| `enable_login_debug_recovery` | `false` | Envoie automatiquement `login debug` après plusieurs échecs consécutifs des commandes rapides, en respectant le seuil et le délai ci-dessous. |
| `login_debug_failure_threshold` | `3` | Nombre d’échecs consécutifs des commandes rapides avant de planifier une récupération automatique `login debug`. Valeur autorisée : 1 à 20. |
| `login_debug_recovery_interval` | `24h` | Délai minimum entre deux tentatives automatiques de récupération `login debug`. |
| `enable_us2000b_initialization` | `false` | Lance automatiquement après le démarrage la séquence spécifique US2000B. À activer uniquement lorsque la batterie connectée en a réellement besoin. |

La référence complète, avec les cas d’usage de chaque option, se trouve dans [configuration.md](docs/fr/configuration.md).

---

# Choisir les familles de commandes à activer

Ne commencez pas par activer toutes les commandes et toutes les entités.

Une progression logique consiste à :

1. configurer l’UART et le composant parent ;
2. exposer la tension, le courant, la puissance et le SOC système ;
3. exposer la tension, le courant, le SOC et la température de chaque batterie ;
4. activer `getpwr` si les extrêmes et le delta de tension cellule détaillés sont nécessaires ;
5. activer `info` pour les informations d’identité et de firmware ;
6. activer `stat`, `bat` et `soh` uniquement lorsque leurs données détaillées sont utiles ;
7. ajouter les listes cellule par cellule uniquement si une entité par cellule est réellement souhaitée.

Déclarer une entité ne crée pas une deuxième connexion UART ni un deuxième objet batterie. Les déclarations de sensors et text sensors ayant le même `pylontech_id` et le même numéro `battery` réutilisent la même instance interne de batterie.

---

# Commandes manuelles et options de récupération

Le composant expose des boutons optionnels pour lancer ponctuellement `request_info`, `request_getpwr`, `request_stat`, `request_bat` et `request_soh`. Une demande manuelle reste possible même lorsque le polling périodique de la famille correspondante est désactivé.

Deux commandes de maintenance supplémentaires sont disponibles :

- `login_debug` envoie manuellement la commande console `login debug` ;
- `initialize_us2000b` lance la séquence spécifique US2000B, en basculant temporairement l’UART à 1200 bauds avant de revenir à 115200 bauds.

La récupération automatique `login debug` est désactivée par défaut. Lorsqu’elle est activée, elle ne se déclenche qu’après le nombre configuré d’échecs consécutifs des commandes rapides et respecte `login_debug_recovery_interval` avant d’autoriser une nouvelle tentative automatique. L’initialisation automatique US2000B est également désactivée par défaut et ne doit être activée que sur une installation qui en a réellement besoin.

Le fonctionnement complet de chaque bouton et de chaque option de récupération est détaillé dans [les commandes et le polling](docs/fr/commands.md) et dans [la référence des entités](docs/fr/entities.md).

---

# Entités système et entités par batterie

## Portée système

Les entités système utilisent uniquement `pylontech_id` et ne contiennent pas `battery:`. Elles représentent le rack complet ou des valeurs agrégées par le composant parent.

Exemples d’entités système :

- tension, courant, puissance, SOC et SOH système ;
- capacité restante et capacité pleine ;
- capacité manquante, énergie restante et énergie manquante ;
- temps de charge et de décharge estimés ;
- écarts de tension, courant, SOC et température entre batteries ;
- tension et température cellule minimale/maximale sur l’ensemble du rack ;
- numéro de batterie et index de cellule contenant chaque minimum ou maximum global ;
- informations de rôle à l’exécution avec `configured_role`, `observed_role` et `role_validation`.

## Portée batterie

Les entités batterie ajoutent `battery: 1`, `battery: 2`, etc.

Exemples d’entités batterie :

- tension, courant, puissance, SOC et températures ;
- capacités et estimations d’énergie ;
- temps de charge/décharge estimés ;
- tension cellule minimale/maximale, delta et index issus de GETPWR ;
- listes de tensions et températures cellule ;
- données courant/SOC/coulomb cellule issues de BAT ;
- text sensors d’identité et de firmware issus de INFO ;
- text sensors d’état et d’événement ;
- compteurs historiques STAT.

Toutes les entités sont optionnelles. Consultez [la référence complète des entités publiques](docs/fr/entities.md) et [`examples/full-public-entities.yaml`](examples/full-public-entities.yaml).

---

# Plusieurs batteries

Un seul composant parent gère la connexion UART. Il suffit ensuite de déclarer un bloc d’entités pour chaque adresse batterie.

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    voltage:
      name: "Pylontech Batterie 1 Tension"
    soc:
      name: "Pylontech Batterie 1 SOC"

  - platform: pylontech
    pylontech_id: pylon
    battery: 2
    voltage:
      name: "Pylontech Batterie 2 Tension"
    soc:
      name: "Pylontech Batterie 2 SOC"

  - platform: pylontech
    pylontech_id: pylon
    battery: 3
    voltage:
      name: "Pylontech Batterie 3 Tension"
    soc:
      name: "Pylontech Batterie 3 SOC"
```

Le composant accepte des numéros de batterie de 1 à 16. Ce numéro indique l’adresse écoutée par le bloc d’entités ; cela ne signifie pas que chaque installation contient ou remonte nécessairement 16 batteries.

Dès qu’il y a plusieurs batteries, les packages évitent de recopier les mêmes déclarations. Des exemples prêts à l’emploi pour deux et trois batteries sont inclus.

---

# Énergie estimée et temps restant

Le composant peut calculer :

- l’énergie restante ;
- l’énergie manquante avant la pleine charge ;
- le temps estimé avant décharge complète ;
- le temps estimé avant charge complète.

Il s’agit de valeurs dérivées, et non de promesses. Elles dépendent des informations de capacité, tension et courant disponibles au moment du calcul. Une charge ou une consommation peut changer brutalement ; l’autonomie estimée change alors elle aussi.

L’estimation n’a plus de sens lorsque le courant est proche de zéro. Le composant applique donc sa propre logique de validité au lieu de présenter une simple division comme une prévision exacte.

Ces capteurs servent d’indication d’exploitation dans un dashboard ou une automatisation. Ils ne remplacent ni les protections batterie, ni une prévision énergétique prenant en compte les consommations futures et la production solaire.

---

# Modes mémoire et PVBrain

`memory_mode` contrôle l’allocateur utilisé pour les gros buffers possédés par le composant Pylontech.

| Mode | Comportement |
| --- | --- |
| `internal` | Conserve le comportement standard et utilise l’allocation en mémoire interne. |
| `auto` | Autorise le fallback de l’allocateur et peut utiliser la mémoire externe lorsqu’elle est disponible. |
| `psram` | Utilise une allocation stricte en mémoire externe pour les gros buffers gérés. Nécessite `psram:`. |
| `psram_aggressive` | Utilise la PSRAM et réserve davantage de capacité à l’avance pour réduire les réallocations ultérieures. Nécessite `psram:`. |

Exemple :

```yaml
psram:

pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
  memory_mode: psram_aggressive
  rx_staging_buffer_size: 8192
```

Ce réglage ne déplace **pas** toutes les données ESPHome en PSRAM. Il contrôle uniquement les buffers de taille importante gérés par ce composant. Les entités ESPHome, le Wi-Fi, l’API, le serveur web, les piles de tâches et le buffer propre du pilote UART restent gérés par ESPHome/ESP-IDF.

Sur un petit ESP dédié, `internal` suffit normalement. Sur un ESP32-S3 très chargé comme PVBrain, préserver la RAM interne peut être plus important que le faible avantage de vitesse obtenu en conservant de longues réponses texte dans cette mémoire.

Consultez [mémoire et PSRAM](docs/fr/memory.md) pour le comportement détaillé de chaque mode.

---

# Packages et exemples

Le dépôt contient plusieurs niveaux d’exemples afin de ne pas obliger les utilisateurs à commencer par un fichier de 500 lignes.

| Exemple | Cas d’usage |
| --- | --- |
| [`minimal-one-battery.yaml`](examples/minimal-one-battery.yaml) | Configuration utile la plus simple pour une batterie. |
| [`recommended-one-battery.yaml`](examples/recommended-one-battery.yaml) | Valeurs importantes et informations optionnelles utiles sans multiplier excessivement les entités. |
| [`two-batteries-packages.yaml`](examples/two-batteries-packages.yaml) | Réutilise le package batterie pour deux adresses. |
| [`three-batteries-packages.yaml`](examples/three-batteries-packages.yaml) | Même structure pour trois batteries. |
| [`pvbrain-psram.yaml`](examples/pvbrain-psram.yaml) | Réglages orientés ESP32-S3 / PVBrain avec PSRAM. |
| [`full-public-entities.yaml`](examples/full-public-entities.yaml) | Référence contenant toutes les entités publiques canoniques documentées. Ce n’est pas le point de départ recommandé. |

Les fichiers réutilisables sont stockés dans [`examples/packages/`](examples/packages/).

Un package permet de définir une fois les entités système ou batterie, puis de réutiliser la même structure avec des substitutions différentes pour la batterie 1, la batterie 2, la batterie 3, etc. Consultez [le guide des packages](docs/fr/packages.md).

---

# Documentation

| Guide | Contenu |
| --- | --- |
| [Index de la documentation](docs/fr/README.md) | Point d’entrée de toute la documentation française. |
| [Installation](docs/fr/installation.md) | Matériel, câblage console, UART et premier démarrage. |
| [Référence de configuration](docs/fr/configuration.md) | Toutes les options publiques du composant parent et leurs valeurs par défaut. |
| [Référence des entités](docs/fr/entities.md) | Tous les capteurs, text sensors, binary sensors, boutons et switchs publics. |
| [Compatibilité YamBMS](docs/fr/yambms.md) | Fonction et origine des 26 entrées par module demandées par YamBMS. |
| [Commandes et polling](docs/fr/commands.md) | `pwrsys`, `pwr`, `getpwr`, `info`, `stat`, `bat` et `soh`. |
| [Exemples](docs/fr/examples.md) | Choisir entre les exemples minimal, recommandé, multi-batteries et complet. |
| [Packages](docs/fr/packages.md) | Modèles de packages réutilisables pour une ou plusieurs batteries. |
| [Mémoire et PSRAM](docs/fr/memory.md) | `internal`, `auto`, `psram` et `psram_aggressive`. |
| [Notes protocole](docs/fr/protocol.md) | Explication du protocole et du fonctionnement master/slave. |
| [Dépannage](docs/fr/troubleshooting.md) | Vérifications pratiques lorsque la communication ne se comporte pas comme prévu. |

---

# Liste de vérification en cas de problème

Lorsque le composant ne remonte aucune information, vérifiez dans cet ordre :

1. que l’ESP est connecté au port console batterie, et non directement au CAN/RS485 ;
2. qu’un convertisseur RS232 vers TTL est présent lorsque nécessaire ;
3. le croisement TX/RX et la masse ;
4. la configuration UART `115200 8N1` ;
5. une taille suffisante du buffer RX ESPHome ; `8192` est une valeur sûre pour les longues réponses et les installations chargées ;
6. que `role: master` ou `role: slave` correspond bien à la console utilisée ;
7. commencer uniquement avec les commandes rapides et quelques entités ;
8. activer ensuite les familles de commandes optionnelles une par une ;
9. consulter `protocol_online`, `system_status`, `last_error` et les entités de validation du rôle lorsqu’elles sont déclarées ;
10. ne pas réduire `command_gap` sans raison mesurée.

Le guide détaillé se trouve dans [troubleshooting.md](docs/fr/troubleshooting.md).

---

# Remerciements

Un immense merci à [KJM](https://github.com/kjm5759), dont les précédents travaux ESPHome et les recherches sur le protocole ont servi de base et de référence importantes pour ce projet.

Merci également à [Functionpointer](https://github.com/functionpointer) pour ses travaux antérieurs autour du protocole Pylontech et des concepts d’intégration UART.

Ce projet est développé et maintenu par **Dackara**. Certaines phases de revue de code, de discussion d’optimisation et de rédaction documentaire ont été assistées par des outils d’IA. Les choix techniques, la validation et la publication restent sous la responsabilité du mainteneur.

---

# Avertissement

Ce projet n’est pas affilié à Pylontech.

Utilisation à vos risques et périls. Un système batterie peut être dangereux s’il est mal câblé ou mal configuré. Ce composant lit des informations par le protocole console ; il ne remplace pas les protections électriques adaptées, la documentation du fabricant ou l’avis d’un professionnel.
