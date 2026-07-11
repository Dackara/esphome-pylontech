# Packages ESPHome

> [🇬🇧 English version](../en/packages.md)

Les packages évitent de recopier le même bloc d’entités Pylontech pour chaque batterie. Les modèles réutilisables système, batterie et cellules se trouvent dans `examples/packages/`.

## Inclusion locale avec variables

```yaml
packages:
  pylon_battery_1: !include
    file: packages/pylontech_battery_recommended.yaml
    vars:
      pylontech_id: pylon
      battery: "1"
      prefix: Pylontech Batterie 1

  pylon_battery_2: !include
    file: packages/pylontech_battery_recommended.yaml
    vars:
      pylontech_id: pylon
      battery: "2"
      prefix: Pylontech Batterie 2
```

Le package utilise `${pylontech_id}`, `${battery}` et `${prefix}`. Une même définition peut donc être instanciée plusieurs fois avec une adresse et un préfixe de nom différents.

## Packages fournis

| Package | Utilité |
| --- | --- |
| `pylontech_system_minimal.yaml` | Valeurs indispensables du rack. |
| `pylontech_system_recommended.yaml` | Valeurs, estimations, deltas et états système utiles. |
| `pylontech_battery_minimal.yaml` | Tension, courant, SOC, température, delta cellule et présence d’une batterie. |
| `pylontech_battery_recommended.yaml` | Ensemble équilibré d’entités pour un usage quotidien. |
| `pylontech_battery_cells_15s.yaml` | Quinze entités de tension cellule prêtes à déclarer. Nécessite GETPWR. |
| `pylontech_battery_full_public.yaml` | Référence complète des entités publiques propres à une batterie, avec les clés canoniques. |

## Prérequis

Le fichier qui inclut les packages doit déjà déclarer :

- `external_components:` ;
- l’UART ;
- le composant parent `pylontech:` avec l’ID transmis dans `pylontech_id` ;
- les familles de commandes automatiques nécessaires, ou des demandes manuelles équivalentes.

Les packages fusionnent leurs blocs `sensor:`, `text_sensor:` et `binary_sensor:` avec le reste du YAML ESPHome.
