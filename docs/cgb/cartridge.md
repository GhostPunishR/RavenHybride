# CGB - Cartouches, MBC et batterie

Ces notes conservent les preuves et limites relevées au moment des différentes tranches. Pour l'état actuel de la validation, consulter la [roadmap](../../ROADMAP.md).

[Sommaire CGB](README.md)

## Cartouche ROM-only

La [CI 52135728088](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52135728088) de la tranche échantillonnage a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`cartridge/cartridge.hpp` et `cartridge/cartridge.cpp` sont responsables des données de cartouche et de leur mappage. Le bus ne possède plus directement le tableau ROM. La cartouche conserve une copie indépendante de 32768 octets ; les adresses 0000-3FFF et 4000-7FFF correspondent aux deux banques fixes de 16 Kio. Les écritures dans la ROM sont ignorées et la région A000-BFFF sans RAM externe retourne FF, les écritures y étant également ignorées. FF est la valeur de référence choisie pour la RAM absente, sans prétendre modéliser les effets électriques du bus flottant. L'arbitrage DMA et les M-cycles restent dans le bus ; les sources DMA en RAM externe restent hors périmètre.

La construction de Cartridge et de Bus valide les images par défaut. La taille exacte de 32 Kio est contrôlée avant tout accès à l'en-tête. Les critères de cette tranche sont :

- 0147 = 00 (ROM-only, sans MBC) ;
- 0148 = 00 (32 Kio), 0149 = 00 (sans RAM) ;
- 0143 = 80 ou C0 (indicateurs CGB usuels ; les autres valeurs ne sont pas prises en charge) ;
- 014D = checksum d'en-tête, calculé par soustraction modulo 256 des octets 0134 à 014C et de 1 par octet.

Toute image ne respectant pas ces contrats est refusée avant copie ou exécution. Le logo constructeur, le checksum global et les séquences de boot ne sont pas vérifiés ; cette validation de format n'est pas une authentification de la ROM. Le mode explicite Cartridge::ImageKind::synthetic permet uniquement de conserver les programmes de tests internes sans en-tête ; même dans ce mode la taille reste contrôlée. Les fixtures existantes ne changent pas d'octets. L'ancien test de région non implémentée du CPU cible désormais FF01 (série), car A000 est réellement mappé.

