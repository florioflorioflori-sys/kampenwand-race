# Downhill Kampenwand – Unreal Engine 5

Eine Oischi Production.

Mountainbike-Rennen von der Bergstation der Kampenwandbahn (1437 m) hinunter nach Aschau (624 m)
gegen fünf KI-Fahrer. Gelände, Strecke, Sprünge und Gondelbahn kommen aus den echten Geodaten.

## Was drin ist

| Bereich | Umsetzung |
|---|---|
| Gelände | 4 × 4 km Kampenwand-Heightmap als UE-Landscape (2017 × 2017 Punkte, ~2 m Raster), Trail ins Gelände eingearbeitet |
| Strecke | 2,8 km Downhill-Linie als Spline, rot-weißes Absperrband, 11 Holz-Kicker, Start- und Zielbogen |
| Bike-Physik | Chaos-Starrkörper (92 kg), Gabel + Dämpfer je 200 mm mit Progression und Durchschlagpuffer, Reifen mit Schlupf und Reibungskreis, Roll- und Luftwiderstand, Schräglage aus Tempo und Kurvenradius |
| Fahrer | Hüfte als Masse-Feder-System: Beine strecken sich in der Luft und federn Landungen sichtbar ab, angetrieben von den echten Beschleunigungen des Rahmens. Beine/Arme per IK an Pedalen und Lenker, Kurbel dreht beim Treten |
| Luft | Vor/zurück lehnen, Whip, Airtime- und 360-Anzeige, Stürze bei harter/querer Landung oder Baumkontakt |
| Gondelbahn | Kampenwandbahn mit Berg-/Talstation, 10 Stützen und umlaufenden Kabinen. Die Stützen sind so berechnet, dass das durchhängende Seil überall mindestens 12 m über dem Gelände bleibt – keine Kabine fährt mehr in die Wand |
| Welt | ~45 000 Bäume (Fichten bis zur Waldgrenze, Buchen im Tal), Sonne, Himmel, Wolken, Nebel mit Lumen-Licht, Gämsen im oberen Teil abseits der Zuschauer |
| Publikum | Doppelt so viele Zuschauer wie zuvor. Sie drehen sich zu den Fahrern und jubeln, wenn einer vorbeikommt. Jeder achte trägt eine Regenhaut, jeder achte einen Regenschirm, viele filmen mit dem Handy. Filmer auf der Fahrbahn springen erst im letzten Moment weg, jeder auf seine Art |
| Werbung | Banden entlang der Strecke (ARD, ZDF, BR, ORF 1, ProSieben, SAT.1, RTL, Veranstalter, Region), fest verankert und außerhalb der Fahrbahn |
| Ziel | Betreuer, Reporter mit Kamera auf Stativ, Podest mit Rückwand |
| Rennen | Vorspann „Oischi Production präsentiert Downhill Kampenwand“, Countdown, Zeitnahme, Platzierung, Höhenprofil mit allen Fahrern, Ergebnisliste, Siegerehrung der ersten Drei auf dem Podest |
| Zusammenfassung | Nach der Siegerehrung (oder mit `Z`) laufen die Szenen des Spielers noch einmal aus 16 Kamerapositionen: alle Sprünge und weitere Stellen, abwechselnd Streckenrand, Kran, Tele von vorn und schräg von hinten |
| Wind | Stämme biegen sich dezent, die Kronen wandern passend mit (Material `M_Kampenwand_Farbe`) |
| Ton | Komplett synthetisch zur Laufzeit erzeugt: Musik passend zur Spielphase, Fahrtwind, Reifen, Landungen, Publikum, Countdown |

Fahrer, Zuschauer, Laufräder und Bäume sind eigene Modelle aus `Content/KampenwandData/meshes.bin`, die das Spiel beim Start lädt.
Erzeugt werden sie von `../Tools/make_ue_meshes.py`, fremde Assets sind nicht nötig. Rahmen, Gämsen, Gondeln und Gebäude bestehen noch aus Grundformen.

## Spielen ohne Editor

Das gepackte Spiel startet per Doppelklick auf `KampenwandRace.exe`. Es braucht weder den Unreal Editor
noch ein von Hand gebautes Level: Das Gelände entsteht beim Start aus `Content/KampenwandData/heightmap_2017.r16`.
`Esc` beendet das Spiel.

## Im Editor öffnen (Windows)

