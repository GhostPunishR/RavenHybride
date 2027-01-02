# CGB - Première tranche de référence

Ces notes conservent les preuves et limites relevées au moment des différentes tranches. Pour l'état actuel de la validation, consulter la [roadmap](../../ROADMAP.md).

[Sommaire CGB](README.md)

Le CPU SM83 de CorvusCore est un interpréteur en cours de développement. La première tranche exécute un programme original en ROM synthétique de 32 Kio, sans boot ROM ni jeu commercial. Cette tranche ne constitue pas un émulateur CGB complet.

- CPU : les 245 opcodes principaux valides (préfixe CB inclus) et les 256 opcodes CB sont décodés. HALT, STOP ordinaire et plusieurs cas atypiques déterministes, dont la transition KEY1 sans pause avec IME désactivé et IRQ en attente, sont modélisés. La course EI différé/STOP/KEY1/IRQ et les onze opcodes invalides sont refusés explicitement plutôt que de simuler un comportement non validé.
- Bus : ROM fixe, 32 Kio de WRAM (8 banques de 4 Kio) avec miroir, 16 Kio de VRAM (2 banques de 8 Kio), 160 octets OAM, HRAM, IE, IF, JOYP, KEY1, VBK, SVBK, DIV/TIMA/TMA/TAC, DMA OAM/VRAM et registres des palettes CGB. Les autres régions et écritures de cartouche sont explicitement refusées.
- Temps : un M-cycle par accès CPU et pour les opérations internes nécessaires. Le compteur de dots de base avance de quatre ou deux dots par M-cycle selon la vitesse.
- Interruptions : priorités, EI différé, DI et entrée à une frontière d'instruction avec pile et acquittement. HALT avec IME actif/inactif, réveil et HALT bug (dont EI suivi de HALT) sont couverts. Les changements de requêtes pendant un accès restent à modéliser.
- État : registres CPU et mémoire contrôlables. Deux instances indépendantes reproduisent le même état, la même mémoire observée et le même compte de M-cycles. Aucun format d'état instantané n'est encore créé.

## Provenance

RavenCore, commit [473eeb0](https://github.com/GhostPunishR/RavenCore/commit/473eeb0ef51946d11748a98ff34d12a4b456575f), sous AGPL v3 : [cpu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cpu/cpu.hpp), [bus.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/memory/bus.hpp). Le découpage par M-cycle, les opérations et les invariants de l'interpréteur ont servi de référence. La tranche est réécrite en types de taille fixe, sans importer le moteur ni ses tables. Le [NOTICE de RavenCore](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/NOTICE.md) identifie les cœurs GB/GBC/GBA comme issus du code maison de RavenEmu de GhostPunishR, sous AGPL v3. Aucune palette externe, ROM ou donnée de tiers n'est reprise.

Documentation matérielle : [Pan Docs](https://gbdev.io/pandocs/), carte mémoire et interruptions ; [RGBDS gbz80](https://rgbds.gbdev.io/docs/), instructions et cycles. Les tests sont écrits pour CorvusCore, sans reprise de ROM de test externe.

## Vérification

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build -R '^cgb_' --output-on-failure
```

Le test synthétique contrôle les registres, les drapeaux, la WRAM, le miroir et 33 M-cycles. Les tests séparés couvrent la priorité des interruptions, la pile, RETI, la désactivation après EI, les limites des opérations arithmétiques, un saut négatif et le refus explicite d'opérations hors périmètre.

Contrôle local : GCC 14.2.0 en mode C++26, avec -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, test réussi. ASan et UBSan passent également avec detect_leaks=0, car LeakSanitizer est incompatible avec l'environnement d'exécution sous ptrace. La [CI 52035499732](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52035499732), sur le commit [1054c5c](https://github.com/CorvusSoftware/CorvusCore/commit/1054c5c451f34ef6c3569adb0cf62ec898c34518), confirme la validation multiplateforme :

| Cible | Compilateur | Résultat |
| --- | --- | --- |
| Linux x86-64 | GCC 14.2.0 | 2/2 tests CTest réussis |
| Windows x86-64 | Clang 19.1.5 | 2/2 tests CTest réussis |
| macOS ARM64 | Clang 18.1.8 | 2/2 tests CTest réussis |
| Android ARM64 | Clang 21.0.0, NDK r30 | Bibliothèque statique corvus_cgb compilée ; exécution non vérifiée |

Les deux tests natifs sont la preuve ABI C/Rust et le test cgb_cpu. Les trois exécutions natives confirment les 33 M-cycles attendus. La phase 1 est validée pour ce périmètre, pas pour l'ensemble du CPU ou du matériel CGB.
