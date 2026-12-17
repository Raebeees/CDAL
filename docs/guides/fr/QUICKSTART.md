<!-- translated from QUICKSTART.md#players @ d2f43f82 -->
# Démarrage rapide : joueurs

> Cette page a été traduite automatiquement. La [version anglaise](../QUICKSTART.md#players) fait foi ; signalez une erreur dans #help sur le Discord de CDAL. Elle ne traduit que la partie des joueurs ; la partie des auteurs de plugins est [en anglais](../QUICKSTART.md#plugin-authors).

CDAL est une bibliothèque d’adresses partagée pour les mods de Crimson Desert. Chaque endroit de `CrimsonDesert.exe` dont les mods ont besoin a un numéro permanent, son **ID** ; un mod demande l’ID et reçoit l’adresse pour la version du jeu en cours.

## Avant de commencer

Il vous faut :

1. **Ultimate ASI Loader** dans le dossier `bin64` du jeu (son `winmm.dll`), le même chargeur que demandent la plupart des mods `.asi`. Un fichier `.asi` est un mod sous forme de DLL que ce chargeur lance avec le jeu.
2. **Un mod qui utilise CDAL.** Seul, CDAL ne fait rien.

## Installer CDAL

1. Téléchargez `CDAL-<version>.zip` depuis les [versions](https://github.com/cdal-dev/CDAL/releases) (ou depuis Nexus Mods).
2. Décompressez-le dans le dossier qui contient `CrimsonDesert.exe`. Sur Steam, c’est `steamapps/common/Crimson Desert/bin64`. Vous obtenez `cdal.dll` et un dossier `CDAL/` à côté de l’exécutable.
3. C’est tout. Les mods qui utilisent CDAL le trouvent seuls, et les autres mods ne sont pas touchés.

Installez CDAL à la main, une fois pour tous vos mods. N’installez jamais un second `cdal.dll` venant du zip d’un mod ; il en faut un seul par dossier du jeu.

Pour vérifier qu’il marche, lancez le jeu avec un mod qui hooke via CDAL (un **hook** redirige une fonction du jeu vers le code du mod). `bin64\CDAL\hooks.log` liste chaque hook placé via CDAL, le mod à qui il appartient, et tout autre hook trouvé à la même adresse.

Pour retirer CDAL et BSX, fermez le jeu, ouvrez `bin64`, tapez `powershell` dans la barre d’adresse, appuyez sur Entrée et lancez `& '.\CDAL\Update CDAL.cmd' -UninstallCdal`. Les mods qui en ont besoin ne se chargent alors plus. Le chargeur ASI, les autres mods et vos scripts et réglages BSX restent ; ajoutez `-DeleteUserFiles` pour supprimer aussi ces scripts et réglages. Pour retirer seulement BSX et garder CDAL, utilisez plutôt `-UninstallBsx`. [CDAL Studio](STUDIO.md#vue-joueur) fait les deux avec des boutons. Ne supprimez pas les dossiers à la main : d’autres mods peuvent y garder des fichiers.

## Après une mise à jour du jeu

En bref : vous lancez un outil, et les mods sur CDAL n’ont pas besoin de mise à jour. [Ce qui se passe quand le jeu est mis à jour](GAME_UPDATES.md) explique ce que font les joueurs et les auteurs de mods.

Les mods qui utilisent CDAL continuent de tourner, avec tout au plus quelques fonctions désactivées une par une jusqu’à la sortie des nouvelles adresses. Pour les obtenir :

1. Fermez le jeu.
2. Double-cliquez sur `Update CDAL.cmd` dans `bin64\CDAL`. Si Windows affiche « Windows a protégé votre ordinateur », cliquez sur **Informations complémentaires**, puis **Exécuter quand même**.
3. Il trouve le jeu, télécharge les données CDAL pour votre version du jeu (`CDAL-data-<build>.zip` depuis la page des [versions](https://github.com/cdal-dev/CDAL/releases)), les vérifie et les met dans `bin64\CDAL`. Il ne change rien d’autre.
4. Si une version plus récente de CDAL est sortie, il demande `Install CDAL v<version> now?`. Tapez `Y` et appuyez sur Entrée pour l’installer, ou appuyez seulement sur Entrée pour passer.

Relancez-le chaque fois que la page d’un mod demande des données CDAL plus récentes : le même zip est actualisé quand des mods reçoivent de nouveaux ID.

### Installer une version plus récente de CDAL

`Update CDAL.cmd` compare la version de votre `cdal.dll` avec la version la plus récente (sans `cdal.dll` du tout, il propose d’installer la plus récente). Quand la vôtre est la plus récente, il affiche `CDAL v<version> is installed, the newest release.` Si votre BSX ne vient pas de cette version, il propose de le mettre à jour. Quand vous répondez `Y` pour une version plus récente, il :

1. télécharge le `CDAL-<version>.zip` de cette version, et aussi `CDAL-BSX-<version>.zip` si vous avez BSX (`cdal.dll` et `BSX.asi` doivent venir de la même version), et vérifie les deux avec leur SHA-256 sur GitHub ;
2. copie vos anciens `cdal.dll`, `BSX.asi`, `BSX.Lua.dll` et `BSX.Overlay.dll` dans `bin64\CDAL\backup\<old version>`, pour que vous puissiez revenir en arrière en les recopiant ;
3. installe les nouveaux fichiers. Il garde votre `BSX\bsx.ini`, `BSX\plugins\BSX.Overlay.dll.ini`, et les données CDAL que cet outil a installées, qui sont au moins aussi récentes que celles de la version.

Vous n’avez besoin d’une version plus récente que quand la page d’un mod en demande une, par exemple « Requires CDAL 0.7 ». La sauter ne pose pas de problème. Les mises à jour automatiques n’installent jamais une version : elles affichent seulement une notification quand il y en a une.

Le `Update CDAL.cmd` fourni avec CDAL 0.7.0 ou plus ancien ne peut pas installer de version : il dit seulement qu’il y en a une. Pour passer de 0.7.0 à une version plus récente, installez cette version à la main une fois (décompressez son `CDAL-<version>.zip`, et `CDAL-BSX-<version>.zip` si vous avez BSX, dans `bin64`, en remplaçant les anciens fichiers). Ensuite, `Update CDAL.cmd` demande et installe les versions lui-même.

### Quand il n’y a pas encore de données pour votre version du jeu

Après une mise à jour, `Update CDAL.cmd` consulte l’état de publication sur le [Hub](https://cdal-dev.github.io/status/).

| Il affiche | Ce que cela veut dire |
|---|---|
| "CDAL data is being checked ..." | CDAL vérifie les nouvelles données. |
| "CDAL data is being published ..." | Le ZIP et le catalogue sont en cours de publication. |
| "CDAL download verification failed ..." | La vérification d’un téléchargement a échoué. Réessayez plus tard. |
| "CDAL download status unknown ..." | L’outil ne peut pas confirmer la publication. Réessayez plus tard. |

Vos mods peuvent continuer à fonctionner avec certaines fonctions désactivées. Le salon `#updates` sur Discord contient le lien vers la version publiée sur GitHub. Si `Update CDAL.cmd` ne parvient pas à vérifier le téléchargement, réessayez plus tard.

### Mises à jour automatiques

Pour ne plus lancer `Update CDAL.cmd` vous-même, activez une fois les mises à jour automatiques :

1. Double-cliquez sur `Keep CDAL updated.cmd` dans `bin64\CDAL`. Il n’a pas besoin des droits d’administrateur.
2. Ensuite, toutes les deux heures pendant que vous êtes connecté à Windows, CDAL cherche de nouvelles données pour votre version du jeu et les installe. Il ne met jamais à jour pendant que le jeu tourne, et ne change jamais `cdal.dll`.
3. Vous recevez une notification Windows quand il a installé de nouvelles données, et une fois par version du jeu quand il n’y en a pas encore. Il ne promet pas quand les données sortiront. Son journal est `bin64\CDAL\auto-update.log`.
4. Pour le désactiver, double-cliquez à nouveau sur `Keep CDAL updated.cmd` et tapez `Y`. Ou supprimez la tâche **CDAL data update** dans le Planificateur de tâches de Windows.

## BSX (Public Alpha)

BSX (`0.7.2`, Public Alpha) est un chargeur de plugins et un moteur de scripts Lua qui repose sur CDAL. Ne l’installez que quand un mod ou un script le demande. (`BSX.Overlay.dll` est expérimental et désactivé par défaut.)

1. Ouvrez la **même version** que celle d’où vient votre `cdal.dll`, et téléchargez-y `CDAL-BSX-<version>.zip`. La `<version>` doit correspondre à votre `CDAL-<version>.zip`.
2. Décompressez-le dans `bin64`. Vous obtenez `BSX.asi` et un dossier `BSX/` (`BSX.Overlay.dll` est inclus et désactivé par défaut dans `BSX/plugins/BSX.Overlay.dll.ini`).
3. Mettez les plugins BSX dans `BSX/plugins` et les scripts BSX Lua dans `BSX/scripts`, comme le dit la page de chaque mod.
4. Lancez le jeu une fois et ouvrez `bin64\BSX\bsx.log`. Il montre le démarrage de BSX et chaque plugin chargé ou désactivé, avec la raison.

Installez `cdal.dll` et `BSX.asi` depuis la même version. Un `BSX.asi` plus récent a besoin du `cdal.dll` correspondant : avec un `cdal.dll` plus ancien, Windows refuse de charger `BSX.asi` et ses plugins, et BSX n’écrit rien dans son journal. Pas de `bsx.log` du tout veut dire que BSX ne s’est pas chargé : vérifiez d’abord le chargeur ASI, puis que les deux fichiers viennent d’une même version. Plus d’informations dans le [guide BSX](../../../bsx/README.md#installing) et le [guide BSX Lua](../../../bsx/lua/README.md).

## Un problème ?

Double-cliquez sur `Collect report.cmd` dans `bin64\CDAL`. Il zippe les journaux nécessaires et ouvre le formulaire de rapport de bug avec presque tout rempli. Les étapes sont dans [REPORTING.md](../REPORTING.md).

Si le jeu a planté pendant que CDAL y était actif, CDAL a laissé une note de crash dans `bin64\CDAL`, nommée `crash-<date>-<time>-<number>.txt`. Elle dit où le jeu a planté, quels mods étaient sur le chemin du code qui a planté, et liste chaque hook et patch avec les suspects probables marqués `<<`. Elle peut désigner des suspects, pas prouver qui a causé le crash. L’outil de rapport l’inclut. CDAL garde les 5 notes les plus récentes. Pour les arrêter, créez un fichier vide nommé `crash-notes.off` dans `bin64\CDAL`.

## Si votre antivirus signale CDAL

`cdal.dll` et `BSX.asi` se chargent dans le jeu et modifient son code en mémoire, comme tout mod qui hooke. Certains antivirus signalent tout fichier qui fait cela ; un avertissement à leur sujet est donc en général une fausse alerte. Vérifiez le fichier avant de lui faire confiance :

1. Ouvrez `bin64` dans l’Explorateur de fichiers, tapez `powershell` dans la barre d’adresse et appuyez sur Entrée.
2. Lancez `Get-FileHash cdal.dll` (ou `Get-FileHash BSX.asi`).
3. Ouvrez la version que vous avez installée sur la page des [versions](https://github.com/cdal-dev/CDAL/releases). Ses notes se terminent par une liste **SHA-256** (aussi dans `SHA256SUMS.txt`). Comparez le `Hash` affiché par PowerShell avec la ligne de ce fichier. Majuscules ou minuscules ne comptent pas.
4. **Ils correspondent :** le fichier est celui que CDAL a publié. Restaurez-le et n’autorisez que ce fichier : dans Sécurité Windows, **Protection contre les virus et menaces**, **Historique de protection**, ouvrez l’entrée, **Actions**, **Restaurer**. Les autres antivirus ont la même chose dans leur quarantaine. Ne désactivez pas l’antivirus, et n’excluez pas tout le dossier du jeu.
5. **Ils ne correspondent pas :** supprimez le fichier et téléchargez CDAL à nouveau, uniquement depuis la page des versions.

Dans les deux cas, dites-nous quel antivirus a signalé quel fichier (le formulaire de rapport de bug ou Discord), pour qu’il soit signalé à cet éditeur comme faux positif. Microsoft accepte ces signalements sur [microsoft.com/wdsi/filesubmission](https://www.microsoft.com/wdsi/filesubmission).
