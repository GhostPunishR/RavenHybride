# AGENTS.md - CorvusCore

Ces règles s'appliquent à l'ensemble du dépôt et à tous les agents et contributeurs. Lire aussi [ROADMAP.md](ROADMAP.md) avant de commencer une phase. Les phases sont des objectifs, pas des fonctionnalités déjà implémentées.

## 1. Identité du projet

- CorvusCore est un nouveau moteur d'émulation hybride, multilangage, déterministe et multiplateforme.
- Le code original de CorvusCore est placé sous GNU Affero General Public License version 3 (AGPL v3). Le texte intégral est dans [LICENSE](LICENSE). Conserver les licences et mentions d'attribution des composants tiers autorisés.
- Concevoir CorvusCore sur une base neuve : dépôt indépendant, nouveau runtime et nouvelle architecture hybride. Il ne s'agit pas d'un fork ni d'un simple renommage de RavenCore.
- Réutiliser, adapter ou réécrire sélectivement le code original de RavenCore lorsque cela fait gagner du temps et préserve la qualité. Ne pas réinventer une opération matérielle déjà vérifiée sans raison.
- Avant chaque reprise, vérifier que le composant répond à un besoin de la phase active, que ses contrats sont compatibles avec la nouvelle architecture et que les droits, la licence et les attributions permettent sa réutilisation. La licence du projet est AGPL v3. Vérifier la provenance et les conditions propres à chaque composant avant de l'importer.
- Revoir le code repris : conserver les parties utiles, simplifier les dépendances, adapter les interfaces et les timings au nouveau moteur. Une fonction indépendante peut rester identique si elle est adaptée et validée. Ne pas recopier des cœurs complets ou l'ancienne architecture en bloc.
- Documenter sobrement la provenance d'une reprise (chemin et commit de RavenCore), son adaptation et les tests associés dans le commit ou la documentation pertinente. Conserver les mentions de licence requises. Une logique validée dans RavenCore doit être testée à nouveau dans CorvusCore.
- Ne pas copier, porter, traduire ou adapter le code, les tables ou les données d'un autre émulateur. Cette autorisation de réutilisation concerne uniquement le code original de RavenCore pour lequel les droits nécessaires sont établis.
- RavenCore reste un projet indépendant. Ne pas le modifier depuis une tâche CorvusCore.
- Fonder les implémentations sur des spécifications matérielles publiques et des mesures reproductibles. Documenter les sources, les hypothèses et les limites.
- Ne pas inclure de ROM commerciale, BIOS, firmware propriétaire, clé, secret ou donnée confidentielle. Créer les programmes synthétiques nécessaires aux tests et ne jamais incorporer le code ou les données d'une suite de tests externe.

## 2. Langages et frontières

- C++26 est la cible principale des cœurs matériels, du runtime, des chemins CPU et du rendu logiciel.
- Vérifier le support réel de chaque fonctionnalité C++26 sur les compilateurs et bibliothèques standard ciblés. Ne pas prétendre qu'une construction est compatible sans l'avoir vérifiée. Isoler les alternatives nécessaires dans les seules zones concernées.
- Rust intervient aux frontières où la sûreté mémoire apporte un bénéfice concret : validation des entrées, persistance, chargement de fichiers et transport réseau. Ne pas dupliquer une implémentation C++ juste pour introduire Rust.
- Vulkan Compute et les shaders GLSL ou Slang sont des backends graphiques facultatifs. Choisir un seul langage de shaders lors de la validation de la toolchain.
- Python sert aux outils, à l'analyse et aux tests, pas à la boucle d'émulation.
- L'assembleur et le code natif généré sont réservés au JIT et aux optimisations mesurées.
- L'interface entre langages repose sur une ABI C versionnable : types de taille explicite, handles opaques, durée de vie et responsabilité de libération documentées. Aucune exception C++ ni panique Rust ne traverse cette frontière.
- Éviter les appels FFI par instruction ou par pixel. Préférer des opérations groupées. Ne pas ajouter un langage ou une dépendance sans bénéfice démontré.

## 3. Architecture hybride et précision

- Un seul modèle matériel fait autorité pour chaque console : registres, bus, horloges, interruptions, DMA et périphériques.
- L'interpréteur de référence sert de base aux nouveaux modes d'exécution. Ajouter le cache de blocs et le JIT progressivement, après validation du modèle de référence.
- Le cache de blocs ne contourne jamais les effets de lecture d'instructions, les attentes du bus, les exceptions ou le code automodifiant. Invalider les blocs lors des changements pertinents.
- Le JIT s'arrête aux échéances matérielles requises. Séparer la sémantique de l'instruction, les opérations intermédiaires et l'émission ARM64 ou x86-64 lorsque cette séparation devient utile.
- Le JIT est facultatif. Prévoir un retour à l'interpréteur si la plateforme ou ses permissions ne permettent pas son utilisation. Respecter les protections de mémoire exécutable, notamment W^X lorsque applicable.
- Le rendu logiciel est la référence. Vérifier les backends SIMD, multithread et Vulkan contre cette référence. Préserver les dépendances mémoire, l'ordre matériel, la précision des calculs et les points de synchronisation nécessaires.
- Le temps émulé ne dépend pas directement de l'horloge de l'hôte. Injecter explicitement les sources de temps et autres entrées non déterministes.
- Ne pas mettre chaque CPU émulé sur un fil hôte par défaut, ni supposer qu'un ordonnanceur unique convient à toutes les consoles.
- Les états instantanés représentent l'état matériel, jamais les pointeurs hôtes, les caches dérivés ou le code JIT. Les caches non persistés se reconstruisent à la restauration.
- Ne pas inventer un comportement matériel manquant ou annoncer une compatibilité non vérifiée.

