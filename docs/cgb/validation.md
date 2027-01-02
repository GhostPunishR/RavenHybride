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

## Validation externe Blargg CGB Sound

La sonde accepte `--blargg`, distinct de `--mooneye`. Le [protocole mémoire publié par Shay Green (Blargg)](https://github.com/retrio/gb-test-roms/blob/c240dd7d700e5c0b00a7bbba52b53e4ee67b5f15/cgb_sound/readme.txt) définit la signature DE B0 61 à A001-A003 et le statut à A000 (80 en cours, 00 succès, autres valeurs échec). La sonde observe d'abord la signature avec l'état en cours, puis un statut final avec signature valide, sans cycle supplémentaire ni écriture de cartouche. Elle affiche `blargg_code` en décimal uniquement lorsqu'un verdict est reconnu. Le mode historique et le protocole Mooneye restent inchangés. Cette option est réservée aux tests utilisant ce protocole, pas à toutes les ROM Blargg.

```sh
cgb_rom_probe /chemin/externe/01-registers.gb 10000000 --blargg
```

Les 12 ROM individuelles CGB Sound ont été obtenues à partir du [miroir public des ROM de diagnostic de Blargg](https://github.com/retrio/gb-test-roms/tree/c240dd7d700e5c0b00a7bbba52b53e4ee67b5f15/cgb_sound/rom_singles), révision c240dd7d700e5c0b00a7bbba52b53e4ee67b5f15, et vérifiées par empreinte de blob Git. Aucune ROM, source tierce ou donnée de test tierce n'est versionnée. Les fichiers restent hors dépôt suivi. Mooneye est sous licence MIT, mais ses binaires n'ont pas pu être obtenus dans cet environnement.

| ROM individuelle | SHA-256 |
| --- | --- |
| `01-registers.gb` | `8415d6c69f7954e9365a586bac235f5ce39270ece32c09cb8ebbbff043b9852c` |
| `02-len ctr.gb` | `a1ccf47375a2bede3077ac85a4903cb037dd8a4c7c85fc5d0c176af52915271f` |
| `03-trigger.gb` | `70173be396d14ac955c47aededcee90ba994206cc403273d0bb49ba163ae23ef` |
| `04-sweep.gb` | `abfd1f6fa9e6701e46135ac9f5bb5b10a46cde22d0fc34922636aa09a5647483` |
| `05-sweep details.gb` | `f51a80c5538fe4b3afbc5c9af0e689a67869b1e2bbb73d4c60a8874826d056cb` |
| `06-overflow on trigger.gb` | `5701414d13ba55d25b59d13076e2e9cb59a9da6890595b41464f957605e317c0` |
| `07-len sweep period sync.gb` | `47d57ba87c3a93050ee340cf49b9d276e62e9573542b92b1de5fa2f17e3716c1` |
| `08-len ctr during power.gb` | `be7948c70946e0b81c178b8778ef1907231e734650062f8fa8cdb1ceb5ac8c65` |
| `09-wave read while on.gb` | `9b101c68b2de1930df74c19aaf22cce74d37dd5aade93855c805ecb2e1e83fd3` |
| `10-wave trigger while on.gb` | `cbea1771a5384f4d8f8a249056224a750ad5ee4671297836e4ba87e689af2a23` |
| `11-regs after power.gb` | `d347dd195a78c2d0f665b94da493a857218f032b014654b84ddb01f7b8e9befc` |
| `12-wave.gb` | `7bbd2e78e159de4297f567fec7851f9b90c3076d18d1043af5f30e14bd66cd0a` |

Baseline moteur : commit 47699558cf7b0d18a3fa011c02a40ac00cb068cb, profil CGB post-boot, indicateur CGB natif, budget de 10000000 appels. Les 12 tests, en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), s'arrêtent par `status=error` après 61586 appels, 488940 dots, 4 trames, PC C70D. Une instrumentation locale limitée au message d'exception identifie une écriture FF47 (BGP) non implémentée. Aucun verdict APU n'a été obtenu, et aucun comportement matériel n'est déduit de ces arrêts. Pan Docs, [palettes monochromes](https://gbdev.io/pandocs/Palettes.html), distingue BGP/OBP des palettes CGB ; le traitement des accès et de leur état devra être défini avant d'étendre le moteur.

Tests synthétiques du CLI : signature valide, absence d'état en cours, signature partielle, RAM absente, codes de succès et d'échec, budget, STOP, erreur et exclusivité des protocoles. Les 14 sorties historiques sont identiques à la baseline dans les deux configurations. Revue indépendante sans défaut bloquant. La validation externe reste partielle.

Les 52 vérifications locales passent en strict et sous ASan/UBSan, avec sonde recompilée et binaires moteur/tests inchangés réutilisés. Contrôle typographique et git diff --check réussis. CI de cette tranche à confirmer ; les 12 tests externes restent sans verdict.


### Résultats après traitement des accès CGB

Baseline de reprise : 5cf334c9593a0b542ea8d23869f6bbdced16adc0. La correction FF47-FF49 permet à neuf ROM de réussir. Les ROM 01, 08 et 11 s'arrêtent alors sur l'écriture FF27 non implémentée, après respectivement 182565, 195420 et 185553 appels. Le traitement de la plage inutilisée FF27-FF2F lève ce second obstacle.

Les 12 ROM individuelles donnent `status=test_pass` et `blargg_code=0` avec le même budget et le même profil post-boot, en compilation stricte et sous ASan/UBSan (sorties complètes identiques). Nombre d'appels de la sonde :

| ROM | Appels |
| --- | ---: |
| 01 | 418163 |
| 02 | 3944265 |
| 03 | 7018132 |
| 04 | 538925 |
| 05 | 517666 |
| 06 | 404368 |
| 07 | 269550 |
| 08 | 1047230 |
| 09 | 291300 |
| 10 | 1972341 |
| 11 | 402234 |
| 12 | 208476 |

Les deux régressions synthétiques échouent sur leur baseline respective et passent après correction ; comparaison de l'état complet et de la cadence, aux deux vitesses. Les 50 suites C++, le SDK C17 et le CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du bus, de l'APU et du SDK, avec réutilisation des objets moteur inchangés. Les tests palette et APU passent également en O0 avec une pile de 1 Mio (moteur lié en O2). CMake indisponible localement, CI multiplateforme à confirmer. Revue indépendante sans défaut bloquant. Aucun changement de format d'état ni d'ABI. Les résultats Blargg ne couvrent pas l'ensemble de la fidélité audio, ni la précision sur machine physique, ni les autres périphériques.
