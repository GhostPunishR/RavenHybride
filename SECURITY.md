# Politique de sécurité

CorvusCore est un moteur d'émulation en développement. Aucune version de production ni durée de support n'est annoncée ici. Consulter la [feuille de route](ROADMAP.md) pour connaître le périmètre actuel.

## Signaler une vulnérabilité

Ne jamais publier une vulnérabilité non corrigée, un exploit, un secret ou des données sensibles dans une issue ou une pull request publique.

Utiliser le [signalement privé GitHub](https://github.com/CorvusSoftware/CorvusCore/security/advisories/new) si cette fonction est disponible. Sinon, demander un canal confidentiel à un mainteneur de [CorvusSoftware](https://github.com/CorvusSoftware), sans divulguer publiquement les détails sensibles.

Inclure dans le rapport privé :

- le commit concerné, la plateforme, la toolchain et le composant ;
- les préconditions, le comportement observé et l'impact potentiel ;
- une reproduction minimale sur un environnement autorisé, avec des données synthétiques ;
- les preuves expurgées et, si possible, une proposition de correction.

Les mainteneurs évaluent les rapports selon leur impact et coordonnent une divulgation responsable. Aucun délai de réponse ni programme de récompense n'est garanti.

## Périmètres sensibles

La gestion des entrées non fiables, l'intégrité de la mémoire, les états instantanés, les tailles et débordements, les frontières ABI/FFI et, lorsqu'ils seront intégrés, le JIT et les backends graphiques, nécessitent une attention particulière.

Ne tester que des systèmes dont vous disposez de l'autorisation explicite. Ne pas joindre de ROM commerciale, BIOS, firmware propriétaire, clé ou données privées. Les contrôles CI complètent la revue de sécurité ; ils ne constituent pas une certification.
