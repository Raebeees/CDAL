<!-- translated from STUDIO.md @ c9b7d434 -->
# CDAL Studio : porter ou commencer un mod dans une seule fenêtre

> Cette page a été traduite automatiquement. La [version anglaise](../STUDIO.md) fait foi ; signalez une erreur dans #porting-help sur le Discord de CDAL. Les pages vers lesquelles elle renvoie sont en anglais, sauf celles marquées en français.

CDAL Studio est une application de bureau pour les joueurs et les auteurs de mods. Les joueurs installent, mettent à jour et vérifient CDAL dans la [vue joueur](#vue-joueur). Pour les auteurs, elle a un [mode simple](#mode-simple-et-mode-avancé) avec trois choix : porter votre mod avec votre agent IA, demander au mainteneur de le porter, ou inscrire un mod déjà sur CDAL. Elle fait ce que font [AGENTS.md](../../../AGENTS.md), [PORTING.md](../../agents/PORTING.md), [ENROLL.md](ENROLL.md) (en français) et l’analyse de portage, au même endroit, sans Python ni terminal.

C’est un logiciel en Public Beta. Rien de ce qu’elle fait ne modifie la source de votre mod : elle lit la source et écrit de nouveaux fichiers à côté, et seulement quand vous appuyez sur un bouton.

Il existe aussi une version en ligne de commande, `cdal-studio`, avec les mêmes vérifications. Les agents de code IA et les scripts peuvent l’utiliser ([La ligne de commande](#la-ligne-de-commande)).

## Installer

1. Ouvrez la page des [releases](https://github.com/cdal-dev/CDAL/releases) de CDAL et téléchargez `CDAL-Studio-<version>-setup.exe` depuis la release la plus récente. Les releases à partir de 0.7.1 l’ont ; pour 0.7.0 et plus ancien, compilez Studio vous-même comme ci-dessous.
2. Lancez-le. Il installe Studio pour votre seul utilisateur Windows, donc sans droits d’administrateur, et l’ajoute au menu Démarrer. Gardez le dossier qu’il propose : rien de Studio ne va dans le dossier du jeu, et **Installation** vous prévient s’il y est.
3. L’installateur n’est pas encore signé, donc Windows peut afficher « Windows a protégé votre ordinateur ». Cliquez sur **Informations complémentaires**, puis **Exécuter quand même**. Pour vérifier le fichier d’abord, comparez `Get-FileHash CDAL-Studio-<version>-setup.exe` dans PowerShell avec sa ligne dans le `SHA256SUMS.txt` de la release.

Où va chaque téléchargement :

| Téléchargement | Où | Ce que c’est |
|---|---|---|
| `CDAL-<version>.zip` | À décompresser dans le `bin64` du jeu | `cdal.dll` et le dossier `CDAL` : ce que les joueurs installent aussi |
| `CDAL-BSX-<version>.zip` | À décompresser dans le `bin64` du jeu, seulement pour les plugins BSX et les scripts Lua | `BSX.asi` et le dossier `BSX` |
| `CDAL-SDK-<version>.zip` | À décompresser dans un dossier à part, **hors du jeu**, par exemple `C:\CDAL-SDK`, puis à choisir dans Studio | Les en-têtes, `cdal.lib`, la documentation et les outils pour compiler des mods |
| `CDAL-Studio-<version>-setup.exe` | À lancer, en gardant son dossier | L’application Studio |

Le SDK ne va jamais dans le dossier du jeu : son `lib\cdal.dll` serait un deuxième `cdal.dll`, et son dossier `bsx` se mélange au dossier `BSX` du jeu. Si c’est arrivé, voyez [Le SDK décompressé dans le jeu](#le-sdk-décompressé-dans-le-jeu).

Le zip du SDK de la même release contient la ligne de commande de Studio, `tools\cdal-studio.exe` ([La ligne de commande](#la-ligne-de-commande)). Ce n’est pas l’application : elle n’a pas de fenêtre, et un double-clic dessus ouvre l’application installée ou, s’il n’y en a pas, dit où la trouver. `tools\README.txt` dans le SDK dit à quoi sert chaque outil.

Pour compiler Studio vous-même sous Windows 10 ou 11 :

1. Installez [Rust](https://rustup.rs) et [Node.js 22](https://nodejs.org). Le `rust-toolchain.toml` du dépôt choisit la version de Rust.
2. Installez les [prérequis de Tauri](https://v2.tauri.app/start/prerequisites/) : les outils de compilation C++ de Visual Studio 2022. WebView2 fait déjà partie de Windows 10 et 11.
3. Dans un terminal, allez dans le dossier `studio/app` du dépôt et lancez :
   ```
   npm ci
   npm run tauri build
   ```
4. Les installateurs sont dans `target/release/bundle/` à la racine du dépôt (`nsis/` pour le `.exe` d’installation, `msi/` pour le `.msi`). L’application seule est `target/release/cdal-studio-app.exe`.

Pendant que vous travaillez sur Studio lui-même, `npm run tauri dev` le lance avec rechargement à chaud.

Sur un PC de mainteneur équipé du Command Center, la tâche **CDAL app update** recompile et installe Studio après chaque fusion dans `main` qui le modifie.

## Vue joueur

Un Studio fraîchement installé s’ouvre ici. Si vous avez déjà travaillé sur un mod dans Studio, il s’ouvre sur les outils pour auteurs. **Outils pour auteurs de mods** et **Vue joueur**, dans la barre latérale, passent de l’un à l’autre, et Studio retient votre choix.

- **Accueil** trouve le jeu via Steam et montre la seule chose à faire ensuite : **Installer CDAL**, **Mettre à jour**, ou rien. Si le jeu n’a pas de chargeur ASI, Studio ajoute l’Ultimate ASI Loader officiel ; celui que vous avez déjà n’est jamais modifié. Si CDAL n’est pas encore prêt pour la version de votre jeu, c’est indiqué en rouge.
- **Vos mods sur CDAL** liste vos mods qui utilisent CDAL, avec le résultat du [site d’état des mods](https://cdal-dev.github.io/status/mods.html). **Fonctionne** signifie que CDAL a les adresses dont le mod a besoin, pas que le mod a été testé en jeu.
- **Plus** contient les versions, les mises à jour automatiques des adresses, l’interrupteur de BSX Overlay, **Réparer** et **Désinstaller**. Vous pouvez supprimer seulement BSX et Lua, ou aussi CDAL. Les autres mods et le chargeur ASI restent.
- **Diagnostic** montre ce qui s’est passé quand vous avez joué : plantages, blocages, mods qui ont tourné et fonctionnalités désactivées. **Copier le rapport** le copie pour Discord.

Fermez le jeu avant d’installer, de mettre à jour ou de désinstaller.

## Mode simple et mode avancé

Les outils pour auteurs s’ouvrent en **mode simple**. Il ne montre que ce dont la plupart des auteurs ont besoin :

1. **Accueil** propose trois choix :
   - **Le porter avec mon agent IA.** Choisissez le dossier source de votre mod. Studio le lit, fait correspondre chaque adresse à CDAL et, avec **Porter**, lance votre agent IA dans une copie du mod ([Ensuite : le porter](#ensuite--le-porter)).
   - **Demander au mainteneur de CDAL de le porter.** Ouvre le formulaire **Port my mod** sur GitHub ([We can port it for you](../MOD_AUTHORS.md#we-can-port-it-for-you)).
   - **Inscrire mon mod.** Pour un mod déjà sur CDAL : choisissez son dossier et Studio ouvre **Inscrire** ([5. Publier](#5-publier)).

   Des liens plus petits en dessous permettent de porter sans IA, de commencer un nouveau mod ou de lire un `.asi` compilé. Un problème sur votre PC, par exemple pas de CDAL dans le jeu, s’affiche en haut de l’accueil avec **Montrez-moi**, qui ouvre **Installation**. Une ligne en dessous dit ce qui se passe après une mise à jour du jeu, avec un lien vers [GAME_UPDATES.md](GAME_UPDATES.md) (en français). Survolez un choix pour plus de détails.
2. **Porter**, c’est **Carte** sans les détails : combien des adresses du jeu qu’utilise votre mod sont dans CDAL, chaque adresse **disparue du jeu** ou **pas encore dans CDAL** avec son fichier et sa ligne, **Trouver et demander des ID** pour celles qui ne sont pas encore dans CDAL, et **Ensuite : le porter**.
3. **Vérifier** ne montre que les lignes qui ont besoin de vous ; celles qui passent sont regroupées en une ligne avec **Les afficher**. En dessous, **Compiler** et **Le mettre dans le jeu** compilent le portage et le copient dans `bin64` ([Le compiler et le mettre dans le jeu](#le-compiler-et-le-mettre-dans-le-jeu)).
4. **Inscrire** lit les fonctions dans les appels `require()` de votre source, nommées par un `cdal::Feature` s’il y en a (ou dans le plan de **Porter** avant le portage), montre l’état sur votre build du jeu, et propose **Copier le code d’inscription et ouvrir Discord** : le code d’une ligne va dans votre presse-papiers pour #mod-status. **utilisez le formulaire GitHub** est l’autre façon ([ENROLL.md](ENROLL.md), en français). L’ID utilisateur Discord facultatif est sous **Plus d’options** ; survolez-le pour savoir comment trouver le vôtre.
5. **Éditeur Lua** (sous Outils) ouvre l’éditeur BSX Lua, Visual Flow et l’éditeur de packs de tweaks même en mode simple. Les hooks générés nécessitent l’autorisation Changes. Si un hook est indisponible, consultez le journal du script. Recompilez les flux existants pour y intégrer cette vérification.
6. **Dernière exécution** (sous Outils) inspecte localement depuis `bin64` la dernière session CDAL ou les sessions archivées, les notes de plantage ou de blocage, les fonctionnalités désactivées, les ASI en double, les hooks externes et les journaux même en mode simple.

Le **mode avancé** montre tout ce qui suit : les cinq étapes, le navigateur d’ID, le journal en direct, l’Inspecteur, les chiffres de l’analyse, les cartes de fonctions avec **Ajouter un ID**, le plan, le C++ par fonction, le rapport d’analyse, **Enregistrer le plan dans le dossier du mod**, le JSON d’inscription et l’état sur chaque build du jeu. Activez-le avec **Mode avancé** en bas de la barre latérale ou dans **Paramètres** ; Studio retient votre choix. Les deux modes analysent de la même façon.

## Les cinq étapes (mode avancé)

Le côté gauche de la fenêtre liste cinq étapes. Un point montre l’état de chacune : rouge, il y a quelque chose à corriger ; vert, c’est fait. Vous pouvez revenir à n’importe quelle étape à tout moment.

### 1. Installation

Studio vérifie votre ordinateur sans rien vous demander :

- **Le jeu.** Il trouve `CrimsonDesert.exe` via Steam et donne le build du jeu d’après le fichier lui-même, par exemple `1.0.0.3576`, ainsi que le dossier qu’il a lu. C’est le build sur votre disque : tant que Steam n’a pas installé une mise à jour du jeu, c’est l’ancien, et Studio nomme le build plus récent qu’il connaît. Un build sorti après la création de votre Studio est nommé d’après les données CDAL du jeu, que `Update CDAL.cmd` tient à jour. Quand Steam a le jeu dans plusieurs dossiers, Studio lit le premier et les liste tous ; choisissez le `bin64` depuis lequel vous jouez.
- **CDAL.** Il vérifie que `cdal.dll` est installé et que les données `CDAL/` couvrent exactement ce build du jeu. Il compare la version de `cdal.dll` avec la release de CDAL avec laquelle Studio a été fait : une version plus ancienne reçoit un avertissement et les étapes pour la mettre à jour (lancez `Update CDAL.cmd` dans `bin64\CDAL` et répondez `Y`, ou décompressez à la main le `CDAL-<version>.zip` le plus récent dans `bin64`, ce qu’il faut faire avec le `Update CDAL.cmd` de 0.7.0 ou plus ancien), et une version plus récente est signalée.
- **Le chargeur ASI et BSX.** S’ils sont installés. Studio reconnaît le chargeur au nom inscrit dans son fichier et indique le réglage qui l’empêche de charger les mods de `bin64` (BSX sert aux plugins BSX et scripts Lua ; avertit si BSX n’a aucun plugin ou si le build du jeu n’a pas de hooks BSX vérifiés). **Paramètres BSX** sur cette page permet de régler les options INI `[BSX]` / `[Lua]` / `[Overlay]` (dont `Delay` 0-3600s, `Gamepad` et `UncheckedBuild`, avec infobulles ; un redémarrage du jeu est requis pour la plupart).
- **Le SDK CDAL.** Le `CDAL-SDK-<version>.zip` décompressé. Les nouveaux projets C++ et BSX en ont besoin, pour les en-têtes et `cdal.lib`. Studio lit sa version et prévient quand elle est plus ancienne que le CDAL que Studio connaît, ou plus récente que le `cdal.dll` de votre jeu (vous compileriez alors avec des fonctions que vous ne pouvez pas tester).
- **Ce qui est où.** Un avertissement quand des fichiers du SDK sont dans `bin64`, quand le dossier SDK choisi est dans le dossier du jeu, ou quand Studio lui-même y est installé. L’accueil les montre aussi, avec **Montrez-moi**.
- **Liste d’ID de Studio.** Studio emporte la liste des ID CDAL du moment où il a été compilé, et récupère tout seul la plus récente depuis les releases de données de CDAL sur GitHub, une fois par jour (**Paramètres > Catalogue d’ID > Mettre à jour depuis GitHub** le fait tout de suite ; si GitHub limite les requêtes anonymes, Studio dit pourquoi et vous pouvez vous connecter avec le [GitHub CLI](https://cli.github.com)). Quand vos données CDAL couvrent un build du jeu que la liste ne connaît pas, Studio le dit. Choisir le SDK le plus récent marche aussi : Studio utilise tout seul la liste plus récente du SDK, sans redémarrer.
- **Python et la GitHub CLI.** Facultatifs. Seuls les outils de demande et de pack d’adresses ont besoin de Python.

Une vérification qui échoue nomme le problème et a un bouton qui le corrige ou montre comment faire : choisir le dossier du jeu, ouvrir la page des releases de CDAL, choisir le dossier du SDK. Si Steam ne connaît pas le jeu (une copie hors de Steam), choisissez son dossier `bin64` à la main.

Vous avez corrigé quelque chose en dehors de Studio, par exemple décompressé CDAL dans `bin64` ? Revenez à la fenêtre de Studio : il vérifie à nouveau tout seul.

Sous les vérifications, **mods .asi dans bin64** liste chaque mod installé dans le jeu. Les mods qui passent déjà par CDAL sont en vert. Cliquez sur un mod pour voir ce qu’il utilise ([Vous n’avez que le .asi ?](#vous-navez-que-le-asi-)).

### 2. Démarrer

Il y a deux choix :

- **Porter mon mod existant.** Choisissez le dossier avec le code source du mod (C, C++, Rust, C# ou Lua), ou faites glisser le dossier sur la fenêtre de Studio depuis n’importe quelle étape. Studio retient les dossiers récents et rouvre le dernier au démarrage.
  - Un téléchargement depuis GitHub ou Nexus se décompresse souvent dans un dossier qui ne contient qu’un autre dossier (`My-Mod@1a2b3c4\My-Mod\src\...`). Studio ouvre le dossier intérieur, donc les chemins se lisent `src\...`.
  - Studio nomme le mod d’après le dossier : `Owner__My-Mod@1a2b3c4` et `My-Mod-main` deviennent `My-Mod`. Changez le nom dans **Carte**.
  - Un dossier récent qui a été déplacé ou supprimé est retiré de la liste, avec un message.
- **Vous n’avez que le .asi ?** Voyez [plus bas](#vous-navez-que-le-asi-).
- **Créer un nouveau mod.** Choisissez un type, tapez son nom et appuyez sur **Créer le projet** :
  - **Mod C++ (.asi) :** un projet CMake avec la vérification du processus, un thread de travail, `cdal::init()`, un `require()` par fonction et un hook dont votre mod est le propriétaire. Il lie `cdal.lib` et ne livre pas `cdal.dll`.
  - **Plugin BSX (C) :** un plugin BSX qui liste ses ID, pour que BSX les vérifie avant de le charger (propose aussi un modèle **HUD** utilisant `BSX.Overlay.UI/1` et `BSX.World/1`).
  - **Script BSX Lua :** un `script.json`, un `main.lua` et un `settings.ini` (modèle `basic`, `panel`, `gameplay`, `tweak_pack` ou `visual_flow`). Il n’a besoin d’aucun compilateur.

  Chaque projet a aussi un README et un AGENTS.md pour votre agent IA. Studio n’écrit pas dans un dossier qui contient déjà des fichiers.

#### Vous n’avez que le .asi ?

Un mod compilé ne peut pas être porté : le portage modifie le code source, et un `.asi` n’en a pas. Mais Studio peut dire ce que le mod utilise et vous mener à la source. Appuyez sur **Vous n’avez que le .asi ?** dans **Démarrer**, déposez le `.asi` sur la fenêtre, ou cliquez sur un mod dans **Installation**. Studio lit le fichier (il ne le lance jamais) et montre :

- **S’il utilise déjà CDAL** (il charge `cdal.dll`). Dans ce cas, il n’y a rien à porter.
- **Ses motifs d’octets.** Beaucoup de mods gardent sous forme de texte, ou d’octets avec un masque, dans le `.asi`, les motifs qu’ils cherchent dans le jeu. Studio liste chacun avec les ID CDAL auxquels il correspond et leur état sur le build du jeu actuel. Un motif dont les ID n’ont pas d’adresse sur le build actuel échoue probablement aussi dans le mod, donc cette fonction est sans doute cassée sur cette version du jeu.
- **Sa bibliothèque de hooks** (MinHook, SafetyHook, Detours...), s’il vérifie `CrimsonDesert.exe`, et les DLL qu’il charge.
- **Où peut se trouver sa source.** Les liens GitHub et Nexus écrits dans le fichier. Avec un lien GitHub, **Récupérer la source et la porter** télécharge la source dans `Documents\CDAL Studio\sources` et l’ouvre dans **Carte**. Un deuxième appui ouvre la copie déjà présente.

Pas de lien ? La page Nexus du mod renvoie souvent vers sa source ; sinon, demandez-la à l’auteur. Sans la source, l’[outil de demande d’ID](../REQUEST_IDS.md) relève les adresses du jeu qu’utilise le mod en le faisant tourner dans le jeu. Porter le mod de quelqu’un d’autre pour votre propre usage ne pose pas de problème ; publier le portage demande l’autorisation de l’auteur d’origine.

### 3. Carte (portage seulement)

Studio lance l’analyse de portage sur votre source, la même que `python -m cdal_tools port-scan`, ce qui prend une fraction de seconde. Les lignes qui ne sont qu’un commentaire (`//`, une ligne de commentaire de bloc, `;` ou `--`) ne comptent pas, donc un motif d’exemple ou un appel de hook que vous avez mis en commentaire n’apparaît pas ; les lignes `#define`, si. Il montre ensuite :

- **Chaque motif d’octets** de votre code, avec les ID CDAL qui ont les mêmes octets et leur état sur chaque build du jeu.
- **Les adresses codées en dur** égales à une adresse CDAL.
- **Les appels de hook et de patch** via MinHook, SafetyHook, Detours ou `VirtualProtect`, chacun avec la recette CDAL qui le remplace.
- **Les vérifications de démarrage** : si `DllMain` vérifie le processus et lance un thread.
- **Les autres programmes** : un `.asi` ou une DLL que le mod emporte ou charge, et les vérifications du hash ou de la version du fichier du jeu. Pour chaque programme, **Votre mod a plus d’une partie** demande sa source : **Choisir un dossier…** l’ajoute à la copie sous `parts/`, pour que l’agent porte les deux dans le même travail ; **Je ne l’ai pas** le note comme non porté ([PORTING.md, recette 12](../../agents/PORTING.md#recipe-12-a-mod-that-carries-or-loads-another-program)).

Studio regroupe les résultats en **fonctions**. Il relie chaque appel de hook au motif d’où il tire son adresse (un motif dans la même fonction, dans une fonction qu’elle appelle, par exemple `target = ScanForX(); SafetyHookMid::create(target, ...)`, ou un motif gardé comme constante nommée ou `#define` qu’utilise la fonction du hook, par exemple `static const char* kApply = "48 8B ...";` dans un en-tête et `FindPattern(kApply)` au niveau du hook), et place le motif dans la fonction du hook ; tout le reste est regroupé par fichier source. Le lien est une correspondance de texte, donc vérifiez-le. Renommez les fonctions, déplacez des ID de l’une à l’autre, ou ajoutez un ID avec la saisie semi-automatique (Entrée ajoute la première correspondance). Chaque fonction devient un `require({...})` dans le plan. Vos cartes restent comme vous les avez laissées pendant que vous visitez d’autres étapes ; **Analyser à nouveau** demande confirmation avant de les recommencer.

**Inclure les bibliothèques fournies** lit aussi les dossiers comme `minhook/`, `safetyhook/` et `third_party/`. Laissez-le désactivé, sauf si votre propre code s’y trouve.

Les onglets de sortie montrent :

- **Plan :** le tableau des fonctions et les étapes, comme dans PORTING.md.
- **C++ :** pour chaque fonction, l’appel `require()` et un `FunctionHook`, un `MidHook` ou une lecture de données pour chaque ID, avec votre mod comme propriétaire.
- **Agent IA :** un prompt pour n’importe quel agent de code IA. Il nomme le dossier du SDK CDAL que vous avez choisi et dit à l’agent de suivre AGENTS.md et le plan.
- **Rapport d’analyse :** le rapport complet de l’analyse de portage.

**Enregistrer le plan dans le dossier du mod** y écrit `cdal-port-plan.md`, `cdal-port-features.cpp`, `cdal-port-ids.md` (ce qu’est chaque ID), `cdal-agent-prompt.txt` et `cdal-port-scan.md`. Il ne change rien d’autre. L’analyse de portage (ici et dans `port-scan`) et **Vérifier** ignorent les fichiers dont le nom commence par `cdal-port-` ou `cdal-agent-`, car ils nomment des motifs sans être le code du mod.

Un motif écrit en plusieurs chaînes littérales sur des lignes consécutives (`"48 8B 05 "` puis `"?? ?? ?? ??"`) est lu comme un seul motif, puisque le compilateur les joint. Quand les octets d’un motif correspondent à la fois à un ID de code retiré et à un offset de structure actuel lu par la même instruction, Studio considère que le code a disparu (l’offset ne peut pas servir de site de hook).

Les motifs sans ID CDAL sont listés dans deux cadres :

- **Disparus du jeu :** les octets correspondent à un ID retiré. Le jeu actuel n’a plus ce code, donc cette partie du mod ne fonctionne déjà plus, portée ou non. Ne portez pas le motif : passez cette partie à ce que nomme la description de l’ID retiré. Après **Ensuite : le porter**, **Vérifier** liste chacun avec la correction (plus bas).
- **Pas encore dans CDAL :** le jeu a toujours le code, mais CDAL n’a pas d’ID. Demandez un ID pour une adresse que d’autres mods pourraient aussi utiliser ([REQUEST_IDS.md](../REQUEST_IDS.md)) : **Trouver et demander des ID** lance l’outil de demande du SDK (`tools\request-ids.ps1`) dans une fenêtre PowerShell, où il pose ses questions, relève dans le jeu chaque adresse qu’utilise votre mod installé et remplit la demande. Il lui faut le dossier du SDK (**Installation** ou **Paramètres**) et Python. Mettez une adresse dont seul votre mod a besoin dans votre pack d’adresses ([PACKS.md](../PACKS.md)).

#### Ensuite : le porter

Le cadre sous les chiffres propose trois façons. **Demander au mainteneur** ouvre le formulaire **Port my mod** avec le nom de votre mod déjà rempli. Les deux autres font chacune une copie de votre mod à côté de lui, `<folder>-cdal` (ou `-cdal-2` et ainsi de suite), sans les dossiers de sortie de compilation, et travaillent dedans : votre propre dossier ne change jamais. Studio ouvre ensuite la copie, donc **Carte** et **Vérifier** la suivent. Choisissez d’abord le dossier du SDK CDAL (**Installation** ou **Paramètres**) : le prompt le nomme et la compilation en a besoin.

**Avec un agent IA.** Studio met le plan, le C++ par fonction, le prompt et le rapport d’analyse dans la copie, puis y lance l’agent. Il montre un bouton pour chaque agent qu’il trouve sur votre PC :

- **Claude Code** et **Codex CLI** démarrent dans une nouvelle fenêtre intitulée **CDAL port**, dans la copie, avec déjà la demande de lire le fichier de prompt et de porter le mod.
- **Cursor** et **VS Code** ouvrent la copie avec le prompt dans votre presse-papiers : collez-le dans leur chat IA en mode agent.
- **Autre IA** fait la copie et copie le prompt, pour tout autre outil capable de modifier des fichiers.

Le rôle de Studio s’arrête quand l’agent a démarré. Le portage se fait dans la fenêtre de l’agent, ce qui peut prendre un moment : répondez-y à ses questions (cherchez **CDAL port** dans la barre des tâches si elle s’est ouverte derrière Studio). Studio passe à **Vérifier**, qui ne fait qu’observer : il vérifie à nouveau la copie chaque fois que l’agent enregistre un fichier. L’agent termine en écrivant `cdal-port-handover.md`, que **Vérifier** lit (plus bas). Quand l’agent a fini, compilez et testez le résultat.

![L’onglet Sans agent, qui liste ce que Studio met en place pour vous](../img/porting/studio-port-without.png)

**Sans agent ① (« L’installer pour moi » ②).** Studio fait dans la copie les parties qui n’ont qu’une bonne réponse :

1. Il ajoute `cdal_port.cpp` et `cdal_port.hpp` à côté de `DllMain` : la vérification du processus, `cdal::init()` la première fois qu’une fonction le demande (depuis le thread de votre mod, jamais depuis `DllMain`), `cdal_port::require(feature, {ids})` qui journalise pourquoi une fonction est désactivée, `cdal_port::owner()` pour les options des hooks, et un fichier `<mod>.cdal.log` à côté du mod.
2. Il fait de `if (reason == DLL_PROCESS_ATTACH && !cdal_port::in_game_process()) return TRUE;` la première ligne de `DllMain`.
3. Il ajoute CDAL à la compilation : `cdal_port.cpp`, `CDAL_SHARED`, le dossier `include` du SDK et `cdal.lib`, dans le premier `CMakeLists.txt` qui compile une DLL et dans chaque projet Visual Studio qui en compile une. Tout autre système de compilation reçoit un élément à faire.

Rien d’autre ne change, donc la copie se compile et tourne encore comme votre mod. Ce qui reste est dans **Vérifier**, sous **Reste à porter** : un élément par hook, avec le fichier et la ligne, le motif qu’il utilise, l’ID CDAL qui le remplace et le code à coller à la place de l’ancien appel. Le code nomme votre propre détour et la variable qui contenait l’original, même quand l’ancien appel se trouve dans un `if` ou les passe à travers des conversions comme `(void*)&MyDetour`. Un appel de mise en place comme `MH_Initialize` est un élément à part : supprimez-le une fois les hooks déplacés. Les éléments qui attendent un ID CDAL sont listés à part des vôtres. Le dernier élément, retirer l’ancienne bibliothèque de hooks de la compilation, se coche tout seul une fois qu’il ne reste plus d’appel de hook et que **Vérifier** ne trouve plus MinHook, SafetyHook ni Detours dans les fichiers de compilation.

Le nom de fonction dans chaque `cdal_port::require("Feature", {...})` est ce que **Vérifier** compte comme une fonction et ce que **Inscrire** montre aux joueurs, alors donnez à chacune son propre nom (le code que donne Studio commence par le nom de fonction du plan). [Passer votre mod .asi sur CDAL](PORTING_GUIDE.md#façon-a--avec-cdal-studio) (en français) montre tout cela avec des captures d’écran.

![Disparus du jeu : l’ancien hook, la note de CDAL et le code de son remplacement](../img/porting/studio-check-gone.png)

Chaque partie qui utilise du code que le jeu n’a plus reçoit un élément sous **Disparus du jeu** ①, avec la note de CDAL sur l’ID retiré ② (pourquoi il a disparu, quoi utiliser maintenant) et l’une de deux corrections :

- **Utiliser le remplacement.** Quand la note nomme des ID actuels, l’élément les nomme et donne le code ③ : un hook sur le premier qu’il peut hooker (un mid hook quand c’est une instruction au milieu d’une fonction), ou, quand la note dit de lire plutôt une globale ou un offset de structure, un `require()` avec les lectures. Le remplacement est un autre endroit du jeu, alors lisez sa description et réécrivez le callback pour ses registres et ses arguments.
- **Carte à refaire.** Quand aucun ID actuel ne couvre encore le code, **Demander un nouvel endroit** ④ ouvre le formulaire **Request an ID** de CDAL sur GitHub, déjà rempli : ce que faisait l’ancien code, les anciens motifs du mod et le nom du mod. Ajoutez-y ce que fait votre mod et envoyez-le. Les mainteneurs trouvent l’endroit qui a le même effet dans le jeu actuel et ajoutent un ID ; avec les données CDAL suivantes, **Vérifier** montre l’élément avec cet ID et son code. D’ici là, gardez la fonction désactivée avec `require()` pour que le reste du mod tourne. Un élément se coche tout seul quand une nouvelle analyse ne trouve plus son ancien appel ni ses motifs. Le code suppose que la fonction d’installation renvoie `false` pour « désactivé » ; adaptez-le à la façon dont votre fonction le dit, et lisez d’abord la description de l’ID (registres, offset).

### 4. Vérifier

Studio vérifie la liste « Done means » d’AGENTS.md sur votre source quand vous ouvrez cette étape, puis à nouveau tout seul chaque fois que vous enregistrez un fichier dans le dossier du mod. Gardez l’étape ouverte à côté de votre éditeur pendant le portage, et regardez les lignes rouges passer au vert. **Vérifier à nouveau** la lance à la main. La liste :

- `DllMain` ne fait que vérifier le processus et lancer un thread. Studio lit son corps de la compilation CDAL et les fonctions qu’il appelle, et nomme chaque appel qui n’a rien à y faire.
- Le thread appelle `cdal::init()` et journalise `cdal::last_error()`.
- Chaque fonction a un seul `require()` avec tous ses ID.
- Aucun ID retiré. Les ID sans valeur sur votre build du jeu sont signalés.
- Il ne reste aucune adresse du jeu, aucune RVA ni aucun motif d’octets.
- Chaque hook et chaque patch du jeu passe par `cdal::hooks` (les hooks Win32 et DirectX peuvent rester), et il ne reste ni MinHook, ni SafetyHook, ni Detours dans la compilation.
- La compilation définit `CDAL_SHARED`, lie `cdal.lib` et ne livre pas `cdal.dll`.
- Aucun autre programme n’est laissé non porté (les ressources de données `.rc` non PE vérifiées et les chargements de DLL Windows ou graphiques ne comptent pas), et aucune vérification du hash ou de la version du fichier du jeu ne reste.

En haut, **Vérifier** affiche **Entièrement porté** ou **Partiellement porté** avec ce qu’il reste à faire (ID en attente d’une valeur avec **La demander**, programmes non portés, travail sur le pack d’adresses, fonctions désactivées) ainsi que les notes non bloquantes de l’agent issues de `cdal-port-handover.md`. Les lignes rouges l’emportent sur un rapport indiquant « entièrement porté ».

Les lignes rouges doivent être corrigées avant de publier. Les jaunes méritent un coup d’œil. Chaque ligne nomme le fichier et la ligne où elle a trouvé le problème. L’étape calcule aussi, d’après les fonctions que vous utilisez, la ligne **« Requires CDAL x.y »** (p. ex. `0.8` pour `func_start` / `find_in_func`, `0.9` pour `find_ptr`, `0.9.2` pour `read store32`) pour la page de votre mod, et la compare avec le `cdal.dll` de votre jeu : si le vôtre est plus ancien, elle le dit avant que vous testiez. **Copier comme liste de contrôle** donne la liste en Markdown.

Les scripts Lua vérifient `script.json`, les ensembles synchronisés `uses`/`needs_ids` (y compris `"photo"`), les catalogues `locales/*.json`, les appels `game.photo.*` et les ID manquants ou retirés. Studio indique que les scripts utilisant `game.focused_player()` ou `character_changed` nécessitent `[Lua] SnapshotProvider=1`.

#### Le compiler et le mettre dans le jeu

Sous les vérifications, **Le compiler et le mettre dans le jeu** fait les deux étapes qui suivent un portage :

1. **Compiler** compile le mod (Release, x64). Un `CMakeLists.txt` à la racine du mod est compilé avec le CMake qu’installe Visual Studio (ou celui du `PATH`) dans `build\cdal-studio`, dans le dossier du mod ; sinon le premier `.sln` (ou `.vcxproj`) est compilé avec MSBuild. Il faut Visual Studio 2022 ou ses Build Tools avec « Desktop development with C++ » (et « C++ CMake tools for Windows » pour CMake). Studio montre le fichier qu’il a compilé, ou chaque erreur avec son fichier et sa ligne ; **Afficher la sortie de compilation** donne le reste.
2. **Le mettre dans le jeu** copie les mods `.asi` vers `bin64\<name>.asi`, ou les plugins BSX (exportant `bsx_plugin_query`) vers `bin64\BSX\plugins\<name>.dll`, en sauvegardant tout fichier existant. Fermez le jeu avant ; retirez vous-même les anciennes versions portant un autre nom de fichier.
3. **Ouvrir le journal en direct** suit `CDAL\hooks.log` pendant que vous testez.

Un mod compilé d’une autre façon (un script, un autre compilateur) reçoit une erreur qui le dit : compilez-le comme d’habitude.

### 5. Publier

1. **Le fichier d’inscription**, rempli à partir de votre source comme avec `cdal enroll --source` (à partir du plan de **Carte** tant que la source n’a pas encore de `require()`). Vérifiez les noms, cochez **Essentielle** pour les fonctions concernées et ajoutez votre page Nexus ; [ENROLL.md](ENROLL.md) (en français) dit ce que l’inscription vous apporte.
2. **État sur chaque build du jeu.** « continue de fonctionner », « certaines fonctions désactivées » ou « cassé », calculé de la même façon que le [tableau d’état des mods](ENROLL.md#ce-que-signifie-létat) (en français).
3. **Envoyez-le** : **Copier le code d’inscription** pour Discord, utilisez **Enroll a mod**, ou enregistrez `<key>.json`. Les erreurs du fichier (comme des caractères interdits) bloquent l’enregistrement jusqu’à leur correction. Un mod partiellement porté demande d’abord une case de confirmation, avec un texte prêt pour la page du mod dès que des fonctions sont désactivées.
4. **Testez en jeu** (mode avancé seulement). Les étapes, avec un bouton vers le journal en direct.
5. **Après une mise à jour du jeu** (mode avancé seulement). Ce que vous et vos joueurs faites alors : vous, rien ; les joueurs, `Update CDAL.cmd` ([GAME_UPDATES.md](GAME_UPDATES.md), en français).

## Outils

- **Navigateur d’ID.** Cherchez n’importe quel ID CDAL par son nom, par des mots de sa description ou par son numéro : « apply stat delta » trouve `StatusComponent::ApplyStatDelta` en premier. Filtrez par type, par domaine ou par « a une valeur sur mon build du jeu ». Chaque ID montre ce qu’il est, les registres ou arguments, son prototype vérifié, son adresse et son état sur chaque build, et ses signatures. Des boutons de copie donnent le nom C++, le nom C, l’entrée `script.json` ou le nom court `ids::`.
- **Journal en direct.** Suit `CDAL\hooks.log` pendant que vous jouez : chaque hook et chaque patch, son propriétaire et sa chaîne, les refus avec leur raison, et les mods qui ont hooké le même endroit sans CDAL. **Ce qui n’a pas marché** explique chaque refus en mots simples, par exemple un conflit avec le patch d’un autre mod ou un ID sans adresse sur ce build, et renvoie vers l’ID dans le navigateur d’ID. Survolez une ligne pour la même explication. **Seulement mon mod** et **Seulement les problèmes** filtrent la liste. Quand votre mod écrit son propre journal à côté du jeu, Studio le montre aussi.
  - Il ne lit que les lignes ajoutées depuis la dernière fois, donc une longue session ne coûte rien. Un journal de plus de 2 Mo s’ouvre sur ses 2 derniers Mo.
  - Quand le jeu redémarre, le journal repart de zéro : Studio le remarque, vide la liste et compte le redémarrage.
  - La liste suit les nouvelles lignes tant que vous êtes en bas. Remontez pour lire, et **Aller aux lignes les plus récentes** vous ramène en bas.
- **Éditeur Lua.** Pour les scripts écrits à la main, Studio vérifie les [capacités de l’API 10](../BSX_ABILITIES.md) et les autorisations nécessaires. Créez des mods depuis **Modèles de départ** (**Pack de tweaks (sans code)**, **Visual Flow**, Lua), **Exemples prêts à l'emploi** (dont [Crimson Frame](../../../bsx/lua/cookbook/crimson_frame/README.md)), **Fonctionnalités personnalisées** (packs modulaires + **Helper Kit**) ou **AI Assist**, éditez `BSX/scripts/` dans CodeMirror 6 (`Ctrl+S` enregistre partout, coloration, autocomplétion, survol, diagnostics), parcourez l'**API complète** (**En jeu**, **Aperçu**, **Problème connu**, dont `bsx.i18n`/événements d'interaction), **Recettes** et **Guide**, utilisez `tweaks.json` v6 (**Tweaks** + **Aperçu en direct**) ou `flow.json` (**Visual Flow**, canevas HUD 2D, actions caméra/HUD/sang/physique, sélecteurs en direct -> `main.lua`, API 9 ; refuse d'écraser un `main.lua` écrit à la main), gérez les scripts (**Importer .zip**, **Activer**/**Désactiver**, **Approuver**/**Révoquer**, **Lancer le jeu**), **Rechargement à chaud**, **Console du jeu** (`[Lua] DevMode=1`), **VS Code**, tests hors ligne (`bsx-lua-run --mock-world`) et **Exporter .zip** (`bin64/BSX/scripts/…`, `INSTALL.txt`, texte Nexus).
- **Inspecteur.** Lorsque `[Lua] DevMode=1` est actif (activable ici en 1 clic ; `[Lua] SnapshotProvider=1` est activé par défaut, et exposé en lecture seule via MCP `inspect_game` / `search_items`), consultez l’état joueur/monde, l’**État UI** (`world_map_open`, `main_menu_open`, `menu_open`), les coordonnées XYZ, les acteurs proches (`SnapshotProvider=1`), l’**Espion d’événements** en direct, les recherches paginées dans toutes les **Tables** en direct (`items`, `recipes`, **Audio Wwise**, **Audio observé**, etc., `-> Réglage` / `-> Flow`), les priorités partagées `game.hooks` (`BSX/lua_overrides.ini`) et les chaînes C++ `.asi` (`CDAL/hooks.log`).
- **Dernière exécution.** Lit `CDAL\session.json`, les archives conservées dans `CDAL\runs\*`, les notes de plantage, de blocage ou de sortie (avec lignes `Signature:` copiables et listes de suspects), les fonctionnalités désactivées (avec badges `error_code`), les modules avec hooks, les ASI en double, les hooks externes, les binaires archivés et les fins de `hooks.log` / `bsx.log` localement depuis `bin64`, et copie un résumé en texte brut.
- **Paramètres.** Mode avancé, langue ([TRANSLATING.md](../../maintainers/TRANSLATING.md)), dossiers jeu/SDK, votre nom, catalogue d’ID, thème, **Taille** (`75%–125%`), **Taille du code**, **Copier la config MCP** et journal de Studio.

### Clavier

| Touches | Va à |
|---|---|
| Ctrl+1 à Ctrl+5 | Les cinq étapes (Ctrl+1 à Ctrl+3 en mode simple : Porter, Vérifier, Inscrire) |
| Ctrl+K | Le navigateur d’ID, avec le champ de recherche prêt (mode avancé) |
| Ctrl+L | Le journal en direct (mode avancé) |
| `Ctrl+-` / `Ctrl+=` / `Ctrl+0` | Réduire, agrandir ou réinitialiser l’interface |

Studio retient la taille et la position de la fenêtre.

## Quand quelque chose ne va pas

Studio dit ce qui a échoué et quoi faire ensuite, sur l’écran où c’est arrivé. Derrière cela :

- **Une fenêtre noire s’ouvre et se ferme aussitôt.** Vous avez lancé `tools\cdal-studio.exe` depuis le SDK. C’est la [ligne de commande](#la-ligne-de-commande) de Studio, pas l’application. Installez l’application avec `CDAL-Studio-<version>-setup.exe` ([Installer](#installer)) et lancez **CDAL Studio** depuis le menu Démarrer. Depuis 0.7.5, un double-clic sur `cdal-studio.exe` ouvre l’application installée, ou explique cela et attend Entrée.
- **Le journal de Studio.** Studio écrit tout ce qu’il fait, et chaque erreur avec sa raison, dans `studio.log`. Sous Windows, il est dans `%LOCALAPPDATA%\dev.cdal.studio\logs\`. **Paramètres > Journal de Studio** en montre la fin et propose **Ouvrir le dossier**. Si Studio lui-même plante, le journal a une ligne `PANIC` qui dit où.
- **Signaler un bug.** **Paramètres > Faire un rapport de bug**, puis **Copier le rapport**. Le rapport contient la version de Studio, le build du jeu, le catalogue, les vérifications d’installation et la fin du journal de Studio, avec votre dossier utilisateur remplacé par `%USERPROFILE%`. Collez-le dans une issue GitHub ou sur le serveur Discord.
- **« Holds more than 60000 files and folders ».** Ce message en anglais veut dire que vous avez choisi un lecteur ou tout votre dossier utilisateur. Choisissez le dossier qui contient la source du mod lui-même.
- **Aucun motif trouvé.** L’analyse n’a trouvé ni motif d’octets, ni adresse, ni hook. Vérifiez que vous avez choisi le dossier source, pas le dossier du `.asi` compilé. Si vous n’avez que le `.asi`, l’[outil de demande d’ID](../REQUEST_IDS.md) trouve les adresses qu’il utilise en le faisant tourner dans le jeu.
- **« Studio a rencontré un bug ici ».** Quelque chose a échoué dans Studio. La fenêtre continue de fonctionner ; les détails sont dans le journal de Studio. Faites un rapport de bug (ci-dessus) et envoyez-le.
- **« Studio's settings were damaged ».** Ce message en anglais veut dire que Studio n’a pas pu lire `settings.json` : il l’a gardé sous le nom `settings.json.bad` et a démarré avec les réglages par défaut. Choisissez à nouveau les dossiers du jeu et du SDK dans **Installation** s’ils ne sont pas trouvés.
- **Studio semble encore occupé après « Le porter avec mon agent IA ».** Il ne l’est pas : l’agent travaille dans sa propre fenêtre **CDAL port** ([Ensuite : le porter](#ensuite--le-porter)).
- **Studio montre un build du jeu plus ancien que prévu.** Steam n’a pas encore installé la mise à jour du jeu : laissez-la finir, puis revenez à Studio. Si **Installation** nomme un dossier depuis lequel vous ne jouez pas, choisissez votre `bin64` avec **Dossier du jeu…**.
- **Les états semblent dépassés après une mise à jour de CDAL.** Appuyez sur **Paramètres > Catalogue d’ID > Mettre à jour depuis GitHub** ([Liste d’ID de Studio](#1-installation)), ou sur **Charger depuis un dossier…** au même endroit pour un nouveau SDK ou une copie du dépôt. Si un catalogue chargé ainsi est ensuite déplacé ou abîmé, Studio le dit au démarrage et utilise son catalogue intégré.

Vos réglages sont dans `%APPDATA%\dev.cdal.studio\settings.json`. Supprimez ce fichier pour tout recommencer.

### Le SDK décompressé dans le jeu

**Installation** affiche l’avertissement **Fichiers du SDK CDAL dans le jeu** quand `bin64` contient le `include\cdal\cdal.hpp` ou le `lib\cdal.dll` du SDK. Pour corriger :

1. Fermez le jeu.
2. Décompressez à nouveau `CDAL-SDK-<version>.zip` dans un dossier à part, par exemple `C:\CDAL-SDK`, et choisissez-le dans Studio (**Dossier SDK…** dans **Installation**, ou **Paramètres**).
3. Supprimez de `bin64` ce que seul le SDK contient : les dossiers `include`, `lib`, `docs`, `python`, `db`, `tools` et `examples`, et les fichiers `README.md`, `CHANGELOG.md`, `AGENTS.md`, `CLAUDE.md`, `CONTRIBUTING.md`, `llms.txt`, `LICENSE` et `THIRD_PARTY_NOTICES.md`. Gardez `cdal.dll` et le dossier `CDAL`, ainsi que les fichiers de licence dans `CDAL`.
4. Si vous utilisez BSX : le dossier `bsx` du SDK est allé dans le dossier `BSX` du jeu. Supprimez `bin64\BSX` et `bin64\BSX.asi`, puis décompressez à nouveau `CDAL-BSX-<version>.zip` dans `bin64`. Vos propres plugins et scripts BSX sont dans `BSX\plugins` et `BSX\scripts` : copiez-les ailleurs d’abord.
5. Studio installé dans le jeu (**CDAL Studio dans le dossier du jeu**) : lancez `uninstall.exe` dans ce dossier, puis relancez l’installation et gardez le dossier qu’elle propose.

## La ligne de commande

`cdal-studio` fait les mêmes vérifications sans la fenêtre. Le zip du SDK la contient sous le nom `tools\cdal-studio.exe` (depuis 0.7.1). Vous pouvez aussi la compiler avec `cargo build --release -p cdal-studio-cli` depuis la racine du dépôt ; elle se trouve alors dans `target/release/cdal-studio.exe`.

Lancez-la depuis un terminal : dans l’Explorateur de fichiers, ouvrez le dossier `tools` du SDK, cliquez dans la barre d’adresse, tapez `cmd` et appuyez sur Entrée, puis tapez une des commandes ci-dessous. Un double-clic sur `cdal-studio.exe` ne lance aucune commande : il ouvre l’application Studio installée, ou explique où la trouver et attend Entrée. Quand vous la lancez depuis l’Explorateur avec une commande (un raccourci, ou un dossier déposé dessus), elle attend Entrée à la fin pour que vous puissiez lire le résultat. Elle n’attend jamais quand son entrée ou sa sortie est redirigée, donc les scripts et les agents IA ne sont pas bloqués.

```
cdal-studio doctor                         trouve le jeu et vérifie CDAL, ses données, le chargeur ASI et BSX
cdal-studio status                         ce qu'un joueur a installé, ce qui est sorti et la prochaine chose à faire
cdal-studio install --bsx --loader         installe ou met à jour CDAL, BSX et un chargeur ASI (--bsx et --loader facultatifs)
cdal-studio uninstall --yes                supprime CDAL et BSX ; scripts, réglages, autres mods et chargeur restent
cdal-studio uninstall --bsx-only --yes     supprime seulement BSX et Lua ; CDAL reste
cdal-studio ids apply stat delta           cherche dans les ID ; un numéro d’ID montre cet ID en entier
cdal-studio scan <mod source> -o scan.md   l’analyse de portage (même rapport que port-scan)
cdal-studio plan <mod source> --name "My Mod" --sdk <SDK folder> -o <folder>   (--part core.asi=<its source>)
cdal-studio setup <mod source> --name "My Mod" --sdk <SDK folder>   « L’installer pour moi » : la copie, sa mise en place et ce qui reste
cdal-studio todo <copy>                    ce qui reste à porter dans cette copie ; code de sortie 1 tant qu’il reste des éléments
cdal-studio check <mod source>             les vérifications « Done means », le verdict et ce qui reste ; code de sortie 1 en cas d’échec
cdal-studio build <mod source> --install   le compile (Release, x64) et copie le .asi dans le bin64 du jeu
cdal-studio new cpp --name "My Mod" --sdk <SDK folder>
cdal-studio enroll [--source] <mod source> --name "My Mod" --author me -o my-mod.json   (--code, --pinned-addresses, --bsx-plugin, --public-ids)
cdal-studio inspect MyMod.asi              un mod compilé : ses motifs et leurs ID, sa bibliothèque de hooks, les liens vers la source
cdal-studio fetch <GitHub link> --dir <folder>   télécharge la source d’un mod ; affiche le dossier à porter
cdal-studio hooks --owner "My Mod"         lit CDAL\hooks.log, avec quoi faire sous chaque refus
cdal-studio last-run [--game <bin64>] [--run <id>]   lit la dernière session CDAL ou une session archivée, les notes, les fonctionnalités désactivées et les journaux
cdal-studio bsx-config --set Lua.DevMode=1             lit ou met à jour les options INI de BSX, BSX Lua et Overlay
cdal-studio mcp [--game <bin64>] [--sdk <folder>] [--allow-deploy]   serveur stdio Model Context Protocol
```

Ajoutez `--json` à n’importe quelle commande pour une sortie JSON, et `--catalog <folder>` pour utiliser un `docs/reference/ids.json` plus récent. Le JSON d’un ID donne aussi `why_none` par build. `cdal-studio help` liste toutes les options.

## Pour les mainteneurs

- L’espace de travail Rust est à la racine du dépôt ([studio/README.md](../../../studio/README.md) liste ses parties) : `studio/core` (les vérifications, partagées par l’application et la ligne de commande), `studio/cli` et `studio/app/src-tauri`. L’interface est en Svelte 5 dans `studio/app/src`.
- `studio/core` embarque `docs/reference/ids.json` à la compilation. Recompilez Studio après que `python -m cdal_tools gen` a changé le catalogue.
- L’analyse de portage copie `python/cdal_tools/port_scan.py`, et les règles d’inscription copient `python/cdal_tools/mods.py`. Quand l’un de ces fichiers Python change, changez aussi la copie Rust, puis lancez `cargo test --workspace` et `python -m pytest python/tests/test_studio_parity.py` (il compare les deux analyses sur les exemples, et est ignoré quand `cdal-studio` n’est pas compilé).
- Avant une pull request : `cargo test --workspace`, et dans `studio/app`, `npm run check` et `npm run build`.
