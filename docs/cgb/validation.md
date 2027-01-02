# CGB - Validation et sonde ROM

Ces notes conservent les preuves et limites relevées au moment des différentes tranches. Pour l'état actuel de la validation, consulter la [roadmap](../../ROADMAP.md).

[Sommaire CGB](README.md)

## Consolidation CPU, PPU et DMA

La [CI 52106349028](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52106349028) de la tranche OBJ est verte sur Linux, Windows, macOS ARM64 et Android ARM64 (compilation uniquement sur Android).

Le test cgb_integration exécute un programme original SM83 qui arme un HDMA au mode 2, active les IRQ STAT mode 0 et VBlank, puis alterne HALT et JR. Avec SCX=1, le premier HBlank est observé par le CPU après 256 dots en vitesse normale et 254 en double vitesse. Dans le modèle courant, le bloc HDMA est armé avant le réveil HALT puis copié avant l'entrée dans l'ISR STAT (IME, SP et PC inchangés à la fin du transfert). Le test vérifie les 144 traitements STAT, un traitement VBlank, le retour de la pile, une trame achevée et les 23040 pixels RGB555 (première ligne avant HDMA, suivantes après). Un scénario indépendant éteint le LCD pendant le mode 3, vérifie la remise à blanc, l'absence de front STAT parasite à l'extinction et le redémarrage des FIFO et du rendu. Ces assertions verrouillent le comportement de référence actuel ; elles ne constituent pas une mesure du timing matériel.

### Sonde ROM locale

