# Référence des entités

> [🇬🇧 English version](../en/entities.md)

Cette page documente toutes les entités publiques destinées aux tableaux de bord, automatisations, à la supervision normale et au dépannage utilisateur. Les compteurs internes de queue/buffer et les réponses brutes réservés au développement sont volontairement absents de cette référence publique.

## Capteurs système

Ces capteurs ne nécessitent pas `battery:`.

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `total_num` | index/count | Nombre total de batteries indiqué par PWRSYS. |
| `present_num` | index/count | Nombre de batteries actuellement présentes dans le rack. |
| `sleep_num` | index/count | Nombre de batteries indiquées comme étant en veille. |
| `system_voltage` | V | Tension du rack indiquée par PWRSYS. |
| `system_current` | A | Courant du rack indiqué par PWRSYS. |
| `system_rc` | Ah | Capacité restante du rack. |
| `system_fcc` | Ah | Capacité pleine du rack. |
| `system_soc` | % | État de charge du rack. |
| `system_soh` | % | État de santé du rack. |
| `highest_voltage` | V | Tension pack la plus haute indiquée par PWRSYS. |
| `average_voltage` | V | Tension pack moyenne indiquée par PWRSYS. |
| `lowest_voltage` | V | Tension pack la plus basse indiquée par PWRSYS. |
| `highest_temperature` | °C | Température pack la plus haute indiquée par PWRSYS. |
| `average_temperature` | °C | Température pack moyenne indiquée par PWRSYS. |
| `lowest_temperature` | °C | Température pack la plus basse indiquée par PWRSYS. |
| `recommend_charge_voltage` | V | Tension de charge recommandée par le système batterie. |
| `recommend_discharge_voltage` | V | Tension de décharge recommandée par le système batterie. |
| `recommend_charge_current` | A | Courant de charge recommandé par le système batterie. |
| `recommend_discharge_current` | A | Courant de décharge recommandé par le système batterie. |
| `system_power` | W | Puissance calculée du rack : tension système multipliée par le courant système. |
| `system_missing_capacity` | Ah | Capacité nécessaire pour atteindre la charge complète : FCC moins capacité restante. |
| `system_remaining_energy` | Wh | Énergie restante estimée : tension système multipliée par la capacité restante. |
| `system_missing_energy` | Wh | Énergie estimée nécessaire pour atteindre la charge complète. |
| `system_charge_time_seconds` | s | Temps estimé avant charge complète. Le composant utilise un courant système lissé sur une base de 60 secondes et publie `0` lorsque le courant de charge est inférieur à 1 A ou lorsque le rack ne charge pas. |
| `system_discharge_time_seconds` | s | Autonomie de décharge estimée. Le composant utilise un courant système lissé sur une base de 60 secondes et publie `0` lorsque le courant de décharge est inférieur à 1 A ou lorsque le rack ne décharge pas. |

## Capteurs de comparaison entre batteries

Ces valeurs sont calculées à partir de toutes les lignes batterie reçues pendant un cycle PWR.

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `pack_voltage_delta` | V | Écart entre la tension pack la plus haute et la plus basse du cycle PWR courant. |
| `pack_current_delta` | A | Écart entre le courant pack le plus haut et le plus bas du cycle PWR courant. |
| `pack_soc_delta` | % | Écart entre le SOC pack le plus haut et le plus bas. |
| `pack_voltage_min_battery` | index/count | Adresse de la batterie ayant la tension pack la plus basse. |
| `pack_voltage_max_battery` | index/count | Adresse de la batterie ayant la tension pack la plus haute. |
| `pack_current_min_battery` | index/count | Adresse de la batterie ayant le courant pack le plus bas. |
| `pack_current_max_battery` | index/count | Adresse de la batterie ayant le courant pack le plus haut. |
| `pack_soc_min_battery` | index/count | Adresse de la batterie ayant le SOC le plus bas. |
| `pack_soc_max_battery` | index/count | Adresse de la batterie ayant le SOC le plus haut. |
| `pack_temperature_min` | °C | Température pack la plus basse du cycle PWR courant. |
| `pack_temperature_max` | °C | Température pack la plus haute du cycle PWR courant. |
| `pack_temperature_average` | °C | Température pack moyenne des batteries vues pendant le cycle PWR courant. |
| `pack_temperature_delta` | °C | Écart entre la température pack la plus haute et la plus basse. |
| `pack_temperature_min_battery` | index/count | Adresse de la batterie ayant la température pack la plus basse. |
| `pack_temperature_max_battery` | index/count | Adresse de la batterie ayant la température pack la plus haute. |