La sonde ROM utilise exactement la même validation (pas de règles d'en-tête dupliquées), rejette les fichiers de taille différente et affiche l'erreur de construction sans exécuter de programme. Les anciennes ROM synthétiques sans en-tête ne sont plus acceptées par la sonde ; pour l'exécuter, créer une image originale avec les champs ci-dessus et un checksum valide. Pour cette tranche, le tableau de taille fixe et la span contrôlée suffisent en C++26 : aucune frontière FFI ou dépendance Rust n'est ajoutée par anticipation. La persistance et le chargement généralisé pourront justifier une frontière Rust.

Sources : [Pan Docs, The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html) et [Memory Map](https://gbdev.io/pandocs/Memory_Map.html). [RavenCore 473eeb0](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/cartridge_header.hpp) a été consulté pour les règles des champs et la séparation cartouche/bus. CorvusCore implémente uniquement ROM-only sans importer la hiérarchie virtuelle, les autres MBC, les formats persistants ni le catalogue de tailles de RavenCore.

Preuves : cgb_cartridge couvre les deux indicateurs CGB, les tailles invalides/tronquées, les champs non supportés avec checksum correct, le checksum invalide, le refus par défaut du bus, le mode synthétique explicite, l'indépendance de la copie ROM, les extrémités des deux banques, les écritures ignorées, la RAM absente, les cycles aux deux vitesses et un programme CPU original avec saut dans la seconde banque ROM. Les 19 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur boucle JP originale à en-tête valide (10 appels, 160 dots), checksum incorrect, ROM trop courte et trop longue. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM commerciale ni suite externe intégrée ou exécutée.

Prochaine tranche : contrôleur MBC1, validation des tailles et commutation des banques ROM/RAM ; la sauvegarde batterie suivra lorsque la RAM de cartouche sera disponible.

## Contrôleur MBC1 standard

La [CI 52136924005](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52136924005) de ROM-only a réussi sur Linux et Windows ainsi qu'en compilation Android ; son job macOS était encore en attente au moment de ce relevé.

`cartridge/mbc1.hpp` contient uniquement les registres et la sélection des banques du MBC1 standard. Cartridge possède la ROM et la RAM et sélectionne ce contrôleur pour les types 01 (MBC1), 02 (MBC1+RAM) et 03 (MBC1+RAM+BATTERY). Le type 00 conserve son comportement ROM-only. Aucune allocation n'intervient lors des accès cartouche ; les vecteurs sont dimensionnés au chargement, après vérification de la taille réelle, de la taille déclarée et du checksum. La ROM est copiée et la RAM est initialement à zéro dans le modèle de référence.

Les codes ROM 00 à 06 désignent 2 à 128 banques de 16 Kio (32 Kio à 2 Mio). Le type 00 exige toujours 32 Kio. Les types 00/01 exigent le code RAM 00 ; les types 02/03 acceptent 02 (8 Kio) ou 03 (32 Kio) lorsque la ROM ne dépasse pas 512 Kio. Les cartouches MBC1 de 1 ou 2 Mio ne peuvent adresser qu'une banque RAM au maximum. Les tailles supérieures, incohérentes, non standard et les autres types sont refusés avant copie. Le mode synthétique reste limité à 32 Kio et sans contrôleur.

Registres :
- 0000-1FFF : autorisation RAM lorsque le nibble bas vaut A ; sinon lecture FF et écriture ignorée.
- 2000-3FFF : cinq bits bas de banque ROM ; la valeur zéro est interprétée comme un avant le masquage des lignes non câblées. Une petite ROM peut ainsi exposer la banque 0 dans la fenêtre haute si le registre brut est non nul.
- 4000-5FFF : deux bits hauts ; ils étendent la banque ROM au-delà de 512 Kio ou sélectionnent une banque RAM.
- 6000-7FFF : bit de mode ; en mode simple, fenêtre ROM basse et RAM fixées en banque 0. En mode avancé, elles suivent les bits hauts sur les cartouches qui possèdent les lignes d'adresse nécessaires. La fenêtre ROM haute conserve les bits hauts dans les deux modes.

Le bus applique toujours ses M-cycles et le même ordre de lecture/écriture. OAM DMA peut maintenant lire A000-BFFF, avec les conflits CPU du bus cartouche comme pour une source ROM ; GDMA/HDMA acceptent aussi A000-DFFF sans franchir E000. Les mêmes lectures de Cartridge alimentent CPU et DMA ; une commutation MBC1 entre deux blocs HDMA est donc immédiatement observable. Les autres restrictions et approximations DMA demeurent.

La sonde ROM utilise un tampon de taille variable borné entre 32 Kio et 2 Mio avant allocation et lecture. Elle délègue le format au constructeur Cartridge et refuse les données supplémentaires ou tronquées, les tailles incompatibles et les checksums invalides.

Sources : [Pan Docs, MBC1](https://gbdev.io/pandocs/MBC1.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html). [RavenCore 473eeb0, mbc1.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc1.hpp) a été consulté pour les règles des registres ; la logique a été réécrite avec un contrôleur de taille fixe et des vecteurs bornés, sans hiérarchie virtuelle ni état persistant repris.

Limites : les images MBC1M de compilation multijeux partagent les mêmes types d'en-tête mais ont un câblage différent. Elles ne sont pas détectées, peuvent être acceptées et ne sont alors pas correctement mappées. La pile du type 03 n'est pas encore persistée ; les données RAM sont volatiles à la fermeture. Pas de reproduction du bus flottant, de démarrage matériel, ni de prise en charge DMG. La validation des fichiers reste en C++26 avec des spans et des bornes vérifiées ; aucun FFI n'est ajouté pour ce chemin simple.

Preuves : cgb_mbc1 couvre les sept tailles ROM, tous les modes et valeurs des registres de banques avec un oracle modulo, les tailles et combinaisons incohérentes, RAM absente/désactivée et conservation de ses quatre banques, RAM fixe y compris sur grandes ROM, le mappage cadencé aux deux vitesses CPU, OAM DMA et GDMA depuis ROM/SRAM, les conflits cartouche, HDMA avec changement de banque entre blocs, et un programme original de commutation ROM. La suite ROM-only conserve ses tests de rejet, en remplaçant les types désormais valides par des valeurs réellement non prises en charge. Les 20 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM-only et MBC1 synthétiques, checksum erroné, taille réelle incompatible, image tronquée et dépassement de la limite. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : MBC2, sélection du registre par le bit A8 de l'adresse et RAM interne de 512 nibbles. La persistance des sauvegardes batterie reste un travail séparé.

## Contrôleur MBC2

La [CI 52137631755](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52137631755) de MBC1 a réussi sur Linux et Windows ainsi qu'en compilation Android ; son job macOS était encore en attente au moment de ce relevé.

`cartridge/mbc2.hpp` modélise les registres et la RAM interne du MBC2. Cartridge sélectionne exclusivement ROM-only, MBC1 ou MBC2 via une std::variant, sans allocation supplémentaire pour le contrôleur ni hiérarchie virtuelle. Les types 05 (MBC2) et 06 (MBC2+BATTERY) acceptent les codes ROM 00 à 03 : 2 à 16 banques de 16 Kio (32 à 256 Kio). Le code RAM doit être 00 car la RAM est intégrée au contrôleur. Toute taille supérieure ou incohérente, tout type non pris en charge et tout checksum d'en-tête invalide sont refusés avant copie. Les contrats ROM-only et MBC1, ainsi que l'exigence CGB natif, restent inchangés.

La fenêtre 0000-3FFF expose toujours la banque 0. La fenêtre 4000-7FFF expose initialement la banque 1. Les écritures dans 0000-3FFF sont décodées par le bit A8 de l'adresse : s'il est nul, la RAM est activée uniquement lorsque les quatre bits bas de la valeur forment A ; s'il est à un, les quatre bits bas sélectionnent la banque ROM. Le zéro est interprété comme un avant le masquage des lignes de ROM non câblées. Les écritures dans 4000-7FFF ne modifient aucun registre.

Le MBC2 possède 512 cellules de quatre bits, représentées chacune par un octet avec seulement le nibble bas significatif. Les neuf bits bas de l'adresse sélectionnent la cellule dans A000-BFFF ; A200-BFFF contient quinze miroirs de A000-A1FF. Les écritures ignorent les quatre bits hauts. Le modèle fixe à F le nibble haut des lectures actives (indéfini selon Pan Docs), et retourne FF lorsque la RAM est désactivée. Les écritures désactivées sont ignorées et la désactivation ne détruit pas les cellules. La RAM de référence est initialisée à zéro, sans prétendre reproduire l'état électrique au démarrage.

CPU, OAM DMA, GDMA et HDMA partagent le même accès cartouche existant ; les lectures DMA de RAM MBC2 respectent les miroirs et les nibbles sans modifier la logique de timing du bus. La sonde ROM utilise la même validation bornée que pour ROM-only/MBC1 ; son aide indique maintenant MBC2. La RAM du type 06 reste volatile à la fermeture tant que la persistance batterie n'est pas implémentée.

Sources : [Pan Docs, MBC2](https://gbdev.io/pandocs/MBC2.html) et [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html). [RavenCore 473eeb0, mbc2.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc2.hpp) a été consulté pour confirmer le décodage de A8 et la représentation des quatre bits hauts. Implémentation originale adaptée à Cartridge et au modèle de bus CorvusCore ; aucun état persistant repris.

Preuves : cgb_mbc2 vérifie les deux types et quatre tailles ROM, toutes les valeurs écrites et toutes les pages de sélection A8, la substitution de zéro et le masquage, les adresses hors registre, l'indépendance de l'activation RAM, les 512 cellules avec trois motifs distincts dans les 16 fenêtres miroir, les écritures et lectures quatre bits, la conservation après désactivation, les accès CPU et DMA aux deux vitesses, et l'exécution d'un programme original qui commute de banque et écrit puis lit la RAM via un miroir. Le constructeur de ROM synthétique à banques numérotées est partagé par cgb_mbc1 et cgb_mbc2 sans changer les scénarios MBC1. Le test ROM-only conserve ses rejets en remplaçant le type 05 devenu valide par 04. Les 21 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM-only, MBC1 et MBC2 synthétiques et sur rejet des tailles et codes RAM invalides. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : MBC3 avec commutation ROM/RAM, puis horloge RTC déterministe alimentée par le temps émulé. Les sauvegardes batterie resteront une responsabilité séparée.

## Contrôleur MBC3 sans RTC

La [CI 52138255355](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52138255355) de MBC2 a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`cartridge/mbc3.hpp` modélise le MBC3 standard sans horloge. Cartridge sélectionne ce contrôleur via la std::variant existante pour les types 11 (MBC3), 12 (MBC3+RAM) et 13 (MBC3+RAM+BATTERY). Les codes ROM 00 à 06 désignent 2 à 128 banques de 16 Kio (32 Kio à 2 Mio). Le type 11 exige le code RAM 00 ; les types 12/13 acceptent 02 (8 Kio) ou 03 (32 Kio), même avec 2 Mio de ROM. Les types 0F/10 avec RTC sont explicitement refusés avant copie tant que l'horloge n'est pas implémentée. MBC30 (4 Mio ROM ou 64 Kio RAM) n'est pas pris en charge. La validation CGB native et les règles de checksum restent inchangées.

Registres :
- 0000-1FFF : accès RAM activé lorsque le nibble bas vaut A ; sinon retourne FF et ignore les écritures.
- 2000-3FFF : sept bits de banque ROM ; la valeur zéro est interprétée comme un avant le masquage de taille. Les banques 20, 40 et 60 hexadécimales sont accessibles dans la fenêtre haute, contrairement au MBC1. La fenêtre basse reste en banque 0.
- 4000-5FFF : sélection RAM maintenue sur quatre bits (convention reprise du modèle RavenCore). Les banques physiquement présentes parmi 00-03 sont accessibles si la RAM est activée. Une banque absente (y compris les sélections 04-07) ou une sélection RTC (08-0C) retourne FF et ignore les écritures, sans miroir entre banques dans cette référence. Les autres sélections restent non mappées.
- 6000-7FFF : aucun effet pour les cartouches sans RTC ; aucune horloge factice n'est introduite.

Cartridge conserve la propriété des vecteurs ROM/RAM. La même vérification d'adresse RAM et de borne d'index sert aux lectures et écritures MBC1/MBC3, en préservant les règles de miroir existantes du MBC1. Le MBC2 garde sa RAM interne. CPU et DMA utilisent les mêmes lectures, sans changement du timing du bus ni allocation lors des accès. La sonde ROM conserve ses limites et sa validation unique et annonce le MBC3 sans RTC.

Sources : [Pan Docs, MBC3](https://gbdev.io/pandocs/MBC3.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html). [RavenCore 473eeb0, mbc3.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc3.hpp) a été consulté pour les registres et les sélections RAM hors limites. Implémentation originale adaptée à Cartridge ; ni horloge hôte, ni RTC, ni persistance repris. Les sélections non mappées et la réponse FF sont des conventions de référence à confronter à la machine physique. La RAM du type 13 reste volatile à la fermeture.

Preuves : cgb_mbc3 vérifie les sept tailles ROM, toutes les valeurs de banque, les banques 20/40/60, la fenêtre basse fixe, les trois types sans RTC et les combinaisons ROM/RAM incohérentes, le refus des types RTC et des tailles MBC30, les quatre banques RAM indépendantes même avec 2 Mio de ROM, la RAM 8 Kio et les sélections absentes, l'activation/désactivation, les accès CPU et DMA aux deux vitesses, et l'exécution d'un programme original qui commute vers la banque ROM 20 et écrit/lit la banque RAM 3. Les 22 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM-only, MBC1, MBC2 et MBC3 sans RTC synthétiques, ainsi que le rejet des types RTC et des tailles MBC30. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : RTC MBC3 déterministe alimenté par l'horloge émulée, registres de secondes/minutes/heures/jours, latch, halt et report de jours ; accepter les types 0F/10 uniquement après cette validation. Les sauvegardes batterie resteront une responsabilité séparée.


## Horloge RTC du MBC3

La [CI 52139603059](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52139603059) du MBC3 sans RTC a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

Les types 0F (MBC3+TIMER+BATTERY, sans RAM externe) et 10 (MBC3+TIMER+RAM+BATTERY, RAM 8 ou 32 Kio) sont maintenant acceptés. Les types 11 à 13 restent dépourvus de RTC. Les contraintes ROM du MBC3 standard et la validation CGB native restent inchangées.

`cartridge/rtc.hpp` contient les cinq registres vivants et leur copie verrouillée. La sélection 08/09/0A/0B/0C mappe respectivement secondes, minutes, heures, jour bas et jour haut sur A000-BFFF lorsque l'accès RAM/RTC est activé. Le registre jour haut contient les bits jour 8, Halt et Carry uniquement. Une séquence 00 puis 01 dans 6000-7FFF actualise la copie, indépendamment de l'activation RAM/RTC ; une autre valeur rompt la séquence. Les lectures observent la copie, les écritures modifient les compteurs vivants. Les secondes, minutes et heures évoluent avec leurs retenues ; après le jour 511, le jour revient à 0 et Carry reste positionné jusqu'à une écriture qui l'efface.

Le RTC utilise exactement 4 194 304 dots émulés par seconde, avec un accumulateur de fraction entière. Bus transmet ses dots à Cartridge à chaque M-cycle et pendant la transition KEY1, sans doubler la vitesse de l'horloge en double vitesse. Halt gèle le compteur et la phase. Les accès DMA observent la même copie RTC que le CPU. Aucune horloge système, synchronisation en arrière-plan ni persistance batterie n'est introduite. Le temps ne progresse pas lorsque l'émulation ne produit pas de dots (notamment STOP ordinaire dans le modèle actuel), ni lorsque le programme est fermé. Cette convention est volontairement déterministe et ne reproduit pas l'oscillateur autonome d'une cartouche physique.

L'état initial est nul. L'écriture des secondes remet la phase fractionnaire à zéro ; les autres écritures et Halt la conservent. Les écritures sont masquées aux bits des registres. Les valeurs hors plage avancent jusqu'au débordement de leur champ, sans retenue supplémentaire ; la retenue calendaire ne se produit que depuis 59 secondes/minutes ou 23 heures. Les délais électriques d'accès RTC et l'état initial réel restent à confronter au matériel.

Sources : [Pan Docs, MBC3](https://gbdev.io/pandocs/MBC3.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html), et [RavenCore 473eeb0, mbc3.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc3.hpp) pour les masques de registres et la copie verrouillée. La [description publique des scénarios rtc3test](https://github.com/aaaaaa123456789/rtc3test/blob/master/tests.md) a servi à préciser le comportement des écritures des secondes et débordements hors plage ; aucun code ni ROM de cette suite n'est repris. Réécriture adaptée au bus en dots de CorvusCore, sans reprendre la synchronisation avec l'heure hôte.

Preuves : cgb_rtc couvre les types avec et sans RTC, la séparation RAM/RTC, les sélections ouvertes, le verrouillage stable et les séquences interrompues, les limites de seconde, les retenues, les jours 255 et 511, Halt, Carry, les masques, le débordement hors plage, la remise à zéro et la conservation de fraction, et les accès bus/DMA aux deux vitesses. La régression des types sans RTC est conservée. Les 23 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM synthétiques et rejet des en-têtes invalides. Revue indépendante finale sans défaut identifié. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : MBC5 standard, avec banques ROM/RAM étendues, sans moteur de vibration. La sauvegarde batterie et le temps hors émulation restent séparés.


## Contrôleur MBC5 standard

La [CI 52174783099](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52174783099) du RTC MBC3 a réussi sur Linux, Windows et Android (compilation uniquement) ; le job macOS a été annulé.

`cartridge/mbc5.hpp` modélise les types 19 (MBC5), 1A (MBC5+RAM) et 1B (MBC5+RAM+BATTERY). Les codes ROM 00 à 08 désignent 2 à 512 banques de 16 Kio (32 Kio à 8 Mio). Le type 19 exige le code RAM 00 ; les types 1A/1B acceptent 02 (8 Kio), 03 (32 Kio), 04 (128 Kio) et 05 (64 Kio). Le code RAM 05 correspond à une capacité adressable par le registre quatre bits, selon la table des tailles d'en-tête. Les variantes avec vibration 1C/1D/1E restent refusées : leur bit 3 sélectionne le moteur et non une banque RAM. Les limites des autres contrôleurs, le format CGB natif, la correspondance exacte de taille et le checksum restent vérifiés avant copie.

Registres :
- 0000-1FFF : accès RAM activé lorsque le nibble bas vaut A ; sinon retourne FF et ignore les écritures.
- 2000-2FFF : huit bits bas de banque ROM.
- 3000-3FFF : bit haut de banque ROM ; seuls les bits câblés par la taille ROM sont utilisés. Les deux écritures sont indépendantes et la fenêtre 4000-7FFF peut sélectionner la banque zéro. La fenêtre basse reste en banque 0 ; la banque haute initiale vaut 1.
- 4000-5FFF : quatre bits de sélection RAM, indépendants du registre ROM. Les banques absentes retournent FF et ignorent les écritures, sans miroir entre banques dans cette référence.
- 6000-7FFF : écritures sans effet.

Cartridge conserve les vecteurs ROM/RAM et la validation d'indices commune. CPU, OAM DMA, GDMA et HDMA utilisent les mêmes lectures, sans modification de l'horloge ou de la logique du bus. La sonde ROM utilise la nouvelle borne globale de 8 Mio ; chaque contrôleur conserve sa limite propre. La RAM du type 1B reste volatile à la fermeture.

Sources : [Pan Docs, MBC5](https://gbdev.io/pandocs/MBC5.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html), et [RavenCore 473eeb0, mbc5.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc5.hpp) ainsi que son [cartridge_header.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/cartridge_header.hpp) pour les masques de banque, tailles et accès RAM. Implémentation adaptée à Cartridge et à la std::variant existante, sans reprise de la vibration ou de la persistance. Le retour FF pour une banque RAM absente reste une convention à confronter à la machine physique.

Preuves : cgb_mbc5 vérifie les neuf tailles ROM, toutes les sélections de banque (y compris 000/100/1FF), le masquage, les fenêtres, les types sans et avec RAM, les quatre tailles RAM et l'activation par nibble bas, les en-têtes invalides et le refus de la vibration. Les accès CPU, OAM DMA et GDMA sont testés aux deux vitesses, avec un programme original qui commute vers la banque ROM 1FF et écrit/lit la banque RAM F. Les 24 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM synthétiques, y compris 8 Mio et rejet des en-têtes incohérents. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : variante MBC5 avec vibration, en séparant la sélection RAM de l'état du moteur, avant la persistance batterie.


## MBC5 avec vibration

La [CI 52178213779](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52178213779) du MBC5 standard a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

Les types 1C (MBC5+RUMBLE), 1D (MBC5+RUMBLE+RAM) et 1E (MBC5+RUMBLE+RAM+BATTERY) sont acceptés par le même contrôleur, sans nouveau mapper. Ils conservent les neuf bits de sélection ROM et la limite de 8 Mio. Le type 1C exige le code RAM 00 ; les types 1D/1E autorisent 02 (8 Kio), 03 (32 Kio) et 05 (64 Kio). Le code RAM 04 (128 Kio) est refusé pour ces variantes car seuls trois bits restent disponibles pour la banque RAM.

Le registre écrit dans 4000-5FFF conserve quatre bits. Pour les cartouches à vibration, les bits 0 à 2 sélectionnent la RAM et le bit 3 contrôle l'état du moteur, même si aucune RAM n'est présente ou si son accès est désactivé. L'état initial du moteur est arrêté ; il reste inchangé pendant les cycles et écritures hors de son registre. Pour les types 19/1A/1B sans vibration, les quatre bits continuent de sélectionner la RAM et aucun moteur fictif n'est activé. Les autres contrôleurs exposent un état de vibration faux.

`Cartridge::rumble_active()` et `Bus::rumble_active()` permettent d'observer ce signal binaire sans faire avancer le temps. Aucun appel à un périphérique haptique, calcul d'intensité ou événement système n'est introduit. Un futur adaptateur pourra observer le signal ; la restitution de sa modulation et les éventuelles files d'événements restent hors périmètre. Le bus de référence, les accès CPU et DMA, la validation ROM et le comportement de la RAM absente restent inchangés. La sonde ROM accepte désormais les variantes à vibration. La RAM du type 1E n'est pas encore persistante.

Sources : [Pan Docs, MBC5](https://gbdev.io/pandocs/MBC5.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html), et [RavenCore 473eeb0, mbc5.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc5.hpp) pour la distinction entre le bit du moteur et la banque RAM. Le signal est dérivé du registre existant sans dupliquer l'état.

Preuves : cgb_rumble couvre les trois types à vibration, les en-têtes incohérents, les trois tailles RAM, les 256 valeurs écrites au registre, l'adresse de début et de fin de la fenêtre, l'activation indépendante de la RAM, l'absence de RAM, les instances indépendantes, le maintien de la sélection ROM haute, la distinction des banques 0 et 8 sur MBC5 standard, les transferts OAM DMA/GDMA en vitesse normale et double, et un programme original qui active puis arrête le moteur avec les cycles attendus. Les 25 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM synthétiques et rejet de tailles RAM invalides. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : interface d'export et d'import de la RAM des cartouches à batterie, sans accès disque dans le cœur. Le format persistant du RTC et le temps hors émulation seront traités séparément.


## RAM batterie de cartouche

La [CI 52179161956](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52179161956) du MBC5 à vibration a réussi sur Linux et Windows, ainsi qu'en compilation Android ; le job macOS reste à confirmer.

Cartridge conserve le bit de présence batterie issu de l'en-tête validé. Les cartouches 03 (MBC1), 06 (MBC2), 10 et 13 (MBC3), 1B et 1E (MBC5) exposent leur RAM persistante. Le type 0F, doté d'une batterie mais sans RAM externe, ne propose aucun transfert RAM ; son RTC sera traité séparément. Les cartouches sans batterie et les images synthétiques sans validation ne proposent pas cette interface.

L'interface interne est disponible sur Cartridge et Bus :
- `battery_ram_size()` retourne le nombre d'octets requis, ou zéro en l'absence de RAM batterie.
- `export_battery_ram(std::span<std::uint8_t>)` copie la RAM physique dans le tampon fourni.
- `import_battery_ram(std::span<const std::uint8_t>)` restaure la RAM depuis le tampon fourni.

Les deux transferts retournent false sans modifier le tampon de sortie ni la RAM lorsque la taille est incorrecte ou lorsque la taille attendue vaut zéro. Une taille exacte et non nulle est requise. L'ordre est celui des banques physiques, du premier au dernier octet, sans en-tête ni registre. Le MBC2 utilise 512 octets, un nibble bas par cellule ; le nibble haut est ignoré à l'import et nul à l'export. Le format brut est un contrat interne de transfert, pas un format d'état instantané ni une promesse de compatibilité avec tous les fichiers .sav.

Les limites d'activation RAM, sélections de banques, registres RTC et vibration restent inchangés pendant un transfert. Aucun cycle émulé, allocation de tampon ou accès disque n'est ajouté par ces fonctions. Les appels doivent être effectués à une frontière d'exécution par le propriétaire du cœur, sans accès CPU concurrent ; le futur adaptateur identifiera la ROM associée aux données, choisira le fichier et gérera la persistance. Il n'y a pas de détection d'identité ROM, checksum de sauvegarde, suivi de modifications ni écriture automatique sur disque. Le RTC et le temps hors émulation ne sont pas inclus dans la RAM exportée.

Sources : [Pan Docs, The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html), [RavenCore 473eeb0, cartridge.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/cartridge.hpp), [cartridge_header.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/cartridge_header.hpp) et [mbc2.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc2.hpp). La représentation brute des cellules est adaptée à la RAM interne de MBC2 et au stockage de CorvusCore. Contrairement à l'import partiel de RavenCore, CorvusCore exige la taille exacte et refuse les données tronquées ou trop longues.

Preuves : cgb_battery vérifie toutes les variantes batterie et leurs tailles RAM, l'absence de transfert sur les cartouches non persistantes et le RTC seul, la restauration dans une nouvelle instance, chaque octet de chaque banque, l'indépendance des registres, les tampons tronqués, trop longs et vides, l'absence de modification après refus, les nibbles et miroirs MBC2, ainsi que l'observation CPU et OAM DMA des données restaurées aux deux vitesses. Les 26 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions de la sonde ROM sont conservées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : persistance du RTC MBC3 déterministe, distincte de la RAM brute, avec validation des compteurs et de la fraction de seconde avant restauration. Aucun rattrapage de l'heure hôte sans décision explicite.


## Persistance du RTC MBC3

La [CI 52180315163](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52180315163) de la RAM batterie a réussi sur Linux et Windows, ainsi qu'en compilation Android ; le job macOS reste à confirmer.

Cartridge et Bus exposent `battery_rtc_size()`, `export_battery_rtc(std::span<std::uint8_t>)` et `import_battery_rtc(std::span<const std::uint8_t>)` sur le même principe que les transferts RAM, sans allocation ni cycle émulé. Seuls les types 0F et 10 possèdent un RTC batterie. Le type 0F est utilisable avec cette interface même en l'absence de RAM externe.

Bloc RTC indépendant, version 1 (10 octets) :
- Octet 0 : version 1.
- Octets 1 à 5 : registres vivants secondes, minutes, heures, jour bas, jour haut (bit jour 8, Halt et Carry).
- Octets 6 à 9 : phase fractionnaire en dots, entier non signé de 32 bits little-endian.

Le bloc est encodé explicitement sans sérialiser la disposition mémoire d'une structure C++. L'import exige la taille et la version exactes, le respect des masques 3F/3F/1F/FF/C1 et une phase strictement inférieure à 4 194 304 dots. Les valeurs hors plage calendaire mais représentables par les bits du matériel restent acceptées, conformément au comportement existant du RTC. Une erreur laisse l'intégralité de l'état inchangée. Un export refusé ne modifie pas le tampon. Le bloc ne contient ni date hôte ni format de fichier global ; il n'est pas compatible avec le pied RTC de RavenCore et ne prétend pas être un fichier .sav standard.

L'export n'effectue pas de latch. L'import restaure les registres vivants et la phase sans modifier la copie verrouillée, son armement, la sélection ROM/RAM/RTC ou l'activation RAM. Une nouvelle instance conserve sa copie verrouillée initiale jusqu'à la commande 00/01 ; la sauvegarde batterie n'est pas un état instantané. Le signal Halt suspend également la fraction restaurée. Carry reste sticky et la reprise après le jour 511 suit les règles existantes. La RAM et le RTC sont transférés séparément. Comme les transferts RAM, ces opérations sont réservées au propriétaire du cœur à une frontière d'exécution. Aucun accès disque, rattrapage du temps hors émulation, contrôle d'identité ROM ou checksum global n'est introduit.

Source : [RavenCore 473eeb0, mbc3.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc3.hpp) consulté pour la distinction entre horloge vivante et latch ainsi que l'encodage little-endian. CorvusCore utilise un bloc distinct sans époque hôte, adapté à son horloge en dots. Les masques et les comportements matériels restent ceux de la tranche RTC précédente.

Preuves : cgb_rtc_battery vérifie les types avec et sans RTC, le format octet par octet, les tailles et versions invalides, les bits réservés, la phase hors limite, l'atomicité du refus, la reprise exacte dans une nouvelle instance, Halt et Carry lors du passage jour 511 vers 0, les valeurs hors plage représentables, l'indépendance RAM/latch/armement et sélection ROM et la reprise d'une seconde aux deux vitesses sans cycle de transfert. Les 27 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions de la sonde ROM sont conservées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : démarrage CGB sans BIOS propriétaire, avec état post-boot de référence ; les états instantanés versionnés et l'adaptateur de sauvegarde sur disque restent à développer.