À cette tranche, l'outil `tools/cgb/rom_probe.cpp` charge uniquement des images de cartouche sans MBC de 32768 octets (type et taille déclarés 00/00). La validation a depuis été renforcée dans la section [Cartouche ROM-only](cartridge.md#cartouche-rom-only). Aucun fichier ROM n'est livré. La sonde réutilise le CPU et le bus de référence sans modifier les timings et exécute au maximum le nombre demandé d'appels à step (1 à 100000000). Le départ est synthétique : PC=0100, autres registres CPU à zéro, pas de BIOS ni d'état post-boot validé. Pas de serial, MBC, SRAM, APU complète ni mode DMG complet à cette étape.

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DCORVUSCORE_BUILD_TOOLCHAIN_PROBE=OFF
cmake --build build --target cgb_rom_probe
build/tools/cgb/cgb_rom_probe /chemin/vers/test.gb 1000000
```

Pour un générateur multiconfiguration, sélectionner la configuration au build puis utiliser le chemin de l'exécutable correspondant. Le résultat affiche le statut, le nombre d'appels terminés, les dots, les trames, les registres SM83 et LY/STAT/IF/IE, ainsi qu'une empreinte FNV-1a 64 bits des pixels RGB555 (octet bas puis octet haut). Le statut budget_reached ou stopped est une observation, pas un verdict de réussite du test ; error ou une entrée refusée donne un code de sortie non nul. HALT continue de faire avancer le matériel ; STOP sans progression arrête la sonde.

Pour une validation externe reproductible, conserver hors dépôt la ROM autorisée, sa source et révision, son SHA-256, le commit CorvusCore, la révision CGB visée, le budget et la sortie. Comparer un résultat uniquement au protocole de la suite et aux conditions initiales qu'elle exige. Par exemple, [Mooneye Test Suite](https://github.com/Gekkio/mooneye-test-suite) utilise notamment une signature dans B/C/D/E/H/L et un point de contrôle LD B,B ; la sonde n'intercepte pas encore ce point de contrôle ni les transferts série. Les tests qui dépendent de ces fonctionnalités ou des états post-boot ne peuvent pas être déclarés réussis par cette sonde.

Preuves locales : douze suites CGB exécutées avec GCC 14.2.0, `-std=c++2c -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror`, puis avec `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer` et les mêmes avertissements (`ASAN_OPTIONS=detect_leaks=0`). Sonde vérifiée avec des ROM synthétiques temporaires : boucle JR (10 appels, 120 dots, sorties identiques sur deux exécutions), STOP sans réveil, opcode invalide, tailles incorrectes, en-têtes non pris en charge et budgets invalides. La boucle a aussi été vérifiée sous sanitizers. CMake absent localement : exécution directe avec g++, CI de cette tranche à confirmer. Revue indépendante sans défaut bloquant ; les assertions IME, SP et PC ont été renforcées à la suite de la revue. Aucune ROM publique externe ni machine physique testée. Aucun changement de comportement du moteur dans cette tranche.

Prochaine tranche : commencer l'APU de référence CGB avec des preuves synthétiques ciblées. Les mesures externes du PPU et les limitations du démarrage, de la cartouche et du port série restent ouvertes.


## Protocole de validation ROM Mooneye

La sonde locale accepte désormais `--mooneye` avec le budget existant et, si nécessaire, `--test-entry`. Le profil par défaut reste CGB post-boot. L'observation facultative de `Cpu::step` (relayée par Machine) reçoit l'opcode principal uniquement après exécution réussie d'une instruction, sans lecture, cycle ni état persistant supplémentaire. Une interruption, un blocage DMA, HALT/STOP en attente, une pause KEY1 ou une exception ne fournit aucun opcode ; le préfixe CB reste distinct de son sous-opcode.

Le protocole public décrit par [Mooneye Test Suite](https://github.com/Gekkio/mooneye-test-suite/blob/main/README.markdown#passfail-reporting) utilise LD B,B (40) et les registres B/C/D/E/H/L. La sonde reconnaît la signature de succès (3, 5, 8, 13, 21, 34) et celle d'échec (six 42 hexadécimaux), uniquement à l'instruction réellement exécutée. Les autres marqueurs sont ignorés. Aucun raccourci de timing, aucun code de la suite externe, aucune modification de LY ou du port série.

```sh
cgb_rom_probe /chemin/externe/test.gb 10000000 --mooneye
```

En mode Mooneye, `status=test_pass` renvoie un code de sortie nul, `test_fail`, `budget_reached`, `stopped` et les erreurs renvoient un code non nul. Un budget épuisé ou un STOP sans réveil constitue une absence de verdict, pas une preuve d'échec matériel. Le mode historique conserve ses sorties et codes de retour. Réserver ce protocole aux tests connus : une signature seule n'authentifie pas une ROM.

La suite externe fournit des binaires préconstruits depuis son README. Conserver les ROM autorisées hors dépôt et enregistrer leur SHA-256, leur révision, le modèle CGB visé, le profil, le budget, le commit CorvusCore et la sortie. À ce stade, le chargeur exige encore un en-tête CGB natif 80/C0 ; les tests exigeant un autre modèle, un boot ROM réel ou le port série avant le marqueur restent hors validation. Le port série ne fait pas l'objet d'une simulation fictive pour faire passer les tests.

Le contrat CLI est exercé par un test Python utilisant uniquement des ROM synthétiques temporaires (CTest si Python3 est disponible). Il contrôle les deux signatures, les budgets, STOP, les erreurs, les marqueurs non signés, les opérandes et sous-opcodes CB 40, le PC bloqué en HALT et les options invalides. Le test CPU vérifie l'observation exacte et l'absence de changement d'état, ainsi que les frontières IRQ, DMA, STOP et KEY1.

Preuves locales : 48 suites C++ et le test CLI Python passent avec GCC 14.2.0 en C++26 strict (O2, -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror) et sous ASan/UBSan (detect_leaks=0). Les 14 scénarios de sonde historiques restent identiques à la référence et entre builds strict et instrumenté. Le test CPU en O0 passe avec une pile de 1 Mio (opcode_observation : 666768 octets selon GCC). Revue indépendante sans blocage. CMake indisponible localement : compilation directe, CI à confirmer. Les binaires Mooneye externes n'ont pas pu être récupérés dans cet environnement ; aucun test externe ni matériel physique n'est déclaré validé.

Prochaine tranche : exécuter des ROM autorisées compatibles CGB dès qu'elles sont accessibles ; compléter les registres et le comportement série manquants si nécessaire, sans contourner les tests.
