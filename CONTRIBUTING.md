# Contribuer à CorvusCore

Merci de contribuer à CorvusCore. Les corrections matérielles, tests reproductibles, améliorations de documentation et optimisations mesurées sont les bienvenus.

## Avant de commencer

- Lire les [règles d'ingénierie](AGENTS.md), la [feuille de route](ROADMAP.md) et les documents techniques du composant concerné.
- Consulter les [issues ouvertes](https://github.com/CorvusSoftware/CorvusCore/issues). Discuter au préalable des changements d'architecture, de format d'état, d'ABI publique ou de périmètre.
- Respecter le [code de conduite](CODE_OF_CONDUCT.md). Signaler les vulnérabilités via la [politique de sécurité](SECURITY.md), jamais avec des détails sensibles dans une issue publique.

## Environnement et workflow

1. Créer un fork et le cloner ; partir de main à jour puis créer une branche dédiée, par exemple `fix/cgb-timer`, `test/cgb-dma` ou `docs/sdk-integration`.
2. Consulter le [guide de toolchain](docs/development/toolchain.md) et utiliser les versions indiquées dans les manifests et les workflows.
3. Limiter le changement à un objectif vérifiable. Respecter les responsabilités des dossiers et les frontières C++26, Rust, ABI C et Python.
4. Ajouter les tests adaptés, documenter les preuves et les limites, puis ouvrir une pull request vers main avec le modèle proposé.

Depuis la racine, sur un hôte natif équipé d'un compilateur C++26 compatible, de Rust, CMake, Ninja et Python :

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure --verbose --no-tests=error
python tools/check_text.py
```

Sous Windows, partir d'un environnement développeur MSVC compatible. Pour Android ARM64, suivre la matrice et les instructions de compilation du [guide](docs/development/toolchain.md) : compiler et lier ne démontre pas une exécution réelle sur appareil.

## Précision, provenance et tests

- Préserver un seul modèle matériel de référence. Isoler les optimisations de la sémantique des instructions, des cycles et des périphériques.
- Justifier une correction à l'aide de spécifications matérielles publiques et de mesures reproductibles. Distinguer une hypothèse d'une preuve matérielle.
- Pour chaque correction, fournir une régression synthétique ciblée. Tester l'état, les registres, les cycles, les IRQ, la mémoire et les sorties audio/vidéo selon le périmètre.
- Pour une optimisation, comparer les sorties et les timings avant de mesurer le gain. Fournir la baseline, la plateforme, la chaîne de compilation, la configuration et la charge.
- Pour les états instantanés, la persistance ou l'ABI C, couvrir les entrées invalides, les limites, l'atomicité et les durées de vie. Ne pas modifier un contrat public ni casser un format persistant sans décision explicite.
- Ne pas copier le code, les tables ou les données d'un autre émulateur. La reprise sélective de code original de RavenCore est soumise aux conditions de provenance et de licence définies dans AGENTS.md.
- Ne jamais versionner ni joindre de ROM commerciale, BIOS, firmware propriétaire, clé ou donnée personnelle. Utiliser des programmes synthétiques originaux et citer, sans les redistribuer, les suites externes autorisées si elles sont utiles à la reproduction.

## Conventions

- Identifiants en anglais ; documentation et commentaires explicatifs en français clair lorsque le contexte s'y prête.
- Commits courts et descriptifs : `fix: preserve timer reload timing`, `test: cover DMA boundary`, `docs: document SDK ownership`.
- Aucun tiret long Unicode U+2013 ou U+2014 dans les textes produits pour CorvusCore. Ne pas altérer les fichiers tiers authentiques pour cette règle.
- Ne pas ajouter de dépendance, abstraction, dossier, fichier généré ou plateforme sans besoin démontré.
- Le README racine est gelé. Documenter les changements réels dans docs/, ROADMAP.md et les manifests concernés, uniquement dans le périmètre demandé.

## Revue et validation

Exécuter les vérifications pertinentes, d'abord ciblées puis plus larges selon le risque. Les [workflows GitHub](https://github.com/CorvusSoftware/CorvusCore/actions) et le guide de toolchain décrivent les contrôles réellement disponibles.

Indiquer les tests non exécutés et leur raison. Une CI verte ne garantit ni la compatibilité matérielle complète ni l'absence de vulnérabilité. Ne jamais affaiblir une assertion ou retirer un test pour obtenir du vert.

Les mainteneurs peuvent demander de simplifier ou de scinder une proposition, ou la refuser si elle sort du périmètre.

## Licence

En proposant une contribution, vous confirmez disposer des droits nécessaires pour la soumettre sous la [GNU Affero General Public License version 3](LICENSE). Conserver toutes les attributions et licences tierces applicables.
