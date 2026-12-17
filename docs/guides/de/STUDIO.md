<!-- translated from STUDIO.md @ c9b7d434 -->
# CDAL Studio: einen Mod in einem Fenster portieren oder neu beginnen

> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die [englische Fassung](../STUDIO.md); melde Fehler in #porting-help auf dem CDAL-Discord. Die verlinkten Seiten sind auf Englisch, außer die als deutsch markierten.

CDAL Studio ist eine Desktop-App für Spieler und Mod-Autoren. Spieler installieren, aktualisieren und prüfen CDAL in der [Spieleransicht](#spieleransicht). Für Autoren gibt es den [einfachen Modus](#einfacher-und-erweiterter-modus) mit drei Möglichkeiten: deinen Mod mit deinem KI-Agenten portieren, den Maintainer bitten, ihn zu portieren, oder einen Mod anmelden, der schon auf CDAL ist. Sie macht an einem Ort, was [AGENTS.md](../../../AGENTS.md), [PORTING.md](../../agents/PORTING.md), [ENROLL.md](ENROLL.md) (deutsch) und der Port-Scan machen, ohne Python und ohne Terminal.

Sie ist Public Beta. Nichts, was sie tut, ändert den Quellcode deines Mods: Sie liest den Quellcode und schreibt neue Dateien daneben, und das nur, wenn du einen Button drückst.

Es gibt auch eine Kommandozeilen-Version, `cdal-studio`, mit denselben Prüfungen. KI-Coding-Agenten und Skripte können sie nutzen ([Die Kommandozeile](#die-kommandozeile)).

## Installieren

1. Öffne die Seite mit den CDAL-[Releases](https://github.com/cdal-dev/CDAL/releases) und lade `CDAL-Studio-<version>-setup.exe` aus dem neuesten Release herunter. Releases ab 0.7.1 haben sie; für 0.7.0 und älter baust du Studio selbst wie unten beschrieben.
2. Führe sie aus. Sie installiert Studio nur für deinen Windows-Benutzer, braucht also keine Administratorrechte, und fügt es dem Startmenü hinzu. Behalte den vorgeschlagenen Ordner: Nichts von Studio gehört in den Spielordner, und Einrichtung warnt, wenn es dort liegt.
3. Das Installationsprogramm ist noch nicht signiert, daher meldet Windows vielleicht „Der Computer wurde durch Windows geschützt“. Klick auf **Weitere Informationen** und dann auf **Trotzdem ausführen**. Um die Datei vorher zu prüfen, vergleich `Get-FileHash CDAL-Studio-<version>-setup.exe` in PowerShell mit ihrer Zeile in `SHA256SUMS.txt` des Releases.

Wohin jeder Download gehört:

| Download | Wohin | Was es ist |
|---|---|---|
| `CDAL-<version>.zip` | In `bin64` des Spiels entpacken | `cdal.dll` und der Ordner `CDAL`: das, was auch Spieler installieren |
| `CDAL-BSX-<version>.zip` | In `bin64` des Spiels entpacken, nur für BSX-Plugins und Lua-Skripte | `BSX.asi` und der Ordner `BSX` |
| `CDAL-SDK-<version>.zip` | In einen eigenen Ordner **außerhalb des Spiels** entpacken, etwa `C:\CDAL-SDK`, und dann diesen Ordner in Studio wählen | Header, `cdal.lib`, Doku und Tools zum Bauen von Mods |
| `CDAL-Studio-<version>-setup.exe` | Ausführen und den Ordner behalten | Die Studio-App |

Das SDK kommt nie in den Spielordner: Sein `lib\cdal.dll` wäre eine zweite `cdal.dll`, und sein Ordner `bsx` vermischt sich mit dem Ordner `BSX` des Spiels. Wenn das passiert ist, siehe [Das SDK ins Spiel entpackt](#das-sdk-ins-spiel-entpackt).

Das SDK-Zip desselben Releases enthält Studios Kommandozeile, `tools\cdal-studio.exe` ([Die Kommandozeile](#die-kommandozeile)). Sie ist nicht die App: Sie hat kein Fenster, und ein Doppelklick öffnet die installierte App oder sagt, falls es keine gibt, wo du sie bekommst. `tools\README.txt` im SDK sagt, was jedes Tool ist.

So baust du Studio selbst unter Windows 10 oder 11:

1. Installiere [Rust](https://rustup.rs) und [Node.js 22](https://nodejs.org). Die Datei `rust-toolchain.toml` des Repositorys wählt die Rust-Version.
2. Installiere die [Tauri-Voraussetzungen](https://v2.tauri.app/start/prerequisites/): die C++-Build-Tools von Visual Studio 2022. WebView2 ist in Windows 10 und 11 schon enthalten.
3. Geh in einem Terminal in den Ordner `studio/app` des Repositorys und führe aus:
   ```
   npm ci
   npm run tauri build
   ```
4. Die Installationsprogramme liegen in `target/release/bundle/` im Wurzelordner des Repositorys (`nsis/` für die Setup-`.exe`, `msi/` für die `.msi`). Die App allein ist `target/release/cdal-studio-app.exe`.

Während du an Studio selbst arbeitest, startet `npm run tauri dev` es mit Live-Reload.

Auf einem Maintainer-PC mit dem Command Center baut und installiert die Aufgabe **CDAL app update** Studio nach jedem Merge in `main` neu, der es ändert.

## Spieleransicht

Ein neu installiertes Studio öffnet sich hier. Wenn du in Studio schon an einem Mod gearbeitet hast, öffnen sich die Werkzeuge für Autoren. Mit **Werkzeuge für Mod-Autoren** und **Spieleransicht** in der Seitenleiste wechselst du zwischen beiden; Studio merkt sich deine Wahl.

- **Startseite** findet das Spiel über Steam und zeigt den einen nächsten Schritt: **CDAL installieren**, **Aktualisieren** oder nichts. Hat das Spiel keinen ASI-Loader, fügt Studio den offiziellen Ultimate ASI Loader hinzu; einen vorhandenen ändert es nie. Ist CDAL für deine Spielversion noch nicht bereit, steht das dort in Rot.
- **Deine Mods auf CDAL** listet deine Mods auf, die CDAL nutzen, mit dem Ergebnis der [Mod-Status-Website](https://cdal-dev.github.io/status/mods.html). **Funktioniert** heißt, dass CDAL die Adressen hat, die der Mod braucht, nicht dass der Mod im Spiel getestet wurde.
- **Mehr** enthält die Versionen, automatische Adress-Updates, den Schalter für das BSX Overlay, **Reparieren** und **Deinstallieren**. Du kannst nur BSX und Lua entfernen oder auch CDAL. Andere Mods und der ASI-Loader bleiben.
- **Diagnose** zeigt, was beim Spielen passiert ist: Abstürze, Einfrieren, die Mods, die liefen, und ausgeschaltete Funktionen. **Bericht kopieren** kopiert das für Discord.

Schließ das Spiel, bevor du installierst, aktualisierst oder deinstallierst.

## Einfacher und erweiterter Modus

Die Werkzeuge für Autoren starten im **einfachen Modus**. Er zeigt nur, was die meisten Autoren brauchen:

1. **Startseite** hat drei Möglichkeiten:
   - **Mit meinem KI-Agenten portieren.** Wähle den Quellcode-Ordner deines Mods. Studio liest ihn, ordnet jede Adresse CDAL zu und startet bei **Portieren** deinen KI-Agenten in einer Kopie des Mods ([Als Nächstes: portieren](#als-nächstes-portieren)).
   - **Den CDAL-Maintainer bitten, ihn zu portieren.** Öffnet das Formular **Port my mod** auf GitHub ([We can port it for you](../MOD_AUTHORS.md#we-can-port-it-for-you)).
   - **Meinen Mod anmelden.** Für einen Mod, der schon auf CDAL ist: Wähle seinen Ordner, und Studio öffnet **Anmelden** ([5. Veröffentlichen](#5-veröffentlichen)).

   Kleinere Links darunter portieren ohne KI, beginnen einen neuen Mod oder lesen eine gebaute `.asi`. Ein Problem auf deinem PC, etwa kein CDAL im Spiel, erscheint oben auf der Startseite mit **Zeig es mir**, das Einrichtung öffnet. Eine Zeile darunter sagt, was nach einem Spielupdate passiert, mit einem Link zu [GAME_UPDATES.md](GAME_UPDATES.md) (deutsch). Fahr mit der Maus über eine Möglichkeit, um mehr zu sehen.
2. **Portieren** ist Karte ohne die Details: wie viele der Spieladressen, die dein Mod nutzt, in CDAL sind, jede Adresse, die **aus dem Spiel verschwunden** oder **noch nicht in CDAL** ist, mit ihrer Datei und Zeile, **IDs finden und anfragen** für die, die noch nicht in CDAL sind, und **Als Nächstes: portieren**.
3. **Prüfen** zeigt nur die Zeilen, die dich brauchen; die bestandenen klappen zu einer Zeile mit **Anzeigen** zusammen. Darunter bauen **Bauen** und **Ins Spiel legen** den Port und kopieren ihn nach `bin64` ([Bauen und ins Spiel legen](#bauen-und-ins-spiel-legen)).
4. **Anmelden** liest die Funktionen aus den `require()`-Aufrufen in deinem Quellcode, benannt nach einem `cdal::Feature` (oder vor dem Portieren aus dem Plan von Portieren), zeigt den Status auf deinem Spiel-Build und **Anmeldecode kopieren und Discord öffnen**: Der einzeilige Code kommt in deine Zwischenablage, für #mod-status. **nutze das GitHub-Formular** ist der andere Weg ([ENROLL.md](ENROLL.md), deutsch). Die optionale Discord-Benutzer-ID steht unter **Weitere Optionen**; fahr mit der Maus darüber, um zu sehen, wie du deine findest.
5. **Lua-Scripter** (unter Tools) öffnet den BSX-Lua-Editor, den Visual-Flow-Builder und den Tweak-Paket-Editor auch im einfachen Modus. Für generierte Hooks brauchst du die Freigabe für Changes. Wenn ein Hook nicht verfügbar ist, sieh im Skriptprotokoll nach. Kompiliere bestehende Flows erneut, damit auch sie die Freigabe prüfen.
6. **Letzter Spielstart** (unter Tools) prüft die letzte oder eine archivierte CDAL-Sitzung, Absturz- oder Hänger-Hinweise, deaktivierte Funktionen, doppelte ASIs, fremde Hooks und Protokollauszüge lokal aus `bin64` auch im einfachen Modus.

Der **Erweiterte Modus** zeigt alles unten Beschriebene: alle fünf Schritte, den ID-Browser, das Live-Log, den Inspektor, die Zahlen des Scans, die Funktionskarten mit **ID hinzufügen**, den Plan, den C++-Code pro Funktion, den Scan-Bericht, **Plan im Ordner des Mods speichern**, das Anmelde-JSON und den Status auf jedem Spiel-Build. Schalte ihn mit **Erweiterter Modus** unten in der Seitenleiste oder in den Einstellungen ein; Studio merkt sich die Wahl. Beide Modi scannen gleich.

## Die fünf Schritte (erweiterter Modus)

Links im Fenster stehen fünf Schritte. Ein Punkt zeigt den Zustand jedes Schritts: Rot heißt, etwas muss behoben werden, Grün heißt erledigt. Du kannst jederzeit zu jedem Schritt zurückgehen.

### 1. Einrichtung

Studio prüft deinen Computer, ohne dich etwas zu fragen:

- **Das Spiel.** Es findet `CrimsonDesert.exe` über Steam und nennt den Spiel-Build aus der Datei selbst, zum Beispiel `1.0.0.3576`, und den Ordner, den es gelesen hat. Das ist der Build auf deiner Festplatte: Solange Steam ein Spielupdate nicht installiert hat, ist es der ältere, und Studio nennt den neueren Build, den es kennt. Ein Build, der nach deinem Studio herauskam, wird aus den CDAL-Daten im Spiel benannt, die `Update CDAL.cmd` aktuell hält. Wenn Steam das Spiel in mehr als einem Ordner hat, liest Studio den ersten und listet alle auf; wähle das `bin64`, aus dem du spielst.
- **CDAL.** Es prüft, dass `cdal.dll` installiert ist und dass die Daten in `CDAL/` genau diesen Spiel-Build abdecken. Es vergleicht die Version von `cdal.dll` mit dem CDAL-Release, mit dem Studio gebaut wurde: Eine ältere bekommt eine Warnung und die Schritte zum Aktualisieren (führe `Update CDAL.cmd` in `bin64\CDAL` aus und antworte `Y`, oder entpacke das neueste `CDAL-<version>.zip` von Hand in `bin64`, was das `Update CDAL.cmd` aus 0.7.0 oder älter braucht), und eine neuere wird vermerkt.
- **Der ASI-Loader und BSX.** Ob sie installiert sind. Den Loader erkennt Studio am Namen in der Datei, und es nennt die Einstellung, die ihn daran hindert, Mods in `bin64` zu laden (BSX zählt für BSX-Plugins und Lua-Skripte; warnt, wenn BSX keine Plugins hat oder der Spiel-Build keine geprüften BSX-Hooks besitzt). **BSX-Einstellungen** auf dieser Seite schaltet `[BSX]`- / `[Lua]`- / `[Overlay]`-INI-Optionen um (einschließlich `Delay` 0-3600s, `Gamepad` und `UncheckedBuild`, mit Tooltips; für die meisten Änderungen ist ein Spielneustart nötig).
- **Das CDAL-SDK.** Das entpackte `CDAL-SDK-<version>.zip`. Neue C++- und BSX-Projekte brauchen es, für die Header und `cdal.lib`. Studio liest seine Version und warnt, wenn sie älter ist als das CDAL, das Studio kennt, oder neuer als die `cdal.dll` in deinem Spiel (dann würdest du gegen Funktionen bauen, die du nicht testen kannst).
- **Was wo liegt.** Eine Warnung, wenn Dateien aus dem SDK in `bin64` liegen, wenn der gewählte SDK-Ordner im Spielordner liegt oder wenn Studio selbst dort installiert ist. Die Startseite zeigt das ebenfalls, mit **Zeig es mir**.
- **Studios ID-Liste.** Studio bringt die Liste der CDAL-IDs aus der Zeit mit, als es gebaut wurde, und holt sich einmal am Tag von selbst die neueste aus den Daten-Releases von CDAL auf GitHub (**Einstellungen > ID-Katalog > Von GitHub aktualisieren** macht es sofort; falls GitHub anonyme Anfragen drosselt, sagt Studio warum und du kannst dich mit der [GitHub CLI](https://cli.github.com) anmelden). Wenn deine CDAL-Daten einen Spiel-Build abdecken, den die Liste nicht kennt, sagt Studio es. Das neueste SDK zu wählen geht auch: Studio nutzt von selbst die neuere Liste des SDK, ohne Neustart.
- **Python und die GitHub CLI.** Optional. Nur die Anfrage- und Adresspaket-Tools brauchen Python.

Eine fehlgeschlagene Prüfung nennt das Problem und hat einen Button, der es behebt oder zeigt, wie: den Spielordner wählen, die CDAL-Releaseseite öffnen, den SDK-Ordner wählen. Wenn Steam das Spiel nicht kennt (eine Kopie außerhalb von Steam), wähle seinen Ordner `bin64` von Hand.

Etwas außerhalb von Studio behoben, etwa CDAL nach `bin64` entpackt? Wechsle zurück ins Studio-Fenster: Es prüft von selbst erneut.

Unter den Prüfungen listet **.asi-Mods in bin64** jeden Mod auf, der im Spiel installiert ist. Mods, die schon über CDAL laufen, sind grün. Klick auf einen Mod, um zu sehen, was er nutzt ([Nur die .asi?](#nur-die-asi)).

### 2. Start

Es gibt zwei Möglichkeiten:

- **Meinen vorhandenen Mod portieren.** Wähle den Ordner mit dem Quellcode des Mods (C, C++, Rust, C# oder Lua), oder zieh den Ordner von jedem Schritt aus auf das Studio-Fenster. Studio merkt sich die letzten Ordner und öffnet beim Start den zuletzt benutzten wieder.
  - Ein Download von GitHub oder Nexus entpackt sich oft in einen Ordner, der nur einen weiteren Ordner enthält (`My-Mod@1a2b3c4\My-Mod\src\...`). Studio öffnet den inneren Ordner, sodass Pfade als `src\...` erscheinen.
  - Studio benennt den Mod nach dem Ordner: Aus `Owner__My-Mod@1a2b3c4` und `My-Mod-main` wird `My-Mod`. Ändere den Namen in Karte.
  - Ein zuletzt benutzter Ordner, der verschoben oder gelöscht wurde, wird mit einer Meldung aus der Liste genommen.
- **Nur die .asi?** Siehe [unten](#nur-die-asi).
- **Neuen Mod erstellen.** Wähle eine Art, tipp seinen Namen ein und drück **Projekt erstellen**:
  - **C++-Mod (.asi):** ein CMake-Projekt mit der Prozessprüfung, einem Worker-Thread, `cdal::init()`, einem `require()` pro Funktion und einem Hook, dessen Besitzer dein Mod ist. Es linkt `cdal.lib` und liefert keine `cdal.dll` mit.
  - **BSX-Plugin (C):** ein BSX-Plugin, das seine IDs auflistet, damit BSX sie prüft, bevor es das Plugin lädt (bietet auch eine **HUD**-Vorlage mit `BSX.Overlay.UI/1` und `BSX.World/1`).
  - **BSX-Lua-Skript:** ein `script.json`, `main.lua` und `settings.ini` (Vorlage `basic`, `panel`, `gameplay`, `tweak_pack` oder `visual_flow`). Es braucht keinen Compiler.

  Jedes Projekt hat außerdem eine README und eine AGENTS.md für deinen KI-Agenten. Studio schreibt nicht in einen Ordner, in dem schon Dateien liegen.

#### Nur die .asi?

Ein gebauter Mod lässt sich nicht portieren: Der Port ändert den Quellcode, und eine `.asi` hat keinen. Aber Studio kann sagen, was der Mod nutzt, und dich zum Quellcode bringen. Drück **Nur die .asi?** in Start, zieh die `.asi` auf das Fenster oder klick in Einrichtung auf einen Mod. Studio liest die Datei (es führt sie nie aus) und zeigt:

- **Ob er schon CDAL nutzt** (er lädt `cdal.dll`). Dann gibt es nichts zu portieren.
- **Seine Bytemuster.** Viele Mods halten die Muster, mit denen sie das Spiel durchsuchen, als Text oder als Bytes mit einer Maske in der `.asi`. Studio listet jedes mit den CDAL-IDs auf, zu denen es passt, und deren Status auf dem aktuellen Spiel-Build. Ein Muster, dessen IDs auf dem aktuellen Build keine Adresse haben, schlägt wahrscheinlich auch im Mod fehl, diese Funktion ist auf dieser Spielversion also vermutlich kaputt.
- **Seine Hook-Bibliothek** (MinHook, SafetyHook, Detours...), ob er auf `CrimsonDesert.exe` prüft, und die DLLs, die er lädt.
- **Wo sein Quellcode sein könnte.** GitHub- und Nexus-Links, die in der Datei stehen. Mit einem GitHub-Link lädt **Quellcode holen und portieren** den Quellcode nach `Documents\CDAL Studio\sources` herunter und öffnet ihn in Karte. Ein zweiter Klick öffnet die Kopie, die schon dort liegt.

Kein Link? Die Nexus-Seite des Mods verlinkt oft seinen Quellcode; sonst frag den Autor. Ohne den Quellcode zeichnet das [ID-Anfrage-Tool](../REQUEST_IDS.md) die Spieladressen auf, die der Mod nutzt, indem es ihn im Spiel laufen lässt. Den Mod eines anderen für dich selbst zu portieren ist in Ordnung; den Port zu veröffentlichen braucht die Erlaubnis des ursprünglichen Autors.

### 3. Karte (nur beim Portieren)

Studio führt den Port-Scan auf deinem Quellcode aus, genau wie `python -m cdal_tools port-scan`, was einen Bruchteil einer Sekunde dauert. Zeilen, die nur ein Kommentar sind (`//`, eine Zeile eines Blockkommentars, `;` oder `--`), zählen nicht, sodass ein Beispielmuster oder ein auskommentierter Hook-Aufruf nicht auftaucht; `#define`-Zeilen schon. Dann zeigt es:

- **Jedes Bytemuster** in deinem Code, mit den CDAL-IDs, die dieselben Bytes haben, und deren Status auf jedem Spiel-Build.
- **Fest eingetragene Adressen**, die einer CDAL-Adresse entsprechen.
- **Hook- und Patch-Aufrufe** über MinHook, SafetyHook, Detours oder `VirtualProtect`, jeweils mit dem CDAL-Rezept, das ihn ersetzt.
- **Die Startprüfungen**: ob `DllMain` den Prozess prüft und einen Thread startet.
- **Andere Programme**: eine `.asi` oder DLL, die der Mod mitbringt oder lädt, und Prüfungen des Hashs oder der Version der Spieldatei. Für jedes Programm fragt **Deine Mod hat mehr als einen Teil** nach seiner Quelle: **Ordner wählen…** legt sie unter `parts/` in die Kopie, sodass der Agent beide in einem Auftrag portiert; **Habe ich nicht** führt es als nicht portiert ([PORTING.md, Rezept 12](../../agents/PORTING.md#recipe-12-a-mod-that-carries-or-loads-another-program)).

Studio fasst die Funde zu **Funktionen** zusammen. Es verknüpft jeden Hook-Aufruf mit dem Muster, aus dem er seine Adresse bekommt (ein Muster in derselben Funktion, in einer Funktion, die sie aufruft, etwa `target = ScanForX(); SafetyHookMid::create(target, ...)`, oder ein Muster, das als benannte Konstante oder `#define` gehalten wird und das die Funktion des Hooks nutzt, etwa `static const char* kApply = "48 8B ...";` in einem Header und `FindPattern(kApply)` am Hook), und legt das Muster in die Funktion des Hooks; alles andere wird nach Quelldatei gruppiert. Die Verknüpfung ist ein Textvergleich, also prüf sie. Benenne die Funktionen um, verschiebe IDs zwischen ihnen oder füge mit der Vorschlagsliste eine ID hinzu (Enter fügt den ersten Treffer hinzu). Jede Funktion wird zu einem `require({...})` im Plan. Deine Karten bleiben, wie du sie gelassen hast, während du andere Schritte besuchst; **Erneut scannen** fragt, bevor es sie neu anfängt.

**Mitgelieferte Bibliotheken einbeziehen** liest auch Ordner wie `minhook/`, `safetyhook/` und `third_party/`. Lass es aus, außer dein eigener Code liegt dort.

Die Ausgabe-Tabs zeigen:

- **Plan:** die Funktionstabelle und die Schritte, wie in PORTING.md.
- **C++ pro Funktion:** für jede Funktion den `require()`-Aufruf und einen `FunctionHook`, `MidHook` oder Datenlesezugriff für jede ID, mit deinem Mod als Besitzer.
- **Für deinen KI-Agenten:** einen Prompt für jeden KI-Coding-Agenten. Er nennt den CDAL-SDK-Ordner, den du gewählt hast, und sagt dem Agenten, AGENTS.md und dem Plan zu folgen.
- **Scan-Bericht:** den vollständigen Port-Scan-Bericht.

**Plan im Ordner des Mods speichern** schreibt `cdal-port-plan.md`, `cdal-port-features.cpp`, `cdal-port-ids.md` (was jede ID ist), `cdal-agent-prompt.txt` und `cdal-port-scan.md` dorthin. Sonst ändert es nichts. Der Port-Scan (hier und in `port-scan`) und Prüfen überspringen Dateien, deren Namen mit `cdal-port-` oder `cdal-agent-` beginnen, da sie Muster nennen, ohne der Code des Mods zu sein.

Ein Muster, das als mehrere Stringliterale in aufeinanderfolgenden Zeilen geschrieben ist (`"48 8B 05 "` und dann `"?? ?? ?? ??"`), wird als ein Muster gelesen, so wie der Compiler sie verbindet. Wenn die Bytes eines Musters sowohl zu einer stillgelegten Code-ID als auch zu einem aktuellen Struktur-Offset passen, der aus demselben Befehl gelesen wird, behandelt Studio den Code als verschwunden (der Offset kann nicht für eine Hook-Stelle stehen).

Muster ohne CDAL-ID stehen in zwei Kästen:

- **Aus dem Spiel verschwunden:** Die Bytes passen zu einer stillgelegten ID. Das aktuelle Spiel hat diesen Code nicht mehr, also funktioniert dieser Teil des Mods schon jetzt nicht, portiert oder nicht. Portiere das Muster nicht: Verlege den Teil auf das, was die Beschreibung der stillgelegten ID stattdessen nennt. Nach **Als Nächstes: portieren** listet Prüfen jeden davon mit der Lösung auf (unten).
- **Noch nicht in CDAL:** Das Spiel hat den Code noch, aber CDAL hat keine ID. Frag eine ID für eine Adresse an, die auch andere Mods nutzen könnten ([REQUEST_IDS.md](../REQUEST_IDS.md)): **IDs finden und anfragen** startet das Anfrage-Tool des SDK (`tools\request-ids.ps1`) in einem PowerShell-Fenster, wo es seine Fragen stellt, jede Adresse aufzeichnet, die dein installierter Mod im Spiel nutzt, und die Anfrage ausfüllt. Es braucht den SDK-Ordner (Einrichtung oder Einstellungen) und Python. Eine Adresse, die nur dein Mod braucht, kommt in dein Adresspaket ([PACKS.md](../PACKS.md)).

#### Als Nächstes: portieren

Der Kasten unter den Zahlen bietet drei Wege. **Den Maintainer fragen** öffnet das Formular **Port my mod** mit dem Namen deines Mods schon eingetragen. Die anderen beiden erstellen beide eine Kopie deines Mods daneben, `<folder>-cdal` (oder `-cdal-2` und so weiter), ohne Build-Ausgabeordner, und arbeiten dort: Dein eigener Ordner ändert sich nie. Studio öffnet dann die Kopie, sodass Karte und Prüfen ihr folgen. Wähle zuerst den CDAL-SDK-Ordner (Einrichtung oder Einstellungen): Der Prompt nennt ihn, und der Build braucht ihn.

**Mit einem KI-Agenten.** Studio legt den Plan, den C++-Code pro Funktion, den Prompt und den Scan-Bericht in die Kopie und startet dann den Agenten dort. Es zeigt einen Button für jeden Agenten, den es auf deinem PC findet:

- **Claude Code** und **Codex CLI** starten in einem neuen Fenster mit dem Titel **CDAL port**, in der Kopie, schon gebeten, die Prompt-Datei zu lesen und den Mod zu portieren.
- **Cursor** und **VS Code** öffnen die Kopie mit dem Prompt in deiner Zwischenablage: Füg ihn im Agentenmodus in ihren KI-Chat ein.
- **Andere KI** erstellt die Kopie und kopiert den Prompt, für jedes andere Werkzeug, das Dateien bearbeiten kann.

Studios Teil endet, wenn der Agent gestartet ist. Der Port passiert im Fenster des Agenten, was eine Weile dauern kann: Beantworte seine Fragen dort (such in der Taskleiste nach **CDAL port**, falls es hinter Studio aufging). Studio wechselt zu Prüfen, das nur zuschaut: Es prüft die Kopie jedes Mal erneut, wenn der Agent eine Datei speichert. Zum Schluss schreibt der Agent `cdal-port-handover.md`, das Prüfen liest (unten). Wenn der Agent fertig ist, bau und teste das Ergebnis.

![Der Tab Ohne Agenten, mit dem, was Studio für dich einrichtet](../img/porting/studio-port-without.png)

**Ohne Agenten ① („Für mich einrichten“ ②).** Studio erledigt in der Kopie die Teile, für die es nur eine richtige Antwort gibt:

1. Fügt `cdal_port.cpp` und `cdal_port.hpp` neben `DllMain` hinzu: die Prozessprüfung, `cdal::init()` beim ersten Mal, wenn eine Funktion fragt (aus dem eigenen Thread deines Mods, nie aus `DllMain`), `cdal_port::require(feature, {ids})`, das protokolliert, warum eine Funktion aus ist, `cdal_port::owner()` für Hook-Optionen und eine Datei `<mod>.cdal.log` neben dem Mod.
2. Macht `if (reason == DLL_PROCESS_ATTACH && !cdal_port::in_game_process()) return TRUE;` zur ersten Zeile von `DllMain`.
3. Fügt CDAL zum Build hinzu: `cdal_port.cpp`, `CDAL_SHARED`, den Ordner `include` des SDK und `cdal.lib`, in der ersten `CMakeLists.txt`, die eine DLL baut, und in jedem Visual-Studio-Projekt, das das tut. Jedes andere Build-System bekommt einen To-do-Eintrag.

Sonst ändert sich nichts, die Kopie baut und läuft also weiter wie dein Mod. Was übrig ist, steht in **Prüfen** unter **Noch zu portieren**: ein Eintrag pro Hook, mit Datei und Zeile, dem Muster, das er nutzt, der CDAL-ID, die es ersetzt, und dem Code, den du statt des alten Aufrufs einfügst. Der Code nennt deinen eigenen Detour und die Variable, die das Original hielt, auch wenn der alte Aufruf in einem `if` steht oder sie durch Casts wie `(void*)&MyDetour` weitergibt. Ein Einrichtungsaufruf wie `MH_Initialize` ist ein eigener Eintrag: Lösch ihn, sobald die Hooks umgezogen sind. Einträge, die auf eine CDAL-ID warten, stehen getrennt von deinen. Der letzte Eintrag, die alte Hook-Bibliothek aus dem Build zu nehmen, hakt sich selbst ab, sobald kein Hook-Aufruf mehr übrig ist und Prüfen kein MinHook, SafetyHook oder Detours in den Build-Dateien findet.

Der Funktionsname in jedem `cdal_port::require("Feature", {...})` ist das, was Prüfen als eine Funktion zählt und was **Anmelden** den Spielern zeigt, also gib jeder einen eigenen Namen (der Code, den Studio gibt, beginnt mit dem Funktionsnamen aus dem Plan). [Deinen .asi-Mod auf CDAL bringen](PORTING_GUIDE.md#weg-a-mit-cdal-studio) (deutsch) zeigt das mit Screenshots.

![Aus dem Spiel verschwunden: der alte Hook, CDALs Hinweis und der Code für seinen Ersatz](../img/porting/studio-check-gone.png)

Jeder Teil, der Code nutzt, den das Spiel nicht mehr hat, bekommt einen Eintrag unter **Aus dem Spiel verschwunden** ①, mit CDALs Hinweis zur stillgelegten ID ② (warum sie wegfiel, was jetzt zu nutzen ist) und einer von zwei Lösungen:

- **Den Ersatz nutzen.** Wenn der Hinweis aktuelle IDs nennt, nennt der Eintrag sie und gibt den Code ③: einen Hook auf die erste, die sich hooken lässt (einen Mid-Hook, wenn sie ein Befehl innerhalb einer Funktion ist), oder, wenn der Hinweis sagt, stattdessen eine globale Variable oder einen Struktur-Offset zu lesen, ein `require()` mit den Lesezugriffen. Der Ersatz ist eine andere Stelle im Spiel, also lies seine Beschreibung und schreib den Callback für seine Register und Argumente neu.
- **Muss neu zugeordnet werden.** Wenn noch keine aktuelle ID den Code abdeckt, öffnet **Neue Stelle anfragen** ④ CDALs Formular **Request an ID** auf GitHub, ausgefüllt mit dem, was der alte Code tat, den alten Mustern des Mods und dem Namen des Mods. Ergänz dort, was dein Mod tut, und schick es ab. Die Maintainer finden die Stelle mit derselben Wirkung im aktuellen Spiel und fügen eine ID hinzu; mit den nächsten CDAL-Daten zeigt Prüfen den Eintrag mit dieser ID und ihrem Code. Bis dahin lass die Funktion mit `require()` ausgeschaltet, damit der Rest des Mods läuft. Ein Eintrag hakt sich selbst ab, wenn ein neuer Scan seinen alten Aufruf und seine Muster nicht mehr findet. Der Code geht davon aus, dass die Installationsfunktion `false` für „aus“ zurückgibt; ändere das so, wie deine Funktion es sagt, und lies zuerst die Beschreibung der ID (Register, Offset).

### 4. Prüfen

Studio prüft die „Done means“-Liste aus AGENTS.md gegen deinen Quellcode, wenn du diesen Schritt öffnest, und von selbst erneut jedes Mal, wenn du eine Datei im Ordner des Mods speicherst. Lass den Schritt beim Portieren neben deinem Editor offen und sieh zu, wie die roten Zeilen grün werden. **Erneut prüfen** führt ihn von Hand aus. Die Liste:

- `DllMain` prüft nur den Prozess und startet einen Thread. Studio liest den CDAL-Build-Rumpf und die Funktionen, die er aufruft, und nennt jeden Aufruf, der dort nicht hingehört.
- Der Thread ruft `cdal::init()` auf und protokolliert `cdal::last_error()`.
- Jede Funktion hat ein `require()` mit all ihren IDs.
- Keine stillgelegten IDs. IDs ohne Wert auf deinem Spiel-Build werden markiert.
- Keine Spieladresse, kein RVA und kein Bytemuster ist übrig.
- Jeder Spiel-Hook und Patch geht über `cdal::hooks` (Win32- und DirectX-Hooks dürfen bleiben), und kein MinHook, SafetyHook oder Detours ist im Build übrig.
- Der Build definiert `CDAL_SHARED`, linkt `cdal.lib` und liefert keine `cdal.dll` mit.
- Kein anderes Programm bleibt unportiert (geprüfte Nicht-PE-`.rc`-Datendateien und Windows-/Grafik-DLL-Ladevorgänge zählen nicht), und keine Prüfung des Hashs oder der Version der Spieldatei bleibt übrig.

Oben zeigt Prüfen **Vollständig portiert** oder **Teilweise portiert** mit dem, was noch fehlt (IDs, die auf einen Wert warten mit **Anfordern**, unportierte Programme, Adresspaket-Arbeit, deaktivierte Funktionen), sowie nicht blockierende Agenten-Hinweise aus `cdal-port-handover.md`. Rote Zeilen überstimmen eine „vollständig portiert“-Übergabe.

Rote Zeilen müssen vor dem Veröffentlichen behoben sein. Gelbe sind einen Blick wert. Jede Zeile nennt die Datei und Zeile, die sie gefunden hat. Der Schritt ermittelt auch die Zeile **„Requires CDAL x.y“** (z. B. `0.8` für `func_start` / `find_in_func`, `0.9` für `find_ptr`, `0.9.2` für `read store32`) für deine Mod-Seite aus den Funktionen, die du nutzt, und vergleicht sie mit der `cdal.dll` in deinem Spiel: Wenn deine älter ist, sagt er es, bevor du testest. **Als Checkliste kopieren** gibt die Liste als Markdown aus.

Lua-Skripte prüfen `script.json`, synchronisierte `uses`/`needs_ids`-Bündel (einschließlich `"photo"`), `locales/*.json`-Kataloge, `game.photo.*`-Aufrufe und fehlende oder stillgelegte IDs. Für Skripte mit `game.focused_player()` oder `character_changed` zeigt Studio die Voraussetzung `[Lua] SnapshotProvider=1` an.

#### Bauen und ins Spiel legen

Unter den Prüfungen erledigt **Bauen und ins Spiel legen** die beiden Schritte nach einem Port:

1. **Bauen** baut den Mod (Release, x64). Eine `CMakeLists.txt` im Wurzelordner des Mods wird mit dem CMake gebaut, das Visual Studio installiert (oder einem im `PATH`), nach `build\cdal-studio` im Ordner des Mods; sonst wird die erste `.sln` (oder `.vcxproj`) mit MSBuild gebaut. Es braucht Visual Studio 2022 oder seine Build Tools mit „Desktop development with C++“ (und „C++ CMake tools for Windows“ für CMake). Studio zeigt die gebaute Datei oder jeden Fehler mit seiner Datei und Zeile; **Build-Ausgabe zeigen** hat den Rest.
2. **Ins Spiel legen** kopiert `.asi`-Mods als `bin64\<name>.asi` oder BSX-Plugins (die `bsx_plugin_query` exportieren) nach `bin64\BSX\plugins\<name>.dll` und sichert eine vorhandene Datei vorher. Schließ das Spiel vorher; alte Versionen mit anderem Dateinamen entfernst du selbst.
3. **Live-Log öffnen** folgt `CDAL\hooks.log`, während du testest.

Ein Mod, der anders gebaut wird (ein Skript, ein anderer Compiler), bekommt einen Fehler, der das sagt: Bau ihn wie immer.

### 5. Veröffentlichen

1. **Die Anmeldedatei**, aus deinem Quellcode ausgefüllt wie bei `cdal enroll --source` (aus dem Plan von Karte, solange der Quellcode noch kein `require()` hat). Prüf die Namen, markiere **Kern**-Funktionen und füge deine Nexus-Seite hinzu; [ENROLL.md](ENROLL.md) (deutsch) sagt, was dir die Anmeldung bringt.
2. **Status auf jedem Spiel-Build.** „Funktioniert weiter“, „einige Funktionen aus“ oder „kaputt“, genauso ermittelt wie auf der [Statusübersicht](ENROLL.md#was-der-status-bedeutet) (deutsch).
3. **Abschicken**: **Anmeldecode kopieren** für Discord, **Enroll a mod** nutzen oder `<key>.json` speichern. Dateifehler (etwa verbotene Zeichen) blockieren das Speichern bis zur Korrektur. Eine teilweise portierte Mod braucht zuerst ein Bestätigungshäkchen – mit fertigem Mod-Seitentext, sobald Funktionen deaktiviert sind.
4. **Im Spiel testen** (nur im erweiterten Modus). Die Schritte, mit einem Button zum Live-Log.
5. **Nach einem Spielupdate** (nur im erweiterten Modus). Was du und deine Spieler dann tun: du nichts, die Spieler `Update CDAL.cmd` ([GAME_UPDATES.md](GAME_UPDATES.md), deutsch).

## Tools

- **ID-Browser.** Durchsuche jede CDAL-ID nach Name, Wörtern aus ihrer Beschreibung oder Nummer: „apply stat delta“ findet `StatusComponent::ApplyStatDelta` zuerst. Filtere nach Art, Bereich oder „hat einen Wert auf meinem Spiel-Build“. Jede ID zeigt, was sie ist, die Register oder Argumente, ihren geprüften Prototyp, ihre Adresse und ihren Status auf jedem Build und ihre Signaturen. Kopier-Buttons geben den C++-Namen, den C-Namen, den Eintrag für `script.json` oder den kurzen `ids::`-Namen.
- **Live-Log.** Folgt `CDAL\hooks.log`, während du spielst: jeder Hook und Patch, sein Besitzer und seine Kette, Ablehnungen mit ihrem Grund, und Mods, die dieselbe Stelle ohne CDAL gehookt haben. **Was schiefging** erklärt jede Ablehnung in einfachen Worten, zum Beispiel einen Konflikt mit dem Patch eines anderen Mods oder eine ID ohne Adresse auf diesem Build, und verlinkt die ID im ID-Browser. Fahr mit der Maus über eine Zeile für dieselbe Erklärung. **Nur mein Mod** und **Nur Probleme** filtern die Liste. Wenn dein Mod sein eigenes Log neben das Spiel schreibt, zeigt Studio das auch.
  - Es liest nur die Zeilen, die seit dem letzten Blick dazugekommen sind, eine lange Sitzung kostet also nichts. Ein Log über 2 MB öffnet sich bei seinen letzten 2 MB.
  - Wenn das Spiel neu startet, beginnt das Log von vorn: Studio bemerkt es, leert die Liste und zählt den Neustart.
  - Die Liste folgt neuen Zeilen, solange du unten bist. Scroll nach oben zum Lesen, und **Zu den neuesten Zeilen** bringt dich zurück.
- **Lua-Scripter.** Bei selbst geschriebenen Skripten prüft Studio die [Fähigkeiten von API 10](../BSX_ABILITIES.md) und die dafür nötigen Freigaben. Erstelle Mods aus **Startvorlagen** (**Tweak-Paket (ohne Code)**, **Visual Flow**, Lua), **Funktionierenden Beispielen** (darunter [Crimson Frame](../../../bsx/lua/cookbook/crimson_frame/README.md)), **Eigenen Funktionen** (modulare Pakete + **Helper Kit**) oder **AI Assist**, bearbeite `BSX/scripts/` in CodeMirror 6 (`Strg+S` speichert in allen Modi, Hervorhebung, Vervollständigung, Hover, Diagnose), durchsuche die **Voll-API** (**Im Spiel**, **Vorschau**, **Bekanntes Problem**, samt `bsx.i18n`/Interaktionsereignissen), **Rezepte** und **Anleitung**, nutze `tweaks.json` v6 (**Tweaks** + **Live-Vorschau**) oder `flow.json` (**Visual Flow**, 2D-HUD-Canvas, Kamera-/HUD-/Blut-/Physik-Aktionen, Live-Auswahl -> `main.lua`, API 9; überschreibt keine handgeschriebene `main.lua`), verwalte Skripte (**Import .zip**, **Aktivieren**/**Deaktivieren**, **Freigeben**/**Widerrufen**, **Spiel starten**), **Hot-Reload**, **Spielkonsole** (`[Lua] DevMode=1`), **VS Code**, Offline-Tests (`bsx-lua-run --mock-world`) und **Export .zip** (`bin64/BSX/scripts/…`, `INSTALL.txt`, Nexus-Text).
- **Inspektor.** Bei aktivem `[Lua] DevMode=1` (hier per 1-Klick aktivierbar; `[Lua] SnapshotProvider=1` ist standardmäßig an, und schreibgeschützt über MCP `inspect_game` / `search_items` verfügbar) prüfst du Live-Spielerstatus, **UI-Status** (`world_map_open`, `main_menu_open`, `menu_open`), XYZ-Koordinaten, nahe Akteure (`SnapshotProvider=1`), den Live-**Ereignis-Spion**, blätterbare Suchen in allen Live-**Tabellen** (`items`, `recipes`, **Wwise-Audio**, **Beobachtetes Audio** usw., `-> Tweak` / `-> Flow`), gemeinsame `game.hooks`-Überschreibungen (`BSX/lua_overrides.ini`) sowie C++-`.asi`-Überschneidungen (`CDAL/hooks.log`).
- **Letzter Spielstart.** Liest `CDAL\session.json`, archivierte Läufe in `CDAL\runs\*`, Absturz-, Hänger- und Beendigungshinweise (mit kopierbaren `Signature:`-Zeilen und Verdächtigen), deaktivierte Funktionen (mit `error_code`-Kennzeichnung), gehookte Module, doppelte ASIs, fremde Hooks, archivierte Binärdateien und Auszüge aus `hooks.log` / `bsx.log` lokal aus `bin64` und kopiert eine Klartext-Zusammenfassung.
- **Einstellungen.** Erweiterter Modus, die Sprache ([TRANSLATING.md](../../maintainers/TRANSLATING.md)), Spiel- und SDK-Ordner, dein Name für neue Projekte, ID-Katalog, Design, **App-Größe** (`75%–125%`), **Schriftgröße**, **MCP-Konfiguration kopieren** und Studio-Log.

### Tastatur

| Tasten | Geht zu |
|---|---|
| Strg+1 bis Strg+5 | Die fünf Schritte (Strg+1 bis Strg+3 im einfachen Modus: Portieren, Prüfen, Anmelden) |
| Strg+K | ID-Browser, mit dem Suchfeld bereit (erweiterter Modus) |
| Strg+L | Live-Log (erweiterter Modus) |
| `Ctrl+-` / `Ctrl+=` / `Ctrl+0` | Oberfläche verkleinern, vergrößern oder zurücksetzen |

Studio merkt sich Größe und Position des Fensters.

## Wenn etwas schiefgeht

Studio sagt, was fehlgeschlagen ist und was als Nächstes zu tun ist, auf dem Bildschirm, wo es passiert ist. Dahinter:

- **Ein schwarzes Fenster öffnet und schließt sich sofort.** Du hast `tools\cdal-studio.exe` aus dem SDK gestartet. Das ist Studios [Kommandozeile](#die-kommandozeile), nicht die App. Installiere die App aus `CDAL-Studio-<version>-setup.exe` ([Installieren](#installieren)) und starte **CDAL Studio** aus dem Startmenü. Seit 0.7.5 öffnet ein Doppelklick auf `cdal-studio.exe` die installierte App oder erklärt das und wartet auf Enter.
- **Das Studio-Log.** Studio schreibt alles, was es tut, und jeden Fehler mit seinem Grund nach `studio.log`. Unter Windows liegt es in `%LOCALAPPDATA%\dev.cdal.studio\logs\`. **Einstellungen > Studio-Log** zeigt sein Ende und hat **Ordner öffnen**. Wenn Studio selbst abstürzt, hat das Log eine `PANIC`-Zeile, die sagt, wo.
- **Einen Fehler melden.** **Einstellungen > Fehlerbericht erstellen**, dann **Bericht kopieren**. Der Bericht enthält die Studio-Version, den Spiel-Build, den Katalog, die Einrichtungsprüfungen und das Ende des Studio-Logs, wobei dein Benutzerordner durch `%USERPROFILE%` ersetzt ist. Füg ihn in ein GitHub-Issue oder auf dem Discord-Server ein.
- **„Holds more than 60000 files and folders“.** Du hast ein Laufwerk oder deinen ganzen Benutzerordner gewählt. Wähle den Ordner mit dem eigenen Quellcode des Mods.
- **Keine Muster gefunden.** Der Scan hat keine Bytemuster, Adressen oder Hooks gefunden. Prüf, dass du den Quellcode-Ordner gewählt hast, nicht den Ordner mit der gebauten `.asi`. Wenn du nur die `.asi` hast, findet das [ID-Anfrage-Tool](../REQUEST_IDS.md) die Adressen, die sie nutzt, indem es sie im Spiel laufen lässt.
- **„Studio ist hier auf einen Fehler gestoßen“.** Etwas in Studio ist fehlgeschlagen. Das Fenster funktioniert weiter; die Details stehen im Studio-Log. Erstelle einen Fehlerbericht (oben) und schick ihn.
- **„Studio's settings were damaged“.** Studio konnte `settings.json` nicht lesen, hat sie als `settings.json.bad` aufbewahrt und mit Standardwerten gestartet. Wähle die Spiel- und SDK-Ordner in Einrichtung erneut, falls sie nicht gefunden werden.
- **Studio sieht nach „Mit meinem KI-Agenten portieren“ noch beschäftigt aus.** Ist es nicht: Der Agent arbeitet in seinem eigenen Fenster **CDAL port** ([Als Nächstes: portieren](#als-nächstes-portieren)).
- **Studio zeigt einen älteren Spiel-Build als erwartet.** Steam hat das Spielupdate noch nicht installiert: Lass es fertig werden und wechsle dann zurück zu Studio. Wenn Einrichtung einen Ordner nennt, aus dem du nicht spielst, wähle dein `bin64` mit **Spielordner…**.
- **Status wirken nach einem CDAL-Update veraltet.** Drück **Einstellungen > ID-Katalog > Von GitHub aktualisieren** ([Studios ID-Liste](#1-einrichtung)), oder dort **Aus einem Ordner laden…** für ein neues SDK oder einen Checkout des Repositorys. Wenn ein so geladener Katalog später verschoben oder beschädigt wird, sagt Studio es beim Start und nutzt seinen eingebauten.

Deine Einstellungen liegen in `%APPDATA%\dev.cdal.studio\settings.json`. Lösch diese Datei, um von vorn zu beginnen.

### Das SDK ins Spiel entpackt

Einrichtung warnt **CDAL-SDK-Dateien im Spiel**, wenn `bin64` das `include\cdal\cdal.hpp` oder `lib\cdal.dll` des SDK enthält. So behebst du es:

1. Schließ das Spiel.
2. Entpacke `CDAL-SDK-<version>.zip` erneut in einen eigenen Ordner, etwa `C:\CDAL-SDK`, und wähle ihn in Studio (**SDK-Ordner…** in Einrichtung oder in den Einstellungen).
3. Lösch aus `bin64`, was nur das SDK hat: die Ordner `include`, `lib`, `docs`, `python`, `db`, `tools` und `examples` und die Dateien `README.md`, `CHANGELOG.md`, `AGENTS.md`, `CLAUDE.md`, `CONTRIBUTING.md`, `llms.txt`, `LICENSE` und `THIRD_PARTY_NOTICES.md`. Behalte `cdal.dll` und den Ordner `CDAL` und die Lizenzdateien in `CDAL`.
4. Wenn du BSX nutzt: Der Ordner `bsx` des SDK ist im Ordner `BSX` des Spiels gelandet. Lösch `bin64\BSX` und `bin64\BSX.asi` und entpacke dann `CDAL-BSX-<version>.zip` erneut nach `bin64`. Deine eigenen BSX-Plugins und -Skripte liegen in `BSX\plugins` und `BSX\scripts`: Kopier sie vorher heraus.
5. Studio im Spiel installiert (**CDAL Studio im Spielordner**): Führe `uninstall.exe` in diesem Ordner aus, dann das Setup erneut, und behalte seinen Ordner.

## Die Kommandozeile

`cdal-studio` führt dieselben Prüfungen ohne Fenster aus. Das SDK-Zip enthält es als `tools\cdal-studio.exe` (ab 0.7.1). Oder bau es mit `cargo build --release -p cdal-studio-cli` im Wurzelordner des Repositorys; es ist dann `target/release/cdal-studio.exe`.

Führe es in einem Terminal aus: Öffne im Datei-Explorer den Ordner `tools` des SDK, klick in die Adressleiste, tipp `cmd` und drück Enter, dann tipp einen der Befehle unten. Ein Doppelklick auf `cdal-studio.exe` führt keinen Befehl aus: Er öffnet die installierte Studio-App oder erklärt, wo du sie bekommst, und wartet auf Enter. Wenn du es aus dem Explorer mit einem Befehl startest (eine Verknüpfung oder ein darauf gezogener Ordner), wartet es am Ende auf Enter, damit du das Ergebnis lesen kannst. Es wartet nie, wenn seine Ein- oder Ausgabe umgeleitet ist, damit Skripte und KI-Agenten nicht aufgehalten werden.

```
cdal-studio doctor                         find the game and check CDAL, its data, the ASI loader and BSX
cdal-studio status                         was installiert ist, was es Neues gibt und was als Nächstes zu tun ist
cdal-studio install --bsx --loader         CDAL, BSX und einen ASI-Loader installieren oder aktualisieren (--bsx, --loader optional)
cdal-studio uninstall --yes                CDAL und BSX entfernen; Skripte, Einstellungen, andere Mods und der Loader bleiben
cdal-studio uninstall --bsx-only --yes     nur BSX und Lua entfernen; CDAL bleibt
cdal-studio ids apply stat delta           search the IDs; an ID number shows that ID in full
cdal-studio scan <mod source> -o scan.md   the port scan (same report as port-scan)
cdal-studio plan <mod source> --name "My Mod" --sdk <SDK folder> -o <folder>   (--part core.asi=<its source>)
cdal-studio setup <mod source> --name "My Mod" --sdk <SDK folder>   "Set it up for me": the copy, set up, and what's left
cdal-studio todo <copy>                    what's left to port in that copy; exit 1 while items are open
cdal-studio check <mod source>             the "Done means" checks, the verdict and what's left; exit 1 on a failure
cdal-studio build <mod source> --install   build it (Release, x64) and copy the .asi into the game's bin64
cdal-studio new cpp --name "My Mod" --sdk <SDK folder>
cdal-studio enroll [--source] <mod source> --name "My Mod" --author me -o my-mod.json   (--code, --pinned-addresses, --bsx-plugin, --public-ids)
cdal-studio inspect MyMod.asi              a built mod: its patterns and their IDs, hook library, source links
cdal-studio fetch <GitHub link> --dir <folder>   download a mod's source; prints the folder to port
cdal-studio hooks --owner "My Mod"         read CDAL\hooks.log, with what to do under each refusal
cdal-studio last-run [--game <bin64>] [--run <id>]   read the latest or archived CDAL session, notes, off features and logs
cdal-studio bsx-config --set Lua.DevMode=1             read or update BSX, BSX Lua and Overlay INI switches
cdal-studio mcp [--game <bin64>] [--sdk <folder>] [--allow-deploy]   Model Context Protocol stdio server
```

Häng `--json` an jeden Befehl für eine JSON-Ausgabe, und `--catalog <folder>`, um ein neueres `docs/reference/ids.json` zu nutzen. Das JSON einer ID nennt auch `why_none` je Build. `cdal-studio help` listet jede Option.

## Für Maintainer

- Der Rust-Workspace liegt im Wurzelordner des Repositorys ([studio/README.md](../../../studio/README.md) listet seine Teile): `studio/core` (die Prüfungen, geteilt von App und Kommandozeile), `studio/cli` und `studio/app/src-tauri`. Die Oberfläche ist Svelte 5 in `studio/app/src`.
- `studio/core` bettet beim Bauen `docs/reference/ids.json` ein. Bau Studio neu, nachdem `python -m cdal_tools gen` den Katalog geändert hat.
- Der Port-Scan ist eine Kopie von `python/cdal_tools/port_scan.py`, und die Anmelderegeln sind eine Kopie von `python/cdal_tools/mods.py`. Wenn sich eine der beiden Python-Dateien ändert, ändere auch die Rust-Kopie und führe dann `cargo test --workspace` und `python -m pytest python/tests/test_studio_parity.py` aus (es vergleicht beide Scans an den Beispielen und wird übersprungen, wenn `cdal-studio` nicht gebaut ist).
- Vor einem Pull Request: `cargo test --workspace`, und in `studio/app` `npm run check` und `npm run build`.