Voraussetzung: **Unreal Engine 5.9** und **Visual Studio 2022 ab 17.14** mit den C++-Workloads.

1. Doppelklick auf `KampenwandRace.uproject`, bei „Module fehlen … neu erstellen?“ auf **Ja**.
2. `Alt+P` (grüner Play-Knopf). Das Projekt startet in einem leeren Level und baut Gelände, Strecke, Wald,
   Gondelbahn, Publikum, Licht und Himmel selbst.

Das Geländematerial `/Game/Kampenwand/M_Kampenwand_Gelaende` erzeugt `Content/Python/kampenwand_setup.py`
(*Werkzeuge → Python-Skript ausführen…* oder per Kommandozeile mit `-run=pythonscript`). Fehlt es, ist das Gelände einfarbig grün. Dasselbe Skript erzeugt `M_Kampenwand_Farbe` für alle farbigen Teile samt Windbewegung der Bäume.

Wer lieber mit einer echten Landscape arbeitet: Heightmap `RawData/Kampenwand_Heightmap_2017.png` importieren
(Position **X −200000, Y −200000, Z 50040,3**, Skalierung **198,4127 / 198,4127 / 194,2981**). Liegt eine Landscape im Level,
benutzt das Spiel sie und baut kein eigenes Gelände.

## Packen

`RunUAT.bat BuildCookRun -project=…\KampenwandRace.uproject -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory=…`

## Steuerung

| Aktion | Tastatur | Gamepad |
|---|---|---|
| Treten / in der Luft nach vorn lehnen | W / ↑ | RT / Stick hoch |
| Bremsen / in der Luft zurücklehnen | S / ↓ | LT / Stick runter |
| Lenken / in der Luft whippen | A D / ← → | linker Stick |
| Tief gehen, loslassen = abdrücken (Bunny-Hop, Pop am Kicker) | Leertaste | A |
| Zurück auf die Strecke | R | Y |
| Kamera (Verfolger / Helm) | C | B |
| Musik an/aus | M | – |
| Zusammenfassung (während der Siegerehrung) | Z | – |
| Vorspann überspringen | Leertaste | A |
| Neues Rennen | Enter | Start |
| Spiel beenden | Esc | – |

## Aufbau

```
KampenwandRace/
  KampenwandRace.uproject
  Config/                     Lumen, Virtual Shadow Maps, DX12, GameMode
  Content/KampenwandData/     world.json: Strecke, Sprünge, Gondelstützen, Bäume, Zuschauer
  Content/Movies/             OISCHI_Intro.mp4 (läuft als Startfilm im gepackten Spiel)
  Content/Python/             kampenwand_setup.py (Editor-Skript)
  RawData/                    Heightmap + Trail-Maske für den Import
  Source/KampenwandRace/
    KWBike         Fahrphysik, Federung, Reifen, Fahrer-Masse-Feder, IK, KI
    KWTrack        Spline, Absperrband, Kicker, Start/Ziel
    KWGondolaLift  Kampenwandbahn mit Stützen und Kabinen
    KWTerrain      Gelände zur Laufzeit aus der Höhenkarte
    KWForest       Wald
    KWCrowd        Zuschauer, Filmer, Gämsen, Zielbereich, Podest, Siegerehrung
    KWSound        Musik und Geräusche (synthetisch)
    KWGameMode     Weltaufbau, Start, Zeitnahme, Platzierungen
    KWHUD          Anzeige
    KWPlayerController  Tastatur/Gamepad
../Tools/prepare_ue_data.py   erzeugt world.json und die Heightmap aus ../geodata
../Tools/make_ue_meshes.py    erzeugt meshes.bin (braucht numpy, scikit-image, fast_simplification)
```

Die Daten neu erzeugen (z. B. wenn DGM1 Bayern als bessere Heightmap vorliegt):
`python Tools/prepare_ue_data.py` (braucht `numpy` und `Pillow`). Die neuen Import-Werte stehen danach in der Ausgabe
und in `world.json` unter `landscape`.

## Bekannte Grenzen

- Geländedaten sind noch die groben AWS-Terrain-Tiles (Gipfel ~1600 statt 1669 m). Mit DGM1 Bayern (1 m) wird es deutlich genauer.
- Die Lage der Gondelbahn-Stationen ist aus Start und Ziel der Strecke abgeleitet, nicht vermessen.
- Die Modelle aus `meshes.bin` sind noch nicht in Unreal getestet (Stand: nur in der Vorschau geprüft).
