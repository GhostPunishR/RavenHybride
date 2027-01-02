# CGB - Port série

Ces notes conservent les preuves et limites relevées au moment des différentes tranches. Pour l'état actuel de la validation, consulter la [roadmap](../../ROADMAP.md).

[Sommaire CGB](README.md)

## Port série CGB

La [CI 53193244134](https://github.com/CorvusSoftware/CorvusCore/actions/runs/53193244134) de la tranche de sonde Mooneye a réussi sous Linux, Windows, macOS ARM64 et Android (compilation uniquement sur Android).

Le port série CGB natif implémente SB (FF01) et SC (FF02). SB contient le registre à décalage ; SC mémorise les bits 7/1/0 et lit les bits 6 à 2 à 1. Les huit décalages se font MSB en premier. Sans câble, l'entrée est haute ; un transfert interne complet reçoit FF, efface le bit 7 de SC et demande IF.3. Les écritures SB restent possibles ; une écriture SC avec le bit 7 à 1 recommence un transfert à huit bits, avec le bit 7 à 0 l'annule. Les fronts externes sont injectables explicitement dans le bus avec lecture du bit sortant, sans avance CPU ; le maître ignore ces fronts et l'esclave attend tant qu'aucun front n'arrive. Pas de connexion directe à un pair ni d'adaptateur réseau à ce stade.

L'horloge interne libre utilise les M-cycles du bus : période de 128 M-cycles (512 T-cycles) ou 4 M-cycles (16 T-cycles). À double vitesse, les M-cycles ont deux dots au lieu de quatre, donc les fréquences physiques doublent. Au profil post-boot, la phase est décalée de 29 M-cycles (phase basse issue de 2674 hexadécimal), sans facturer de cycles. DIV n'affecte pas cette phase. HALT et les attentes DMA la font avancer ; STOP sans réveil et la pause KEY1 la figent avec les M-cycles. L'IRQ série peut réveiller HALT et être servie au vecteur 0058. Les détails sub-M-cycle, les réécritures SC pendant un transfert et les particularités du réveil STOP externe restent à confronter à des mesures matérielles.

Sources : [Pan Docs, Serial Data Transfer](https://gbdev.io/pandocs/Serial_Data_Transfer_(Link_Cable).html) pour SB, SC, le décalage et les fréquences ; logique originale de [RavenCore, serial_port.hpp](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/serial/serial_port.hpp) et [timer.hpp](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/timers/timer.hpp), commit 48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2 sous AGPL v3. Adaptation au pas M-cycle de CorvusCore, sans compteur série redondant, pointeur d'endpoint ni infrastructure de lien. Aucun code d'un émulateur tiers repris.

Le codec série v1 (4 octets : version, SB, SC brut, bits restants) valide les bits réservés, le nombre de bits et la cohérence du démarrage avec un transfert actif. La phase est déjà stockée dans les M-cycles et le profil du bus. Le bloc série est inséré après l'APU et avant la cartouche. Les enveloppes bus et machine passent en v2 (112403 et 112418 octets fixes respectivement, plus cartouche) ; les autres blocs unitaires ne changent pas. Les imports v1 sont explicitement refusés, sans migration automatique durant cette phase de développement. Le bus valide le bloc série avant toute mutation et réutilise le codec validé, sans générer de front ni IRQ.

Les tests couvrent les quatre fréquences, les profils synthétique/post-boot, les huit décalages et l'IRQ unique, l'annulation et le redémarrage, la réception externe, DIV, HALT/IRQ/RETI, STOP et KEY1, les refus atomiques et la reprise interne et externe. La sonde ROM utilise un programme synthétique original qui effectue une écriture SB/SC, attend la fin et vérifie SB avant d'émettre la signature Mooneye.

Preuves locales : 49 suites C++ et le test CLI Python passent en C++26 strict (GCC 14.2.0, O2, -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror) et sous ASan/UBSan (detect_leaks=0). Les versions finales du test série passent dans les deux configurations. Les tests série, bus et machine en O0 passent avec une pile limitée à 1 Mio. Les 14 scénarios historiques de sonde sont identiques à la référence et entre builds strict et instrumenté. Revue indépendante sans blocage. CMake indisponible localement : compilation directe, CI à confirmer. Aucune ROM publique externe ni machine physique testée : la validation matérielle série reste ouverte.

Prochaine tranche : validation ROM publique compatible CGB lorsque disponible, puis intégration minimale du cœur et corrections ciblées des différences matérielles.
