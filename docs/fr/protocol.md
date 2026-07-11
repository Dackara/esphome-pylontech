# Notes sur le protocole

> [🇬🇧 English version](../en/protocol.md)

Le composant utilise le protocole texte exposé par le port console Pylontech. Il ne remplace pas les communications CAN ou RS485 entre le rack batterie et l’onduleur.

## Master et slave

Un rack Pylontech utilise une batterie maître et une ou plusieurs batteries esclaves. Les rôles `master` et `slave` sont tous les deux pris en charge par le composant.

- En mode `master`, la boucle rapide utilise `pwrsys` pour les données globales du rack, puis `pwr` pour les données batterie.
- En mode `slave`, `pwrsys` n’est pas envoyé ; le composant utilise le chemin de commandes disponible depuis la console esclave.
- `configured_role`, `observed_role` et `role_validation` indiquent à l’exécution si le rôle sélectionné correspond au format des réponses PWR reçues.

## Familles de commandes

- `pwrsys` fournit les données globales du rack depuis le côté master.
- `pwr` fournit les données d’exploitation régulières des batteries.
- `getpwr` fournit les données détaillées de puissance et de cellules.
- `info` fournit les données d’identité et de firmware.
- `stat` fournit les compteurs historiques.
- `bat` fournit les états détaillés de batterie et de cellules.
- `soh` fournit les données d’état de santé.

## Séquencement

Le composant envoie une commande, attend la réponse complète et le prompt console, puis respecte `command_gap` avant la commande suivante. Il ne bombarde pas la console avec plusieurs requêtes simultanées.

Les longues réponses INFO sont traitées directement octet par octet. Les autres lignes passent par une file et un buffer intermédiaire de réception, avec une quantité de travail limitée à chaque passage dans la boucle ESPHome.

## Valeurs calculées

Certaines entités sont calculées à partir de données déjà reçues au lieu de recopier directement un champ du protocole :

- puissance à partir de la tension et du courant ;
- capacité manquante à partir de la capacité pleine et de la capacité restante ;
- énergie restante et manquante à partir de la capacité et de la tension ;
- temps de charge/décharge à partir de la capacité et du courant ;
- deltas de tension, courant, SOC et température à partir des valeurs minimales et maximales.

Les temps restants sont des estimations. Le calcul système utilise un courant lissé ; le calcul par batterie utilise les dernières données disponibles.
