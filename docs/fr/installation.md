# Installation

> [🇬🇧 English version](../en/installation.md)


Cette page explique comment installer le composant externe ESPHome Pylontech et le connecter au port console d’une batterie Pylontech.

## 1. Ajouter le composant externe

Ajoutez le dépôt dans votre YAML ESPHome :

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/Dackara/esphome-pylontech
    components: [pylontech]
```

Pour un test local, vous pouvez aussi utiliser un chemin local. Les exemples publics utilisent la source Git parce que c’est la méthode la plus simple pour la majorité des utilisateurs.

## 2. Configurer l’UART

Le composant communique avec le protocole console UART Pylontech. Un bloc UART ESPHome typique ressemble à ceci :

```yaml
uart:
  id: pylon_uart
  tx_pin: GPIO17
  rx_pin: GPIO18
  baud_rate: 115200
  rx_buffer_size: 4096
```

Les pins exacts dépendent de votre carte ESP et de votre câblage.

Le port console Pylontech n’est pas une simple connexion GPIO directe. Dans une installation classique, il faut un adaptateur RS232 vers TTL entre le port console de la batterie et les pins UART de l’ESP. Un adaptateur à base de MAX3232 est couramment utilisé.

## 3. Déclarer le composant parent

```yaml
pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
```

Le composant parent possède le protocole UART, le séquenceur de commandes, les buffers de réception et l’état global. Il ne crée pas d’entités Home Assistant tout seul. Les entités se déclarent dans `sensor:`, `text_sensor:`, `binary_sensor:`, `button:` et `switch:`.

## 4. Ajouter des entités

Exemple de capteurs système :

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    system_voltage:
      name: "Pylontech Tension système"
    system_current:
      name: "Pylontech Courant système"
    system_soc:
      name: "Pylontech SOC système"
```

Exemple de capteurs batterie :

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    voltage:
      name: "Pylontech Batterie 1 Tension"
    current:
      name: "Pylontech Batterie 1 Courant"
    soc:
      name: "Pylontech Batterie 1 SOC"
```

## 5. Premier flash conseillé

Pour un premier flash, gardez une configuration simple. Activez seulement quelques capteurs et une batterie. Une fois la communication stable, ajoutez plus d’entités ou passez aux exemples avec packages.

Un bon premier test :

- `protocol_online`
- `system_voltage`
- `system_current`
- `system_soc`
- une batterie avec `voltage`, `current`, `soc`, `temperature`

## 6. ESP32-S3 et PSRAM

Pour les grosses installations, activez la PSRAM dans ESPHome et utilisez un mode mémoire PSRAM :

```yaml
psram:

pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
  memory_mode: psram
```

Utilisez `psram_aggressive` uniquement si vous voulez volontairement une réservation plus forte des buffers gérés par le composant au démarrage.