## 4. Organisation du dépôt

Chaque dossier possède une responsabilité unique, un nom fonctionnel et un contenu réellement utilisé. Cette carte décrit les rôles cibles, pas des dossiers à créer par anticipation.

| Dossier | Responsabilité exclusive |
| --- | --- |
| runtime/ | Horloges, ordonnanceurs, contrats mémoire et mécanismes de machine réellement communs |
| cores/cgb/, cores/gba/, cores/nds/, cores/n64/ | Modèle matériel, état et comportement propres à chaque console |
| jit/ | Représentation intermédiaire, cache de blocs et émission de code natif |
| graphics/ | Backends graphiques partagés, rendu logiciel, Vulkan et shaders |
| rust/ | Composants Rust de production aux frontières justifiées, organisés par responsabilité |
| sdk/ | Contrats d'intégration publics C et C++, gestion des handles et adaptation |
| libretro/ | Adaptateurs Libretro uniquement, sans logique matérielle |
| tests/ | Tests, programmes synthétiques et preuves de toolchain ; sous-dossiers par composant testé |
| benchmarks/ | Scénarios reproductibles et mesures de performance, sans code de production |
| tools/ | Utilitaires exécutables de développement, validation et automatisation locale |
| docs/ | Documentation technique, preuves, décisions et sources publiques |
| .github/ | Workflows CI et configuration GitHub |

- Le CMakeLists.txt racine définit les options et conventions communes, puis coordonne les sous-modules. Chaque module possède sa configuration de build locale lorsqu'elle est nécessaire.
- Dans les cœurs, employer les mêmes noms pour les mêmes responsabilités matérielles : cpu/, memory/, ppu/, apu/, dma/, timers/, interrupts/, cartridge/, input/ et machine/. Ne créer que les dossiers effectivement utilisés.
- Ne pas placer le code de production dans tests/, tools/ ou benchmarks/, ni les prototypes de test dans les moteurs. Les fichiers de documentation ne contiennent pas de code généré inutile.
- Isoler les interfaces publiques des détails internes. Les cœurs peuvent dépendre du runtime et des backends à travers leurs contrats ; le runtime ne dépend pas des cœurs ni des frontends. Les adaptateurs publics ne contiennent pas de logique d'émulation.
- Éviter les dossiers fourre-tout (misc, utils, helpers, common) sans responsabilité définie. Ne pas dupliquer une responsabilité entre dossiers ou entre langages.
- Aucun fichier ou dossier vide de réservation, aucun artefact de compilation versionné, aucun cache ou fichier temporaire au milieu des sources.
- Avant d'ajouter un dossier racine ou de déplacer un composant, justifier sa responsabilité et vérifier les références de build, tests et documentation.

## 5. Simplicité et génération de code

- Minimum de code nécessaire pour satisfaire le besoin actuel. Privilégier une solution directe, lisible, testable et mesurable.
- Pas de génération de code inutile, de scaffolding massif, de fichiers vides, de stubs décoratifs, de fonctions jamais utilisées, de couches abstraites anticipées ou de duplication.
- Ne pas générer une console entière, un catalogue de registres ou une architecture complète en avance sur la phase active.
- Organiser les dossiers par responsabilité fonctionnelle, jamais par numéro ou nom de phase. Les preuves de toolchain résident dans tests/toolchain/. Les cœurs, le runtime et les autres composants suivent l'architecture du projet uniquement lorsqu'ils sont nécessaires.
- Mutualiser uniquement une responsabilité réellement commune, démontrée par les usages et les contraintes de timing.
- La génération de code n'est permise que si elle résout un besoin concret : tables de décodage dérivées d'une spécification, compilation JIT, shaders ou données de test reproductibles. Justifier le besoin, identifier la source de vérité et vérifier la reproductibilité.
- Préférer un calcul à la compilation ou une petite fonction à un grand fichier généré. Ne pas versionner les sorties de build, les binaires JIT ou les shaders compilés sans raison explicitement approuvée.
- Ne pas modifier à la main un fichier généré. Modifier sa source de vérité.
- Refactorisation obligatoire lorsque le code devient trop long, complexe, répétitif ou difficile à tester. Traiter les responsabilités distinctes et simplifier avant d'ajouter de nouvelles fonctionnalités, sans créer de micro-fichiers ni d'abstractions inutiles.
- Seuils de révision : 800 lignes par fichier source, 1000 lignes par fichier de tests ou 80 lignes par fonction. À partir de ces seuils, refactoriser avant d'allonger le code. Une exception justifiée est possible uniquement si le découpage nuit à la cohérence ou à la précision ; documenter cette décision.
- La refactorisation préserve les interfaces utiles, le comportement, les cycles matériels et le déterminisme. Exécuter les tests avant et après, et séparer les commits de refactorisation des nouvelles fonctionnalités lorsque le périmètre le permet.
- Séparer les refactors des changements de comportement. Ne pas réécrire des zones hors périmètre.

