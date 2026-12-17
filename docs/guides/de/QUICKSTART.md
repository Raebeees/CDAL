<!-- translated from QUICKSTART.md#players @ d2f43f82 -->
# Schnellstart: Spieler

> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die [englische Fassung](../QUICKSTART.md#players); melde Fehler in #help auf dem CDAL-Discord. Sie übersetzt nur den Teil für Spieler; der Teil für Plugin-Autoren ist [auf Englisch](../QUICKSTART.md#plugin-authors).

CDAL ist eine gemeinsame Adressbibliothek für Mods von Crimson Desert. Jede Stelle in `CrimsonDesert.exe`, die Mods brauchen, hat eine feste Nummer, ihre **ID**; ein Mod fragt nach der ID und bekommt die Adresse für die laufende Spielversion.

## Bevor du anfängst

Du brauchst:

1. **Ultimate ASI Loader** im Ordner `bin64` des Spiels (seine `winmm.dll`), derselbe Loader, den die meisten `.asi`-Mods verlangen. Eine `.asi`-Datei ist ein Mod in DLL-Form, den dieser Loader mit dem Spiel startet.
2. **Einen Mod, der CDAL nutzt.** Allein tut CDAL nichts.

## CDAL installieren

1. Lade `CDAL-<version>.zip` von den [Releases](https://github.com/cdal-dev/CDAL/releases) (oder von Nexus Mods) herunter.
2. Entpacke es in den Ordner mit `CrimsonDesert.exe`. Auf Steam ist das `steamapps/common/Crimson Desert/bin64`. Du bekommst `cdal.dll` und einen Ordner `CDAL/` neben der ausführbaren Datei.
3. Das ist alles. Mods, die CDAL nutzen, finden es selbst, und Mods, die es nicht nutzen, sind nicht betroffen.

Installier CDAL von Hand, einmal für alle deine Mods. Installier nie eine zweite `cdal.dll` aus dem Zip eines Mods; es darf nur eine pro Spielordner geben.

Um zu prüfen, ob es funktioniert, starte das Spiel mit einem Mod, der über CDAL hookt (ein **Hook** leitet eine Spielfunktion auf den Code des Mods um). `bin64\CDAL\hooks.log` listet jeden über CDAL gesetzten Hook, welchem Mod er gehört und jeden anderen Hook an derselben Adresse.

Um CDAL und BSX zu entfernen, schließ das Spiel, öffne `bin64`, tipp `powershell` in die Adressleiste, drück Enter und führ `& '.\CDAL\Update CDAL.cmd' -UninstallCdal` aus. Mods, die sie brauchen, laden dann nicht mehr. Der ASI-Loader, andere Mods und deine BSX-Skripte und -Einstellungen bleiben; mit `-DeleteUserFiles` löschst du auch diese Skripte und Einstellungen. Um nur BSX zu entfernen und CDAL zu behalten, nimm stattdessen `-UninstallBsx`. [CDAL Studio](STUDIO.md#spieleransicht) macht beides mit Buttons. Lösch die Ordner nicht von Hand: Andere Mods können Dateien darin haben.

## Nach einem Spielupdate

Kurz: Du startest ein Tool, und Mods auf CDAL brauchen kein Update. [Was passiert, wenn das Spiel aktualisiert wird](GAME_UPDATES.md) erklärt, was Spieler und was Mod-Autoren tun.

Mods, die CDAL nutzen, laufen weiter, mit höchstens einzelnen abgeschalteten Funktionen, bis die neuen Adressen da sind. Um sie zu bekommen:

1. Schließ das Spiel.
2. Doppelklick auf `Update CDAL.cmd` in `bin64\CDAL`. Wenn Windows „Der Computer wurde durch Windows geschützt“ sagt, klick auf **Weitere Informationen** und dann **Trotzdem ausführen**.
3. Es findet das Spiel, lädt die CDAL-Daten für deine Spielversion herunter (`CDAL-data-<build>.zip` von der Seite der [Releases](https://github.com/cdal-dev/CDAL/releases)), prüft sie und legt sie in `bin64\CDAL`. Sonst ändert es nichts.
4. Wenn ein neueres CDAL-Release da ist, fragt es `Install CDAL v<version> now?`. Tipp `Y` und drück Enter, um es zu installieren, oder drück nur Enter, um es zu überspringen.

Starte es erneut, wann immer die Seite eines Mods nach neueren CDAL-Daten fragt: Dasselbe Zip wird aufgefrischt, wenn Mods neue IDs bekommen.

### Ein neueres CDAL-Release installieren

`Update CDAL.cmd` vergleicht die Version deiner `cdal.dll` mit dem neuesten Release (ohne `cdal.dll` bietet es an, das neueste Release zu installieren). Wenn deine die neueste ist, sagt es `CDAL v<version> is installed, the newest release.` Stammt dein BSX nicht aus diesem Release, bietet es an, es zu aktualisieren. Wenn du bei einem neueren mit `Y` antwortest, tut es Folgendes:

1. Es lädt die `CDAL-<version>.zip` dieses Releases herunter, und auch `CDAL-BSX-<version>.zip`, wenn du BSX hast (`cdal.dll` und `BSX.asi` müssen aus demselben Release stammen), und prüft beide gegen ihre SHA-256 auf GitHub;
2. es kopiert deine alten `cdal.dll`, `BSX.asi`, `BSX.Lua.dll` und `BSX.Overlay.dll` nach `bin64\CDAL\backup\<old version>`, damit du durch Zurückkopieren zurückkehren kannst;
3. es installiert die neuen Dateien. Es behält deine `BSX\bsx.ini`, `BSX\plugins\BSX.Overlay.dll.ini` und die CDAL-Daten, die dieses Tool installiert hat und die mindestens so neu sind wie die des Releases.

Ein neueres Release brauchst du nur, wenn die Seite eines Mods danach fragt, zum Beispiel „Requires CDAL 0.7“. Es zu überspringen ist in Ordnung. Automatische Updates installieren nie ein Release: Sie zeigen nur eine Benachrichtigung, dass eines da ist.

Das `Update CDAL.cmd` aus CDAL 0.7.0 oder älter kann kein Release installieren: Es sagt nur, dass eines da ist. Um von 0.7.0 auf ein neueres Release zu kommen, installier dieses Release einmal von Hand (entpacke seine `CDAL-<version>.zip` und, wenn du BSX hast, `CDAL-BSX-<version>.zip` in `bin64` und ersetze die alten Dateien). Ab dann fragt `Update CDAL.cmd` nach Releases und installiert sie selbst.

### Wenn es noch keine Daten für deine Spielversion gibt

Nach einem Update fragt `Update CDAL.cmd` den [Hub](https://cdal-dev.github.io/status/) nach dem Stand der Veröffentlichung.

| Es sagt | Was es bedeutet |
|---|---|
| "CDAL data is being checked ..." | CDAL prüft die neuen Daten. |
| "CDAL data is being published ..." | Die ZIP-Datei und der Katalog werden veröffentlicht. |
| "CDAL download verification failed ..." | Die Prüfung eines Downloads ist fehlgeschlagen. Versuch es später erneut. |
| "CDAL download status unknown ..." | Das Programm kann die Veröffentlichung nicht bestätigen. Versuch es später erneut. |

Deine Mods können mit einzelnen abgeschalteten Funktionen weiterlaufen. Im Discord-Kanal `#updates` findest du den Link zur Veröffentlichung auf GitHub. Wenn `Update CDAL.cmd` den Download nicht verifizieren kann, versuch es später noch einmal.

### Automatische Updates

Um `Update CDAL.cmd` nicht selbst starten zu müssen, schalte einmal automatische Updates ein:

1. Doppelklick auf `Keep CDAL updated.cmd` in `bin64\CDAL`. Es braucht keine Administratorrechte.
2. Ab dann prüft CDAL alle zwei Stunden, während du bei Windows angemeldet bist, ob es neue Daten für deine Spielversion gibt, und installiert sie. Es aktualisiert nie, während das Spiel läuft, und ändert nie `cdal.dll`.
3. Du bekommst eine Windows-Benachrichtigung, wenn es neue Daten installiert hat, und einmal pro Spielversion, wenn es noch keine gibt. Es verspricht nicht, wann die Daten kommen. Sein Log ist `bin64\CDAL\auto-update.log`.
4. Zum Abschalten doppelklick erneut auf `Keep CDAL updated.cmd` und tipp `Y`. Oder lösch die Aufgabe **CDAL data update** in der Windows-Aufgabenplanung.

## BSX (Public Alpha)

BSX (`0.7.2`, Public Alpha) ist ein Plugin-Loader und eine Lua-Skript-Laufzeit auf Basis von CDAL. Installier es nur, wenn ein Mod oder Skript danach fragt. (`BSX.Overlay.dll` ist experimentell und standardmäßig deaktiviert.)

1. Öffne **dasselbe Release**, aus dem deine `cdal.dll` stammt, und lade dort `CDAL-BSX-<version>.zip` herunter. Die `<version>` muss zu deiner `CDAL-<version>.zip` passen.
2. Entpacke es in `bin64`. Du bekommst `BSX.asi` und einen Ordner `BSX/` (`BSX.Overlay.dll` ist enthalten und in `BSX/plugins/BSX.Overlay.dll.ini` standardmäßig deaktiviert).
3. Leg BSX-Plugins in `BSX/plugins` und BSX-Lua-Skripte in `BSX/scripts`, wie es die Seite jedes Mods sagt.
4. Starte das Spiel einmal und öffne `bin64\BSX\bsx.log`. Es zeigt den Start von BSX und jedes Plugin, das es geladen oder abgeschaltet hat, mit Grund.

Installier `cdal.dll` und `BSX.asi` aus demselben Release. Eine neuere `BSX.asi` braucht die passende `cdal.dll`: Mit einer älteren `cdal.dll` lädt Windows `BSX.asi` und seine Plugins nicht, und BSX protokolliert nichts. Gar keine `bsx.log` heißt, dass BSX nicht geladen wurde: Prüf zuerst den ASI-Loader, dann, ob beide Dateien aus einem Release stammen. Mehr im [BSX-Guide](../../../bsx/README.md#installing) und im [BSX-Lua-Guide](../../../bsx/lua/README.md).

## Etwas stimmt nicht?

Doppelklick auf `Collect report.cmd` in `bin64\CDAL`. Es zippt die nötigen Logs und öffnet das Fehlerberichtsformular mit dem meisten schon ausgefüllt. Die Schritte stehen in [REPORTING.md](../REPORTING.md).

Wenn das Spiel abgestürzt ist, während CDAL darin aktiv war, hat CDAL eine Absturznotiz in `bin64\CDAL` hinterlassen, namens `crash-<date>-<time>-<number>.txt`. Sie sagt, wo das Spiel abgestürzt ist, welche Mods auf dem abgestürzten Codepfad lagen, und listet jeden Hook und Patch mit den wahrscheinlichen Verdächtigen, markiert mit `<<`. Sie kann auf Verdächtige zeigen, aber nicht beweisen, wer den Absturz verursacht hat. Das Bericht-Tool fügt sie bei. CDAL behält die 5 neuesten Notizen. Um sie abzuschalten, erstelle eine leere Datei namens `crash-notes.off` in `bin64\CDAL`.

## Wenn dein Antivirus CDAL meldet

`cdal.dll` und `BSX.asi` laden sich ins Spiel und ändern seinen Code im Speicher, wie jeder Hooking-Mod. Manche Virenscanner melden jede Datei, die das tut, also ist eine Warnung zu ihnen meist ein Fehlalarm. Prüf die Datei, bevor du ihr vertraust:

1. Öffne `bin64` im Datei-Explorer, tipp `powershell` in die Adressleiste und drück Enter.
2. Führe `Get-FileHash cdal.dll` (oder `Get-FileHash BSX.asi`) aus.
3. Öffne das installierte Release auf der Seite der [Releases](https://github.com/cdal-dev/CDAL/releases). Seine Notes enden mit einer **SHA-256**-Liste (auch in `SHA256SUMS.txt` dort). Vergleiche den `Hash`, den PowerShell ausgegeben hat, mit der Zeile dieser Datei. Groß- oder Kleinschreibung spielt keine Rolle.
4. **Sie stimmen überein:** Die Datei ist die, die CDAL veröffentlicht hat. Stell sie wieder her und erlaube nur diese Datei: in der Windows-Sicherheit unter **Viren- & Bedrohungsschutz**, **Schutzverlauf**, den Eintrag öffnen, **Aktionen**, **Wiederherstellen**. Andere Virenscanner haben dasselbe in ihrer Quarantäne. Schalte den Virenscanner nicht ab und schließ nicht den ganzen Spielordner aus.
5. **Sie stimmen nicht überein:** Lösch die Datei und lade CDAL erneut herunter, nur von der Release-Seite.

Sag uns in beiden Fällen, welcher Virenscanner welche Datei gemeldet hat (das Fehlerberichtsformular oder Discord), damit es dem Hersteller als Fehlalarm gemeldet werden kann. Microsoft nimmt solche Meldungen unter [microsoft.com/wdsi/filesubmission](https://www.microsoft.com/wdsi/filesubmission) an.
