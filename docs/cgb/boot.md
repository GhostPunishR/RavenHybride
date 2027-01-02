# CGB - Démarrage CGB

Ces notes conservent les preuves et limites relevées au moment des différentes tranches. Pour l'état actuel de la validation, consulter la [roadmap](../../ROADMAP.md).

[Sommaire CGB](README.md)

## Démarrage sans BIOS propriétaire

La [CI 52180730701](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52180730701) du RTC batterie a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`Bus::BootProfile::cgb_post_boot` sélectionne un profil de référence CGB natif pour les images validées (en-têtes CGB 80 ou C0). L'interpréteur initialise son état d'après le profil du bus, sans chemin de démarrage indépendant. Le profil `test_entry` reste le défaut des constructeurs internes afin de conserver les preuves synthétiques existantes. La sonde ROM sélectionne explicitement le profil post-boot et accepte l'option `--test-entry` après le budget pour reproduire son ancien comportement. Les images synthétiques sans en-tête ne peuvent pas sélectionner le profil post-boot.

Registres CPU au point d'entrée : AF=1180, BC=0000, DE=FF56, HL=000D, PC=0100 et SP=FFFE. IME, EI différé, HALT et STOP restent désactivés. Le compteur de dots, les M-cycles, la FIFO audio et le compteur de trames commencent à zéro. Aucun code de démarrage, BIOS, logo ni son de démarrage n'est incorporé ou exécuté.

Valeurs matérielles du profil :
- IF=E1, IE=00, JOYP=CF sans touche ; DIV commence à 2674 (phase choisie selon le profil RavenCore), TIMA/TMA=00, TAC=F8.
- LCDC=91, LY=00, STAT=86 (ligne 0 en mode 2, coïncidence LYC=0), SCX/SCY/WX/WY=00. Ce point de départ PPU est une approximation déterministe, pas le timing exact de la fin de chaque révision de BIOS.
- KEY1=7E, VBK=FE, SVBK=F8 (valeur 0 sélectionne effectivement WRAM 1) ; registre OAM DMA=00 sans transfert actif, VDMA inactif.
- Les palettes BG sont blanches (FF dans chaque octet) ; la palette OBJ, WRAM, VRAM, HRAM, RAM d'onde et OAM sont initialisées à zéro par convention. Les indices de palette restent à zéro. Aucune donnée graphique de démarrage n'est reconstruite.
- APU alimenté, NR52=F1, NR11=BF, NR12=F3, NR50=77, NR51=F3 ; CH1 reste actif mais volume numérique nul (enveloppe épuisée). Le filtre est initialisé à sa charge DC d'équilibre afin de ne pas produire de transitoire artificiel. Les autres canaux sont inactifs et les phases internes sont des valeurs de référence, non une reconstruction du carillon.

Les initialisations opèrent directement sur les composants lors de la construction, sans écritures CPU cadencées ni déclenchement de DMA. Les registres non implémentés (notamment série, infrarouge, registres DMG et contrôle d'un BIOS) ne sont pas ajoutés par cette tranche. Le DIV dépend du modèle et du programme de démarrage ; la phase choisie n'est pas une garantie pour une cartouche quelconque. Les valeurs RAM non initialisées et les états internes PPU/APU réels restent à confronter à la machine physique.

Sources : [Pan Docs, Power-Up Sequence](https://gbdev.io/pandocs/Power_Up_Sequence.html), [Palettes](https://gbdev.io/pandocs/Palettes.html) ; [RavenCore 473eeb0, machine.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/machine/machine.hpp), [timer.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/timers/timer.hpp) et [apu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) pour les registres CPU, la phase DIV choisie et l'état du canal 1 sans relancer son enveloppe. Implémentation adaptée aux composants CorvusCore, sans reprise de données de logo ni de séquence sonore.

Preuves : cgb_boot contrôle les deux indicateurs CGB, les registres CPU et matériels, la conservation du profil historique, le refus du profil post-boot sur une image synthétique non validée, la phase DIV, le démarrage sans DMA ni cycle fantôme, l'exécution d'un programme original qui observe A et la pile, deux instances qui produisent la même première trame blanche et l'absence de signal audio de démarrage. Les 28 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM synthétiques avec le nouveau profil, le profil historique et le rejet d'option invalide. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : états instantanés versionnés par sous-ensembles vérifiables, puis restauration complète de la machine ; le format de sauvegarde sur disque et la validation matérielle restent séparés.
