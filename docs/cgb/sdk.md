# SDK C CGB (ABI v1)

Ces notes conservent les preuves et limites relevées au moment des différentes tranches. Pour l'état actuel de la validation, consulter la [roadmap](../../ROADMAP.md).

[Sommaire CGB](README.md)

Le SDK minimal dans `sdk/` adapte la machine CGB existante sans dupliquer sa logique matérielle. La cible CMake `corvus_cgb_sdk` est une bibliothèque statique. Le seul en-tête public est `corvuscore/cgb.h` ; il ne dépend d'aucun type C++ interne. L'ABI C emploie des types de largeur explicite, un handle opaque, des constantes numériques et des opérations groupées. L'intégrateur hors CMake doit lier le SDK, le cœur `corvus_cgb` et le runtime C++. Aucune bibliothèque partagée, liaison Rust de production ou distribution n'est ajoutée à cette étape.

## Renommage du projet

Le SDK expose désormais les symboles C `corvus_cgb_*`, les constantes `CORVUS_CGB_*` et l'en-tête `corvuscore/cgb.h`. L'identité des symboles et des cibles CMake change : les anciens consommateurs doivent mettre à jour leurs références et être recompilés. L'ABI v1 de CorvusCore conserve les signatures, les valeurs numériques et les contrats de durée de vie ; les formats d'état et de batterie sont inchangés.

## Intégration

Pour un exécutable C ou C++ dans le build CMake du projet :

```cmake
target_link_libraries(mon_executable PRIVATE corvus_cgb_sdk)
```

Le test `tests/sdk/cgb_sdk_test.c` est un consommateur C17 réel, compilé séparément puis lié à la bibliothèque C++26.

## Contrats

- `corvus_cgb_abi_version` expose la version de l'interface, distincte des versions de sauvegarde.
- `corvus_cgb_create` charge une ROM CGB native validée au profil post-boot. Elle est copiée et le handle possède la machine ; le pointeur du client peut ensuite être libéré. Un échec rend un handle nul. `corvus_cgb_destroy` est la seule libération du handle, et accepte NULL.
- `corvus_cgb_run_frame` avance jusqu'à la prochaine entrée VBlank, avec un budget obligatoire de 1 à 1000000 appels de step. Le compteur de sortie indique les appels terminés (attentes comprises). Une limite épuisée ou un STOP sans avance ne simule pas de trame : la machine conserve le temps réellement avancé. Il est possible de poursuivre avec un autre budget ou d'injecter une entrée. LCD éteint, aucune fausse trame n'est annoncée.
- `corvus_cgb_set_buttons` applique les huit bits d'entrée JOYP, selon les constantes du header.
- `corvus_cgb_copy_video` copie exactement 23040 pixels RGB555 (R bits 0 à 4, G 5 à 9, B 10 à 14), dans l'ordre des lignes. En dehors de la fin de trame, le buffer peut refléter un dessin en cours.
- `corvus_cgb_read_audio` retire au plus la capacité demandée de trames stéréo L/R entrelacées PCM16 à 48000 Hz, sans avancer le temps. La capacité est exprimée en paires L/R, pas en valeurs individuelles. La conversion entière adapte ±960 unités DAC filtrées à ±32767 et conserve une marge pour les transitoires. Une capacité nulle ne consomme rien. Le cœur possède une FIFO bornée ; la vider régulièrement, idéalement après chaque trame.
- `corvus_cgb_blob_size`, `corvus_cgb_read_blob` et `corvus_cgb_write_blob` couvrent l'état complet, la RAM batterie et le RTC batterie. Les tailles exactes sont en octets ; zéro signifie bloc absent ou type invalide. Les codecs existants, dont l'enveloppe machine v2, sont réutilisés sans copie de ROM ni modification de leurs formats. Les états exigent la même ROM et le même profil. Un import invalide est refusé atomiquement.

Les appels se font séquentiellement, avec des handles vivants et des tampons valides, correctement alignés, suffisamment grands et sans chevauchement. Deux handles possèdent des machines distinctes ; le SDK n'ajoute pas de thread hôte. Aucun pointeur vers l'état interne n'est exposé.

## Résultats et erreurs

| Résultat | Signification |
| --- | --- |
| OK | Opération effectuée, ou VBlank atteint |
| INVALID_ARGUMENT | Pointeur nul interdit, taille incorrecte, budget ou type invalide |
| INVALID_DATA | ROM ou bloc rejeté par le codec |
| NO_MEMORY | Allocation de la machine ou de la ROM impossible |
| FAULT | Exception confinée à la frontière C ou handle en défaut |
| LIMIT_REACHED | Budget de step épuisé, sans nouvelle trame |
| STOPPED | CPU en STOP sans avance du temps |

Une exception pendant step peut avoir avancé une partie de l'instruction. Le handle est alors marqué en défaut, les opérations ordinaires sont refusées et aucune sauvegarde potentiellement incohérente n'est exportée. La taille du bloc d'état reste interrogeable pour permettre la restauration atomique d'un état complet valide, qui réactive le handle ; sinon il doit être détruit. Aucun C++ throw ne franchit l'ABI.

Ce SDK ne constitue pas un frontend Libretro, un moteur JIT ou un nouveau runtime. Il ne valide pas à lui seul la compatibilité matérielle du CGB ni le mode DMG.

## Premier SDK C minimal

Le [SDK C CGB](#contrats) expose une ABI C version 1 depuis `sdk/`, avec la cible statique `corvus_cgb_sdk`. Il possède un handle opaque sur Machine, charge la ROM validée, avance jusqu'à VBlank avec budget borné, copie le framebuffer RGB555, adapte les échantillons stéréo à PCM16, transmet JOYP et réutilise les codecs d'état et de batterie. Les exceptions sont confinées à la frontière ; un step en défaut impose une restauration complète valide ou la destruction. La machine et les formats d'état matériels restent inchangés.

Le nouveau test C17 est lié aux bibliothèques statiques compilées en C++26 ; il couvre le chargement, la propriété de la ROM, les handles indépendants, les trames, RGB555, PCM16 groupé, les entrées, les tailles, les budgets, STOP, LCD éteint, les erreurs, les blocs RAM/RTC et le rejeu de l'état. Les dix symboles C publics sont non manglés. Le SDK ne crée aucun runtime, aucun thread hôte, aucun code Libretro ni dépendance externe.

Preuves locales : GCC/G++ 14.2.0, C17/C++26 strict (-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, O2), archives statiques et liaison avec le runtime C++, puis ASan/UBSan (detect_leaks=0). Le test SDK final passe dans les deux configurations ; il passe également en O0 avec une pile de 1 Mio. Les 50 vérifications synthétiques de la tranche série (49 C++ et CLI Python) ont été réexécutées sur le cœur inchangé dans les deux configurations : 51 vérifications au total avec le SDK. Revue indépendante sans blocage. CMake indisponible localement, compilation et liaison directes ; CI plateforme à confirmer. Aucune ROM publique externe ni machine physique testée.

Prochaine tranche : validation ROM publique compatible CGB lorsqu'accessible et correction des divergences ; préparer la compatibilité DMG sans remplacer le cœur CGB.
