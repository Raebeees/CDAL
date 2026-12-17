<!-- translated from ENROLL.md @ 23f3a30e -->
# Einen Mod anmelden: sein Status nach jedem Spielupdate

> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die [englische Fassung](../ENROLL.md); melde Fehler in #porting-help auf dem CDAL-Discord.

Mit der Anmeldung sagst du CDAL, welche IDs jede Funktion deines Mods braucht. Nach jedem Spielupdate ermittelt CDAL dann, ob dein Mod weiter funktioniert, Funktionen verliert oder kaputtgeht, und zeigt es in #mod-status auf dem CDAL-Discord-Server, auf [CDAL & BSX Hub](https://cdal-dev.github.io/status/) und in [mods.md](../../reference/mods.md). Die Anmeldung ändert nicht, wie dein Mod läuft, und nach einem Spielupdate braucht ein Mod auf CDAL nichts von dir ([was passiert, wenn das Spiel aktualisiert wird](GAME_UPDATES.md)).

## Deinen Mod anmelden

1. Öffne deinen Port in CDAL Studio und klick auf **Anmelden**. Studio liest jeden `require()`-Aufruf in deinem Quellcode als eine Funktion.
2. Prüf den Mod-Namen und deinen Namen, so wie Spieler sie kennen. Gib jeder Funktion einen Namen, den Spieler kennen („Halber Schaden“, nicht `InstallHalfDamage`), und hak **Kern** bei einer Funktion an, ohne die der Mod sinnlos ist.
3. Klick auf **Anmeldecode kopieren und Discord öffnen**. Klick in #mod-status auf **Enroll my mod**, füg den Code ein und schick ihn ab. Kein GitHub-Account, kein Python und keine Benutzer-ID nötig: Der Bot trägt deine Discord-ID ein, wenn du eine Nachricht möchtest, sobald sich der Status deines Mods ändert.

Das Staff gibt sie weiter, und du hörst von uns, wenn dein Mod aufgenommen ist. Studios Link **nutze das GitHub-Formular** ist der andere Weg.

**Ohne Studio** führst du dies im Ordner des SDK aus und fügst die Ausgabe in dasselbe Discord-Formular ein:

```
tools\cdal-studio.exe enroll <your mod's source> --name "My Mod" --author myname --code
```

Melde ihn neu an, wenn eine Funktion andere IDs zu nutzen beginnt. Jedes Feld der Datei, der Python-Befehl, BSX-Lua-Skripte und die optionale Discord-Erwähnung stehen in [der Anmelde-Referenz](../../reference/ENROLLMENT.md) (auf Englisch).

## Was der Status bedeutet

| | Status | Bedeutet |
|---|---|---|
| ✅ | funktioniert weiter | Jede Funktion ist an. |
| ⚠️ | teilweise | Einige Funktionen sind aus. Der Rest des Mods funktioniert. |
| ❌ | kaputt | Eine **Kern**-Funktion ist aus, oder mehr als die Hälfte der Funktionen. |
| ⏳ | warte auf BSX-Prüfung | BSX-Plugin oder BSX-Lua-Skript, dessen CDAL-IDs gefunden wurden, und das noch auf die Bestätigung (`bsx_checked`) für diesen Build wartet. |
| ❔ | kein Ergebnis | CDAL hat noch keine Daten für diesen Spiel-Build. |

Der Status zählt nur CDAL-IDs, aus CDALs eigener Prüfung des Spiels. Adressen in deinem eigenen [Adresspaket](../PACKS.md), geänderte Spieldatendateien und Strukturlayouts musst du nach einem Spielupdate selbst prüfen.