## Extrêmes cellule sur l’ensemble du rack

Ces valeurs nécessitent les données cellule de GETPWR.

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `system_cell_voltage_min` | V | Tension cellule la plus basse observée dans toutes les réponses GETPWR du rack. |
| `system_cell_voltage_max` | V | Tension cellule la plus haute observée dans toutes les réponses GETPWR du rack. |
| `system_cell_voltage_delta` | V | Delta cellule global du rack : tension cellule maximale moins tension cellule minimale. |
| `system_cell_voltage_min_battery` | index/count | Adresse de la batterie contenant la cellule la plus basse. |
| `system_cell_voltage_max_battery` | index/count | Adresse de la batterie contenant la cellule la plus haute. |
| `system_cell_voltage_min_index` | index/count | Index de la cellule ayant la tension minimale du rack. |
| `system_cell_voltage_max_index` | index/count | Index de la cellule ayant la tension maximale du rack. |
| `system_cell_temperature_min` | °C | Température cellule la plus basse observée dans toutes les réponses GETPWR. |
| `system_cell_temperature_max` | °C | Température cellule la plus haute observée dans toutes les réponses GETPWR. |
| `system_cell_temperature_delta` | °C | Delta de température cellule sur l’ensemble du rack. |
| `system_cell_temperature_min_battery` | index/count | Adresse de la batterie contenant la cellule la plus froide. |
| `system_cell_temperature_max_battery` | index/count | Adresse de la batterie contenant la cellule la plus chaude. |
| `system_cell_temperature_min_index` | index/count | Index de la cellule ayant la température minimale du rack. |
| `system_cell_temperature_max_index` | index/count | Index de la cellule ayant la température maximale du rack. |

## Capteurs par batterie

Tous les capteurs de cette section nécessitent `battery: <adresse>`.

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `voltage` | V | Tension pack issue de PWR. |
| `current` | A | Courant pack issu de PWR. |
| `temperature` | °C | Température principale du pack issue de PWR. |
| `temperature_low` | °C | Température pack la plus basse indiquée par PWR. |
| `temperature_high` | °C | Température pack la plus haute indiquée par PWR. |
| `cell_voltage_low` | V | Tension cellule la plus basse indiquée par PWR. |
| `cell_voltage_high` | V | Tension cellule la plus haute indiquée par PWR. |
| `soc` | % | État de charge du pack. |
| `coulomb` | % | Alias de compatibilité de `soc` ; ne pas déclarer les deux. |
| `total_coulomb` | Ah | Valeur de capacité totale/pleine indiquée par PWR. |
| `max_voltage` | V | Valeur de tension maximale indiquée par la batterie. |
| `charge_times` | — | Compteur de charges indiqué par la batterie. |
| `discharge_sec` | s | Durée de décharge cumulée indiquée par la batterie. |
| `charge_sec` | s | Durée de charge cumulée indiquée par la batterie. |
| `mos_temperature` | °C | Température des MOS. |
| `device_address` | index/count | Adresse indiquée par la batterie. |
| `cell_number` | index/count | Nombre de cellules indiqué par la batterie. |
| `max_charge_current` | A | Courant de charge maximal indiqué par la batterie. |
| `max_discharge_current` | A | Courant de décharge maximal indiqué par la batterie. |
| `power` | W | Puissance pack calculée : tension pack multipliée par courant pack. |
| `missing_capacity` | Ah | Capacité calculée nécessaire pour atteindre la charge complète. |
| `remaining_energy` | Wh | Énergie restante estimée du pack. |
| `missing_energy` | Wh | Énergie estimée nécessaire pour atteindre la charge complète. |
| `charge_time_seconds` | s | Temps estimé avant charge complète à partir du courant et de la capacité. Publie `0` lorsque le pack ne charge pas ou lorsque le courant est inférieur à 1 A. |
| `discharge_time_seconds` | s | Autonomie de décharge estimée à partir du courant et de la capacité. Publie `0` lorsque le pack ne décharge pas ou lorsque le courant est inférieur à 1 A. |

