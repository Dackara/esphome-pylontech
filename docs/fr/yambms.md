# Compatibilité YamBMS par module

Cette page décrit les 26 entrées actuellement exigées par `bms_combine.yaml` pour représenter chaque module Pylontech comme un BMS YamBMS distinct. Le composant ne contient pas YamBMS et ne modifie aucun de ses fichiers : il expose seulement les données nécessaires au futur package d'adaptation.

## Matrice des entités

| Entrée YamBMS | Rôle dans YamBMS | Entité Pylontech | Origine |
| --- | --- | --- | --- |
| `online_status` | Autorise ou retire le module de la combinaison. | `battery_online` | Native PWR |
| `charging_allowed` | Autorise l'ajout du courant de charge maximal du module. | `charging_allowed` | Dérivée, prudente |
| `discharging_allowed` | Autorise l'ajout du courant de décharge maximal du module. | `discharging_allowed` | Dérivée, prudente |
| `equalizing` | Signale qu'au moins un module équilibre ses cellules. | `equalizing` | Dérivée de BAT |
| `total_voltage` | Participe à la tension représentative du groupe. | `voltage` | Native PWR |
| `current` | Est additionné avec le courant des autres modules. | `current` | Native PWR |
| `power` | Est additionnée avec la puissance des autres modules. | `power` | Calculée `U x I` |
| `battery_soc` | Donnée SOC du module ; le SOC YamBMS final est calculé avec les capacités. | `soc` | Native PWR |
| `battery_soh` | Participe au SOH combiné. | `stat_soh` | Native STAT |
| `battery_capacity` | Pondère le SOC et donne la capacité installée. | `battery_capacity` | Extraite de INFO |
| `battery_capacity_remaining` | Est additionnée puis utilisée pour le SOC combiné. | `getpwr_remaining_capacity` | Native GETPWR |
| `charging_cycles` | Participe au compteur de cycles combiné. | `stat_cycle_times` | Native STAT |
| `max_charge_current` | Est additionné uniquement si la charge est autorisée. | `max_charge_current` | Native INFO |
| `max_discharge_current` | Est additionné uniquement si la décharge est autorisée. | `max_discharge_current` | Native INFO |
| `min_cell_voltage` | Devient la cellule la plus basse du groupe si nécessaire. | `cell_voltage_low` | Native PWR |
| `max_cell_voltage` | Devient la cellule la plus haute du groupe si nécessaire. | `cell_voltage_high` | Native PWR |
| `min_voltage_cell` | Identifie la cellule ayant la tension minimale. | `cell_voltage_low_index` | PWR, puis GETPWR |
| `max_voltage_cell` | Identifie la cellule ayant la tension maximale. | `cell_voltage_high_index` | PWR, puis GETPWR |
| `min_temperature` | Devient la température la plus basse du groupe. | `temperature_low` | Native PWR |
| `max_temperature` | Devient la température la plus haute du groupe. | `temperature_high` | Native PWR |
| `min_temperature_sensor` | Identifie la source de la température minimale. | `temperature_low_index` | PWR, puis GETPWR |
| `max_temperature_sensor` | Identifie la source de la température maximale. | `temperature_high_index` | PWR, puis GETPWR |
| `cell_ovp` | Seuil haut utilisé par les limitations automatiques de charge. | `cell_ovp` (indisponible) | Variable YamBMS |
| `cell_uvp` | Seuil bas utilisé par les limitations automatiques de décharge. | `cell_uvp` (indisponible) | Variable YamBMS |
| `balance_trigger_voltage` | Delta cellule utilisé par la logique de tension de charge automatique. | `balance_trigger_voltage` (indisponible) | Variable YamBMS |
| `yambms_errors_bitmask` | Agrège les alarmes des modules par OR binaire puis les transmet à l'onduleur. | `errors_bitmask` | Dérivée des états PWR |

`charging_power` et `discharging_power` sont aussi disponibles dans le composant, mais ne font pas partie des 26 prérequis de combinaison actuels.

## Points importants

- `battery_capacity` lit le nombre placé devant `AH` dans `Specification`. `48V/100AH` publie donc bien `100 Ah` sur une US5000.
- Les identifiants PWR indexés correspondent à des lignes cellule commençant à zéro, vérifié avec les deux captures BAT US5000 B69.26.0.0. Les quatre index publiés commencent donc à 1 (0 brut devient 1), comme BAT, SOH et le repli GETPWR inchangé. L'index de température identifie une ligne cellule rapportant cette température, pas nécessairement une sonde physique distincte. Un index PWR invalide ou absent utilise le repli GETPWR ; si aucune source ne le fournit, il reste indisponible. Les anciens index issus de PWR brut augmentent de 1.
- `charging_allowed` et `discharging_allowed` ne copient pas l'activité `Charge` ou `Dischg`. Ils sont calculés depuis les états actifs de tension, courant, température et alarme. Une alarme ambiguë ou un état essentiel manquant sur un module répondant lève le bit 0 (alarme générale), conserve les autres bits reconnus et bloque les deux sens dès la première publication. Un module absent garde des mesures indisponibles. L’absence de colonnes optionnelles sur un firmware ancien n’est pas à elle seule une alarme.
- Le tableau PWR non indexé ne fournit pas deux bits ON/OFF séparés pour CFET et DFET. Les autorisations sont donc des indicateurs conservateurs, pas des mesures directes des MOSFET.
- `cell_ovp`, `cell_uvp` et `balance_trigger_voltage` sont des paramètres YamBMS. Ils ne doivent pas être remplacés par la tension minimale, la tension maximale ou le delta instantané GETPWR.
- `errors_bitmask` traduit les états actifs identifiables et indique les états essentiels inconnus par le bit 0. Le bit contacteur n'est pas produit faute de signal PWR équivalent démontré.

Activer `enable_info`, `enable_getpwr`, `enable_stat` et `enable_bat` pour les données du module. Renseigner les trois seuils dans les variables YamBMS. Au retour d’un module après un échec PWR, les lectures activées rafraîchissent ses mesures.

Référence vérifiée : [YamBMS `bms_combine.yaml`](https://github.com/Sleeper85/esphome-yambms/blob/main/packages/bms/bms_combine.yaml).
