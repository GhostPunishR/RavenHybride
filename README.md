<div align="center">

<a href="https://github.com/CorvusSoftware">
  <img src="https://github.com/CorvusSoftware.png" alt="Logo de CorvusSoftware" width="112" height="112">
</a>

# CorvusCore

**Moteurs d'émulation hybrides, open source et multiplateformes.**

*Précision matérielle · Déterminisme · Performance · Portabilité*

![C++](https://img.shields.io/badge/C%2B%2B-26-F34B7D?style=plastic&logo=cplusplus&logoColor=white)
![Rust](https://img.shields.io/badge/Rust-1.101.0-DEA584?style=plastic&logo=rust&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-4.2.3-DA3434?style=plastic&logo=cmake&logoColor=white)
![Python](https://img.shields.io/badge/Python-3.12-3572A5?style=plastic&logo=python&logoColor=white)
[![License AGPL v3](https://img.shields.io/badge/License-AGPL--3.0-663399?style=plastic&logo=gnu&logoColor=white)](LICENSE)

[Vision](#pourquoi-corvuscore-) · [Architecture](#architecture) · [Documentation](#documentation) · [Roadmap](ROADMAP.md) · [Contribuer](#communauté-et-contributions)

</div>

---

## Pourquoi CorvusCore ?

**CorvusCore** est développé par [CorvusSoftware](https://github.com/CorvusSoftware) pour construire des cœurs d'émulation originaux, précis et réutilisables, indépendants d'une application ou d'une interface utilisateur particulière.

Le projet privilégie un modèle matériel déterministe, une architecture hybride progressive et des optimisations mesurées. Chaque cœur possède ses propres responsabilités matérielles ; les composants communs sont mutualisés uniquement lorsque leur compatibilité est démontrée.

## Quatre axes de développement

| Axe | Objectif |
| --- | --- |
| **Précision** | Reproduire les comportements matériels, les cycles et les interactions entre périphériques. |
| **Déterminisme** | Obtenir des résultats reproductibles à partir des mêmes entrées et états. |
| **Performance** | Accélérer les chemins d'exécution et de rendu sans compromettre la référence matérielle. |
| **Portabilité** | Faciliter l'intégration sur différentes plateformes grâce à des interfaces natives stables. |

## Cœurs d'émulation

| Système | Périmètre prévu |
| --- | --- |
| Game Boy (DMG) | Compatibilité via le cœur Game Boy Color |
| Game Boy Color (CGB) | Premier cœur matériel de référence |
| Game Boy Advance (GBA) | Cœur matériel dédié |
| Nintendo DS (NDS) | Extension prévue dans la roadmap |
| Nintendo 64 (N64) | Extension prévue dans la roadmap |

Cette liste décrit le périmètre de développement, pas une liste de consoles intégralement prises en charge. Consulter la [feuille de route](ROADMAP.md) pour les fonctionnalités réellement implémentées, testées et les limites actuelles.

## Architecture

| Composant | Technologie | Responsabilité |
| --- | --- | --- |
| Cœurs matériels | C++26 | CPU, bus, horloges, périphériques et interprétation de référence |
| Frontières sûres | Rust | Validation des entrées, persistance et intégrations justifiées |
| Exécution hybride | Interpréteur · JIT · ARM64 / x86-64 | Exécution de référence et recompilation facultative, après validation |
| Rendu hybride | C++ · SIMD · Vulkan Compute | Rendu logiciel de référence et accélération graphique facultative |
| SDK | ABI C · C++ | Contrats d'intégration et accès aux cœurs depuis des applications externes |
| Outillage | Python · CMake · Ninja | Compilation, tests, validation et mesures reproductibles |

L'interpréteur et le rendu logiciel restent les références. Les modes optimisés ne sont ajoutés qu'après validation de leur parité. L'ABI C versionnable sépare les applications hôtes des détails internes des cœurs. Cette architecture décrit la cible ; la [roadmap](ROADMAP.md) précise les composants disponibles.

## Démarrage

Consulter le [guide de toolchain](docs/development/toolchain.md) pour les prérequis, les commandes de compilation, les tests et la matrice des plateformes vérifiées.

> [!IMPORTANT]
> CorvusCore est en développement. La compatibilité avec les jeux commerciaux, la précision matérielle complète et l'exécution sur chaque plateforme ne sont pas garanties. Aucun jeu, BIOS ni firmware propriétaire n'est distribué avec le projet.

## Documentation

| Sujet | Ressource |
| --- | --- |
| Architecture et conventions | [Règles d'ingénierie](AGENTS.md) |
| Développement et tests | [Toolchain et preuves](docs/development/toolchain.md) |
| Cœur Game Boy Color | [Documentation CGB](docs/cgb/README.md) |
| Intégration native | [SDK](sdk/) |
| Évolution du projet | [Roadmap](ROADMAP.md) |

La documentation versionnée et la feuille de route font foi pour l'état réel du développement. Ce README reste une présentation stable et gelée du projet.

## Communauté et contributions

Les contributions sont les bienvenues via les [issues](https://github.com/CorvusSoftware/CorvusCore/issues) et les [pull requests](https://github.com/CorvusSoftware/CorvusCore/pulls).

Avant de contribuer, consulter les [règles d'ingénierie](AGENTS.md) et la [roadmap](ROADMAP.md). Les contributions doivent respecter le périmètre actif, la précision matérielle, les tests reproductibles et les règles de provenance et de licence.

## Licence

CorvusCore est distribué sous la **GNU Affero General Public License version 3** ([AGPL v3](LICENSE)).

Les composants tiers restent soumis à leurs propres licences et mentions d'attribution.

---

<div align="center">
  <sub>Développé en open source par <a href="https://github.com/CorvusSoftware">CorvusSoftware</a> · Précision · Fiabilité · Transparence</sub>
</div>