## Capteurs GETPWR par batterie

Activez `enable_getpwr: true` pour une actualisation automatique.

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `getpwr_voltage` | V | Tension pack issue de GETPWR. |
| `getpwr_current` | A | Courant pack issu de GETPWR. |
| `getpwr_temperature` | °C | Température pack issue de GETPWR. |
| `getpwr_remaining_capacity` | Ah | Capacité restante issue de GETPWR. |
| `getpwr_unknown` | — | Alias de compatibilité de `getpwr_tail_1` ; ne pas déclarer les deux. |
| `getpwr_tail_1` | — | Premier champ numérique de fin renvoyé par GETPWR. |
| `getpwr_cycle` | — | Alias de compatibilité de `getpwr_tail_2` ; ne pas déclarer les deux. |
| `getpwr_tail_2` | — | Second champ numérique de fin renvoyé par GETPWR. Sa signification exacte peut varier selon le firmware. |
| `getpwr_cell_voltage_delta` | V | Écart entre la tension cellule maximale et minimale trouvée dans GETPWR. |
| `getpwr_cell_voltage_min` | V | Tension cellule minimale trouvée dans GETPWR. |
| `getpwr_cell_voltage_max` | V | Tension cellule maximale trouvée dans GETPWR. |
| `getpwr_cell_voltage_min_index` | index/count | Index de la cellule ayant la tension minimale GETPWR. |
| `getpwr_cell_voltage_max_index` | index/count | Index de la cellule ayant la tension maximale GETPWR. |

## Capteurs par batterie dérivés de BAT

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `bat_cell_current_delta` | mA | Écart entre le courant cellule le plus haut et le plus bas indiqué par BAT. |

## Listes de capteurs cellule

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `cell_voltages` | V | Un capteur de tension par cellule déclarée. `cells` est l’ancien alias ; ne pas déclarer les deux listes. |
| `cells` | V | Ancien alias de `cell_voltages` ; ne pas déclarer les deux. |
| `cell_temperatures` | °C | Un capteur de température par cellule déclarée. |
| `bat_cell_currents` | mA | Un capteur de courant BAT par cellule déclarée. |
| `bat_cell_socs` | % | Un capteur de SOC BAT par cellule déclarée. |
| `bat_cell_coulombs` | mAh | Un capteur de capacité/coulomb BAT par cellule déclarée. |
| `soh_cell_counts` | nombre | Un compteur SOH par cellule déclarée. |

## Capteurs pratiques STAT

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `stat_cycle_count` | — | Capteur pratique du nombre de cycles issu de STAT. |
| `stat_coulomb` | Ah | Capteur pratique de capacité/coulomb issu de STAT. |

## Référence complète des champs STAT

Les noms STAT restent proches des libellés employés par le firmware batterie. Plusieurs noms sont des alias du même champ et la validation YAML empêche de déclarer deux alias simultanément.

