<!-- translated from ENROLL.md @ 23f3a30e -->
# Inscrire un mod : son état après chaque mise à jour du jeu

> Cette page a été traduite automatiquement. La [version anglaise](../ENROLL.md) fait foi ; signalez une erreur dans #porting-help sur le Discord de CDAL.

Inscrire un mod indique à CDAL de quels ID chaque fonction de votre mod a besoin. Après chaque mise à jour du jeu, CDAL détermine alors si votre mod continue de fonctionner, perd des fonctions ou casse, et l’affiche dans #mod-status sur le serveur Discord de CDAL, sur [CDAL & BSX Hub](https://cdal-dev.github.io/status/) et dans [mods.md](../../reference/mods.md). L’inscription ne change pas le fonctionnement de votre mod, et après une mise à jour du jeu un mod sur CDAL n’a besoin de rien de votre part ([ce qui se passe quand le jeu est mis à jour](GAME_UPDATES.md)).

## Inscrire votre mod

1. Ouvrez votre portage dans CDAL Studio et cliquez sur **Inscrire**. Studio lit chaque appel `require()` de votre source comme une fonction.
2. Vérifiez le nom du mod et votre nom tels que les joueurs les connaissent. Donnez à chaque fonction un nom que les joueurs connaissent (« Dégâts réduits de moitié », pas `InstallHalfDamage`), et cochez **Essentielle** pour une fonction sans laquelle le mod n’a aucun intérêt.
3. Cliquez sur **Copier le code d’inscription et ouvrir Discord**. Dans #mod-status, cliquez sur **Enroll my mod**, collez le code et envoyez. Pas besoin de compte GitHub, de Python ni d’ID utilisateur : le bot ajoute votre ID Discord si vous voulez un message quand l’état de votre mod change.

Le Staff le transmet, et vous êtes prévenu quand votre mod est ajouté. Le lien **utilisez le formulaire GitHub** de Studio est l’autre façon de faire.

**Sans Studio**, lancez ceci depuis le dossier du SDK et collez ce qu’il affiche dans le même formulaire Discord :

```
tools\cdal-studio.exe enroll <your mod's source> --name "My Mod" --author myname --code
```

Inscrivez-le à nouveau quand une fonction se met à utiliser d’autres ID. Chaque champ du fichier, la commande Python, les scripts BSX Lua et la mention Discord facultative sont dans [la référence de l’inscription](../../reference/ENROLLMENT.md) (en anglais).

## Ce que signifie l’état

| | État | Signifie |
|---|---|---|
| ✅ | continue de fonctionner | Chaque fonction est active. |
| ⚠️ | en partie | Certaines fonctions sont désactivées. Le reste du mod fonctionne. |
| ❌ | cassé | Une fonction **essentielle** est désactivée, ou plus de la moitié des fonctions le sont. |
| ⏳ | en attente de vérification BSX | Plugin BSX ou script BSX Lua dont les ID CDAL ont été résolus, en attente d’une validation `bsx_checked` en jeu pour ce build. |
| ❔ | pas de résultat | CDAL n’a pas encore de données pour ce build du jeu. |

L’état ne compte que les ID CDAL, d’après la propre vérification du jeu par CDAL. Les adresses de votre [pack d’adresses](../PACKS.md), les fichiers de données du jeu modifiés et les dispositions de structures sont à vérifier par vous après une mise à jour du jeu.