## 6. Conventions de style

- Identifiants en anglais, documentation et commentaires explicatifs en français clair lorsque le contexte s'y prête.
- Nom du package Cargo principal : CorvusCore. Nom d'exécutable Rust : corvuscore. Ne pas ajouter de numéro ou de nom de phase aux packages Cargo ; un package distinct n'est créé que pour une responsabilité réelle.
- Commenter les raisons matérielles, les invariants et les décisions non évidentes, pas les instructions triviales.
- Tirets longs interdits : ne jamais introduire les caractères Unicode U+2013 (demi-cadratin) et U+2014 (cadratin). Utiliser exclusivement le trait d'union ASCII U+002D, ou reformuler.
- Cette interdiction s'applique aux sources, commentaires, messages, documentation, noms de branches et messages de commit produits pour CorvusCore. Ne pas altérer un fichier tiers authentique pour lui imposer ce style.
- Vérifier les textes modifiés avant livraison. Ne pas introduire de remplissage, de texte redondant ni de commentaires générés sans utilité.

## 7. Tests, performance et sécurité

- Toute correction matérielle doit avoir un test de régression. Pour une nouvelle instruction ou un périphérique, couvrir les cas normaux et les limites observables.
- Utiliser des tests unitaires, des programmes synthétiques reproductibles, puis des tests d'intégration. Utiliser les suites publiques externes seulement dans le respect de leur licence et sans versionner leurs ROM.
- Comparer les modes d'exécution sur les mêmes entrées et points de contrôle : registres, mémoire, cycles, exceptions, état instantané, audio et vidéo selon le périmètre. Une différence voulue doit être documentée et validée contre le matériel.
- Tester les entrées invalides, tailles, débordements, restauration d'état et écritures concurrentes aux frontières concernées. Utiliser les sanitizers compatibles et justifier chaque bloc Rust unsafe.
- Ne pas activer globalement des optimisations qui changent la sémantique des calculs, notamment fast-math.
- Mesurer avant et après toute optimisation avec un scénario reproductible : plateforme, compilateur, configuration, charge et métriques. Ne pas promettre un gain non mesuré.
- Conserver les métriques utiles : temps par trame, latence, mémoire, taille du code et coût de compilation JIT selon le composant. Comparer les sorties et la précision avant de comparer la vitesse.
- Ne pas désactiver ou affaiblir un test uniquement pour obtenir un résultat vert. Expliquer les tests non exécutés.

## 8. Workflow de contribution

1. Lire les règles, la phase en cours et les fichiers directement concernés.
2. Définir un objectif vérifiable et choisir le plus petit incrément utilisable.
3. Vérifier la toolchain, les commandes disponibles et les contrats existants. Ne pas en inventer.
4. Implémenter uniquement ce qui est requis, avec les tests utiles.
5. Exécuter d'abord les vérifications ciblées, puis le build et les tests pertinents.
6. Examiner le diff : absence de code inutile, de tirets longs, de régressions et de fichiers hors périmètre.
7. Documenter les décisions, mesures effectives, limites et tests non exécutés avant de considérer la tâche terminée.

- Ne pas commencer une phase suivante uniquement parce que la précédente est écrite. Vérifier sa condition de sortie.
- Ne pas ajouter de dépendance majeure, changer la licence, casser une interface publique ou modifier un format persistant sans décision explicite et documentée.
- Respecter les modifications existantes. Ne pas effectuer de nettoyage destructif, de réécriture d'historique ou de publication non demandée.
- La CI, les outils de build, les scripts et les fichiers de configuration seront établis pendant la phase 0. Ne pas prétendre qu'ils existent tant qu'ils ne sont pas créés et testés.

## 9. README gelé

- README.md à la racine est gelé. Ne jamais le modifier, le régénérer, le reformater ni le supprimer dans le cadre d'une tâche de développement, de maintenance, de documentation ou de mise à jour des dépendances.
- Préserver intégralement sa présentation, le logo CorvusSoftware, les badges, leurs versions, couleurs, liens et ordre. Aucune synchronisation automatique des badges ou du README.
- Documenter les évolutions techniques, la compatibilité, les commandes, les versions et l'avancement dans docs/, ROADMAP.md et les manifests appropriés.
- Seule une demande explicite du propriétaire visant précisément README.md autorise une modification, limitée au périmètre demandé. Une demande générale de documentation ou de développement ne constitue pas cette autorisation.
- Avant chaque commit, vérifier que le diff ne contient aucune modification non autorisée du README. Préserver toute modification déjà effectuée par l'utilisateur.