| Clé YAML | Unité | Signification |
| --- | --- | --- |
| `stat_device_address` | — | Adresse de batterie renvoyée par STAT. |
| `stat_data_items` | — | Nombre d’éléments de données normales indiqué par STAT. |
| `stat_hisdata_items` | — | Nombre d’éléments de données historiques indiqué par STAT. |
| `stat_miscdata_items` | — | Nombre d’éléments divers indiqué par STAT. |
| `stat_charge_count` | — | Compteur cumulatif de charges. |
| `stat_charge_cnt` | — | Alias de `stat_charge_count` ; ne pas déclarer les deux. |
| `stat_discharge_count` | — | Compteur cumulatif de décharges. |
| `stat_discharge_cnt` | — | Alias de `stat_discharge_count` ; ne pas déclarer les deux. |
| `stat_charge_times` | — | Compteur de charges issu de STAT. |
| `stat_status_count` | — | Compteur d’événements d’état. |
| `stat_status_cnt` | — | Alias de `stat_status_count` ; ne pas déclarer les deux. |
| `stat_idle_times` | — | Compteur d’inactivité/événements idle. |
| `stat_coc_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `COC_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_coc2_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `COC2_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_doc_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `DOC_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_doc2_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `DOC2_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_coca_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `COCA_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_doca_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `DOCA_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_sc_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `SC_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_bat_ov_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `BAT_OV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_bat_hv_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `BAT_HV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_bat_lv_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `BAT_LV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_bat_uv_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `BAT_UV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_bat_slp_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `BAT_SLP_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_pwr_ov_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `PWR_OV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_pwr_hv_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `PWR_HV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_pwr_lv_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `PWR_LV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_pwr_uv_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `PWR_UV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_pwr_slp_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `PWR_SLP_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_cot_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `COT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_cut_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `CUT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_dot_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `DOT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_dut_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `DUT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_cht_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `CHT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_clt_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `CLT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_dht_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `DHT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_dlt_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `DLT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_shut_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `SHUT_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_reset_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `RESET_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_rv_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `RV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_input_ov_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `INPUT_OV_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_soh_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `SOH_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_bmicerr_times` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `BMICERR_TIMES`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_cycle_times` | — | Compteur de cycles renvoyé dans STAT. |
| `stat_soh` | % | Valeur SOH renvoyée dans la table STAT. |
| `stat_pwr_percent` | % | Pourcentage de puissance renvoyé dans STAT. |
| `stat_pwr_coulomb` | Ah | Valeur de capacité/coulomb PWR renvoyée dans STAT. |
| `stat_dsg_cap` | Ah | Valeur de capacité de décharge renvoyée dans STAT. |
| `stat_ht_half_c_count` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `HT_HALF_C_COUNT`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_ht_05c_cnt` | — | Alias de `stat_ht_half_c_count` ; ne pas déclarer les deux. |
| `stat_lt_half_c_count` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `LT_HALF_C_COUNT`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_lt_05c_cnt` | — | Alias de `stat_lt_half_c_count` ; ne pas déclarer les deux. |
| `stat_ht_count` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `HT_COUNT`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_ht_cnt` | — | Alias de `stat_ht_count` ; ne pas déclarer les deux. |
| `stat_lt_count` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `LT_COUNT`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_lt_cnt` | — | Alias de `stat_lt_count` ; ne pas déclarer les deux. |
| `stat_lv_count` | — | Compteur ou valeur STAT identifié par le firmware batterie sous le nom `LV_COUNT`. Le composant expose la valeur sans lui attribuer une interprétation universelle non garantie. |
| `stat_lv_cnt` | — | Alias de `stat_lv_count` ; ne pas déclarer les deux. |
| `stat_lifewarn_times` | — | Compteur d’avertissements de durée de vie. |
| `stat_lifealarm_times` | — | Compteur d’alarmes de durée de vie. |

## Binary sensors

| Clé YAML | Portée | Signification |
| --- | --- | --- |
| `protocol_online` | système | État global de la communication protocole. Il passe en ligne après une réponse complète valide et hors ligne après plusieurs échecs. |
| `battery_online` | batterie | État de présence de l’adresse batterie sélectionnée. Une batterie passe hors ligne après trois cycles de présence sans avoir été vue. |

## Text sensors

| Clé YAML | Portée | Signification |
| --- | --- | --- |
| `system_status` | système | État système lisible issu de PWRSYS ou du chemin de commandes rapides disponible. |
| `last_command` | système | Nom de la dernière commande terminée par le composant. |
| `last_error` | système | Dernière erreur de communication ou de protocole utile au dépannage utilisateur. |
| `configured_role` | système | Rôle actuellement configuré dans le YAML ou sélectionné à l’exécution. |
| `observed_role` | système | Rôle déduit du format des données PWR reçues. |
| `role_validation` | système | Résultat de cohérence à l’exécution entre rôle configuré et rôle observé : `OK`, `Mismatch` ou `Not checked`. |
| `memory_mode` | système | Mode mémoire effectif du composant. |
| `base_state` | batterie | État de fonctionnement général. |
| `voltage_state` | batterie | État de tension. |
| `current_state` | batterie | État de courant. |
| `temperature_state` | batterie | État de température. |
| `coulomb_state` | batterie | État de capacité/coulomb. |
| `soh_state` | batterie | État SOH. |
| `heater_state` | batterie | État du chauffage interne. |
| `protect_ena` | batterie | État d’activation des protections. |
| `bat_events` | batterie | Événements batterie renvoyés par le protocole. |
| `power_events` | batterie | Événements de puissance renvoyés par le protocole. |
| `system_fault` | batterie | Texte de défaut système renvoyé pour la batterie. |
| `manufacturer` | batterie / INFO | Fabricant. |
| `device_name` | batterie / INFO | Nom du périphérique. |
| `board` | batterie / INFO | Identifiant de carte. |
| `board_version` | batterie / INFO | Version de carte. |
| `main_soft_version` | batterie / INFO | Version logicielle principale. |
| `soft_version` | batterie / INFO | Version logicielle. |
| `boot_version` | batterie / INFO | Version du bootloader. |
| `comm_version` | batterie / INFO | Version du firmware de communication. |
| `release_date` | batterie / INFO | Date de publication du firmware. |
| `barcode` | batterie / INFO | Code-barres ou identifiant assimilé à un numéro de série. |
| `specification` | batterie / INFO | Chaîne de spécification de la batterie. |
| `epon_port_rate` | batterie / INFO | Vitesse du port EPON indiquée par INFO. |
| `console_port_rate` | batterie / INFO | Vitesse du port console indiquée par INFO. |
| `battery_voltage_state` | batterie / BAT | État de tension batterie issu de BAT. |
| `battery_temperature_state` | batterie / BAT | État de température batterie issu de BAT. |
| `mos_state` | batterie / BAT | État des MOS issu de BAT. |
| `cell_voltage_states` | liste batterie | Une entité d’état de tension par cellule déclarée. |
| `cell_temperature_states` | liste batterie | Une entité d’état de température par cellule déclarée. |
| `bat_cell_balance_states` | liste batterie | Une entité d’état d’équilibrage par cellule déclarée. |
| `soh_cell_statuses` | liste batterie | Une entité d’état SOH par cellule déclarée. |

## Boutons

| Clé YAML | Signification |
| --- | --- |
| `request_info` | Lance immédiatement une requête INFO lorsque la console est disponible. |
| `request_getpwr` | Lance une séquence GETPWR. |
| `request_stat` | Lance une séquence STAT. |
| `request_bat` | Lance une séquence BAT. |
| `request_soh` | Lance une séquence SOH. |
| `login_debug` | Envoie la commande de récupération console `login debug`. Utile sur les modèles/firmwares qui exigent le mode debug avant certaines commandes. |
| `initialize_us2000b` | Lance la séquence optionnelle d’initialisation US2000B, en passant temporairement à 1200 bauds avant de restaurer la vitesse UART configurée. À utiliser uniquement sur US2000B lorsque nécessaire. |

## Switch

| Clé YAML | Signification |
| --- | --- |
| `force_slave_mode` | Change le rôle du composant à l’exécution. Les séquences actives sont annulées avant l’application du nouveau rôle. |

## Quelle commande faut-il activer ?

| Famille de données | Option automatique |
| --- | --- |
| PWR / PWRSYS | Toujours gérés par la boucle rapide. |
| GETPWR | `enable_getpwr: true` |
| INFO | `enable_info: true` |
| STAT | `enable_stat: true` |
| BAT | `enable_bat: true` |
| SOH | `enable_soh: true` |

Les boutons manuels peuvent demander ponctuellement une famille désactivée sans activer son polling périodique.
