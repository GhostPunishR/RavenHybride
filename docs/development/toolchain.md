# Toolchain et preuves de compilation

La preuve réside dans tests/toolchain/ et n'est pas le runtime de CorvusCore. Sa configuration CMake et ses sorties de compilation sont locales à ce module. Le CMake racine ne fait que sélectionner le module via CORVUSCORE_BUILD_TOOLCHAIN_PROBE (activé par défaut avec BUILD_TESTING). Elle compile une petite bibliothèque C++26, puis un exécutable Rust qui l'appelle via ABI C. Les cinq valeurs de test vérifient le passage d'un entier de 32 bits et le résultat de rotation. Aucune ROM, dépendance Rust externe ni émulation n'est nécessaire.

## Versions de départ

- CMake 4.2.3 et Ninja 1.13.0 : versions fixées en CI.
- Rust 1.101.0, édition 2024 : fixé par rust-toolchain.toml.
- Linux : GCC 14 ; macOS : LLVM 18 ; Windows : Clang avec outils MSVC. Les patchs observés et attendus en CI sont GCC 14.2.0, Clang Windows 19.1.5 et Clang macOS 18.1.8. Le contrôle CORVUSCORE_EXPECTED_CXX_VERSION refuse un écart. Cela détecte une dérive du runner sans installer de compilateur non vérifié.
- Android : NDK r30 (30.0.16248370), ARM64, API 24. Téléchargement de l'archive officielle par la CI avec contrôle SHA-1, indépendamment de sdkmanager. Le test Android est une compilation et une édition de liens, pas une exécution sur appareil.
- Python 3.12 : uniquement pour la vérification des textes.

C++26 est exigé sans retour silencieux à C++23. La compilation vérifie le mode du langage et utilise le message constexpr de static_assert seulement si sa macro de fonctionnalité est disponible. La preuve affiche également la disponibilité de la macro de bibliothèque SIMD. Aucune fonctionnalité avancée de réflexion ou de contrat n'est requise pour le démarrage.

## Exécuter sur un hôte natif

Avec CMake, Ninja, un compilateur compatible et Rust installés, depuis la racine :

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure --verbose --no-tests=error
python tools/check_text.py
```

Sous Windows, utiliser un environnement développeur MSVC et sélectionner une chaîne C++26 compatible. Sous Android, consulter le workflow pour la configuration du linker Rust. L'exécution sur un appareil reste à vérifier.

## Matrice de preuves

| Cible | Preuve attendue |
| --- | --- |
| Linux x86-64 | Compilation C++26, liaison Rust et exécution |
| Windows x86-64 | Compilation C++26, liaison Rust et exécution |
| macOS | Compilation C++26, liaison Rust et exécution |
| Android ARM64 | Compilation et liaison, puis exécution sur appareil séparément |

Premier contrôle local : GCC 14.2.0 compile la bibliothèque C++ en mode C++26 (202400). Un appel de l'ABI C depuis Python via ctypes valide les cinq valeurs, et la macro SIMD n'est pas disponible dans cette configuration. CMake, Ninja, Rust et le NDK sont absents de l'environnement local ; aucune liaison Rust ni exécution sur les autres plateformes n'y a été validée. La première CI Linux (exécution 52033869139) confirme la compilation GCC 14.2.0, l'édition de liens Rust 1.101.0 et le test CTest, sans échec. La première tentative Android a échoué avant compilation (sdkmanager absent du runner). La récupération directe du NDK officiel remplace cette étape. La première tentative Windows a révélé que Clang 19.1.5 annonce 202004 dans _MSVC_LANG même avec -std=c++26. Le contrôle utilise désormais __cplusplus pour Clang et GCC, et _MSVC_LANG uniquement pour MSVC. La CI 52034078960 valide ensuite Linux (GCC 14.2.0) et Windows (Clang 19.1.5) avec liaison Rust et CTest. Android ARM64 (NDK r30, Clang 21.0.0) compile et lie les deux binaires ELF AArch64. La CI 52034348342 confirme également le test natif sur macOS ARM64 (Clang 18.1.8), ainsi que les trois autres jobs après le déplacement des sources. L'exécution sur appareil Android reste à vérifier. Après le renommage Cargo et l'ajout du contrôle de version des compilateurs, la [CI 52035499732](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52035499732) confirme les quatre jobs : deux tests CTest réussis sur chacun des trois hôtes natifs (preuve ABI C/Rust et CGB), compilation et liaison de la preuve ABI sur Android ARM64 et compilation de la bibliothèque statique CGB. Sur Android le compilateur identifié est Clang 21.0.0. L'exécution sur appareil reste non vérifiée.

## Disponibilité observée

| Cible | Compilateur | Mode C++ | SIMD standard | ABI C |
| --- | --- | --- | --- | --- |
| Linux | GCC 14.2.0 | 202400 | Macro absente | Exécution réussie |
| Windows | Clang 19.1.5 | 202400 | Macro absente | Exécution réussie |
| macOS ARM64 | Clang 18.1.8 | 202400 | Macro absente | Exécution réussie |
| Android ARM64 | Clang 21.0.0, NDK r30 | Contrôle de compilation réussi | Non mesuré | Liaison réussie, exécution non vérifiée |

La réflexion et les contrats ne sont pas requis par le CGB initial. Leur support n'est pas revendiqué. La SIMD standard n'est pas utilisée avant preuve de disponibilité. Le contrôle de version est limité à la CI pour ne pas imposer un patch de compilateur aux développeurs.
