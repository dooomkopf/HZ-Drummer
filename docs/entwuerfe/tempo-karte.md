# Tempo-Karte (Bauplan, Stand 14.12.2026)

Anlass: Live-Fassungen mit Rubato (Little Wing, Royal Albert Hall 1969). Entscheidungen hz 14.12.2026:
Tempopunkte je Zählzeit an beliebiger Position · relativ zum Song-Tempo · Stufe 1 nur Abspielen + Anzeige, kein Editor.

## Datenmodell

Pattern-JSON bekommt optional:

```json
"tempoMap": [ { "pos": "0", "factor": 1.0 }, { "pos": "1", "factor": 1.031 }, { "pos": "2", "factor": 0.978 } ]
```

- `pos`: Bruch in Vierteln wie bei Events, streng aufsteigend. Vor dem ersten Punkt gilt factor 1 (der erste Punkt muss nicht bei `0` liegen).
- `factor`: Tempo an dieser Stelle = Song-Tempo × factor, gilt bis zum nächsten Punkt (stückweise konstant).
- Fehlt `tempoMap` oder ist sie leer: alles wie bisher (factor 1 überall). Alte Dateien bleiben unverändert gültig.
- Grenzen: factor 0,25 bis 4, effektives Tempo wird wie bisher auf 20 bis 400 begrenzt.

## Kernidee: der Player rechnet in „Grundvierteln“

τ(q) = ∫₀^q dq'/factor(q') — die Zeit in Vierteln des Song-Tempos. Bei factor 1 ist τ = q.

- `buildPlan` rechnet alle Lagen des Plans einmal in τ um: `PlanEvent.pos`, `PlanBar.start/length`, `plan.length`.
  Jede Zählzeit eines Takts bekommt ihren τ-Wert (`PlanBar` erhält die Liste der Zählzeit-Lagen).
- `PatternPlayer` bleibt bis auf die Zählzeiten unverändert: Anker, Untergrenzen, Loop-Bereich, Wechsel, Regler-Tempo
  wirken wie bisher, nur eben auf τ. Regler/Speed-Trainer/80 % ändern „Samples je Grundviertel“ → die ganze Live-Kurve
  wird gleichmäßig schneller/langsamer.
- `lag` und Humanize bleiben in Millisekunden; die Umrechnung über `loopSpq` ist in τ exakt (Grundviertel ↔ Zeit).
- Swing: wird vor der Umrechnung in q angewandt, dann mit umgerechnet.
- Seek und Loop-Bereich nehmen schon heute `plan.bars[i].start` → stimmen automatisch.
- Song: `makeSongPlan` hängt Teil-Pläne aneinander, die schon in τ sind → keine Änderung nötig.
  `buildSongPattern` (Anzeige/Export) hängt die Karten der Teile mit Versatz an; Teile ohne Karte bekommen factor 1.
  `sliceBars` (Taktbereich eines Blocks) schneidet die Karte mit und setzt den geltenden Faktor an den Anfang.

## Was sonst angefasst wird

| Stelle | Änderung |
|---|---|
| `engine/Pattern.h/.cpp` | `tempoMap`, Prüfung in `validate`, τ-Umrechnung in `buildPlan` (neues Modul `engine/TempoMap.h/.cpp`) |
| `app/PatternIO.cpp` | `tempoMap` lesen/schreiben (nur wenn vorhanden) |
| `engine/PatternEdit.cpp` `sliceBars` | Karte mitschneiden |
| `app/Song.cpp` `buildSongPattern` | Karten aneinanderhängen |
| `engine/PatternPlayer.cpp` `collect` | Zählzeiten aus der Liste in `PlanBar` statt `start + k·step` |
| Anzeige BPM (`views/StatusPanels.cpp`) | aktuelles Tempo = Regler × factor der laufenden Zählzeit |
| Einzähler | im Tempo der ersten Zählzeit |
| `MidiExport.cpp` | Tempo-Meta-Ereignisse je Punkt, Ticks in musikalischen Vierteln (Takte stimmen in jeder DAW) |
| `AudioExport`/`ExportPlan` | Länge aus τ (läuft über den Player, sonst unverändert) |
| `ArrangerPanel.cpp:264` | Spieldauer aus τ |
| Tests | `engine_tests`: τ-Umrechnung, Zählzeiten, Loop/Seek mit Karte; factor 1 = bitgleich zu heute |

Schutz (V6): Ohne Karte nimmt jede Stelle den alten Weg; Test „ohne Karte bitgleich“ sichert das ab.

## Review Codex (14.12.2026) und geänderter Ansatz

Volltext: /home/hz/Data/.codex_responses/20261214_002801_2576614.md. τ-Idee rechnerisch richtig, Plan aber unvollständig.
Übernommen:

- **q bleibt die musikalische Lage, τ kommt als zweite, vorberechnete Abspielachse dazu** (statt den Plan ganz in τ umzuschreiben).
  Gemeinsame unveränderliche Segmenttabelle `qStart, tauStart, factor` mit beiden Richtungen q→τ und τ→q.
  Player spielt in τ, Anzeige/Editor/MIDI rechnen in q.
- Zählzeiten taktlokal speichern (dann stimmt das Aneinanderhängen von Wiederholungen in `makeSongPlan` von selbst).
- Loop-Grenzen nicht mehr als `float` übergeben (`AudioEngine.h:61,92–100`), sondern Taktindizes; Taktende = Start des nächsten Takts (gleicher Wert).
- Nahtloser Wechsel (`PatternPlayer.cpp:58`) prüft zusätzlich die Karte, nicht nur ID + Länge.
- Lauflicht/Fortschritt (`views/BeatDisplay.cpp`, `views/PlaybackView.h`, SongStrip, Arranger-Ablauf) über τ→q.
- BPM-Anzeige: Regler × factor an der laufenden Stelle, auch zwischen Pulsen neu zeichnen.
- Struktur-Bearbeitungen im Editor (`PatternEdit.cpp` Einfügen/Löschen/Kopieren/Taktart) verschieben die Karte mit, damit sie nicht kaputtgeht.
- Export: `MainComponentExport.cpp` nutzt `makeSongPlan` (nicht `buildSongPattern`); `ExportPlan.cpp` baut Einzähler/Ausschnitt/Nachlauf mit Karte neu.
- MIDI: Tempo-Meta-Ereignisse + Rückrechnung τ→q für Noten, Klicks, Taktarten, Endtick.
- Einzähler im Faktor des tatsächlichen Einstiegstakts.
- Tempo-Grenze: Regler-Bereich bei Songs mit Karte so einschränken, dass effektiv 20–400 BPM bleiben (`[20/minFactor, 400/maxFactor]`).
- Tests: τ↔q, Zwischenpunkte, gemischte Songs, Loop, Einzähler, MIDI-Rückrechnung, „ohne Karte bitgleich“.

## Stand Schritt 1 (14.12.2026): fertig
- Neu `src/engine/TempoMap.h/.cpp`; `Pattern.tempoMap`, Prüfung in `validate`; Plan mit tau-Feldern (`PlanEvent.tau`,
  `PlanBar.tauStart/tauEnd`, `PatternPlan.tauLength/tempoMap`), `applyTempoMap`; Player auf der Abspielachse.
- Tests `tests/engine_tests_tempo.cpp` (12 Fälle), alle Engine- und App-Tests grün.
- Bitgleich-Probe alter gegen neuen Engine-Code (scratchpad, 44 830 Schläge, 34 432 Zählzeiten, Zufallsbedienung): identisch.
- Codex-Review: Grundansatz richtig; Selbstanhängen in `TempoMap::append` behoben.
- Von Codex gefunden, schon VOR der Änderung vorhanden (nicht angefasst, Entscheidung hz offen):
  1. `PatternPlayer.cpp` setNextPlan/applyPending: ein vorgemerkter Seek überlebt das Ersetzen des wartenden Plans
     (A läuft → B vormerken → seek(4) → C vormerken: C startet bei Viertel 4).
  2. Halb-Sample-Grenze bei Pause/Tempowechsel: in seltenen Rundungsfällen kann ein Schlag samt Zählzeit verschluckt werden.

## Stand Schritt 2 (14.12.2026): fertig
- Altfehler behoben (hz „Beheben“): (1) Seek gehört zu seinem Plan — `PatternPlayer::setNextPlan` verwirft ihn beim
  Ersetzen, `AudioEngine` nummeriert Pläne (`planNumbers`, `seekAfterPlan`) und setzt den Seek im selben Block vor dem
  nächsten Plan ab; (2) Halb-Sample-Untergrenze über dieselbe Rundung (`floorByRounding`). Brute-Force 295 Fälle: vorher 4+4
  verloren, jetzt 0. Tests: `testHalfSampleFloor`, `testStaleWaitingSeek` (Engine), `testSeekBelongsToItsPlan` (App).
- Schritt 2: `PatternIO` tempoMap lesen/schreiben (Faktor 9 Nachkommastellen), Punkt-Funktionen in `TempoMap`
  (tempoFactorAt, normalise, append inkrementell, slice, replaceTempoRange), `PatternEdit` insert/remove/setBarMeter/sliceBars,
  `buildSongPattern` + `makeSongPlan` verketten, `PlanInfo.tempoMap`, Arranger vergleicht beim nahtlosen Weiterlaufen auch die Karte.
  Grenze: höchstens 8192 Tempopunkte.
- Alle Engine- und App-Tests grün; 4196 Patterns / 132 Songs des Datenordners laden.
- Bugs werden als GitHub-Issues geführt (hz 14.12.2026): #1 Humanize live, #2 Nenner > 65536, #3 makeSongPlan ohne Test.
  `parseRational` streng gemacht (hz „behebe“): „1/2/3“, „-“, „/4“ werden abgelehnt.
- Offen aus Codex-Review 2 (nicht angefasst): Live-Änderung von Humanize kann Schläge verdoppeln/verschlucken (Altfehler);
  Nenner > 65536 nach Verschieben möglich (gilt auch für Schläge, Altverhalten); `parseRational` nimmt „1/2/3“ als 1/2 (Altfehler);
  `makeSongPlan` ohne eigenen Test (PlanFactory nicht in app_tests); ExportPlan/Anzeige = Schritt 3/4; Import (gp2json) = später.

## Schritt 3 – Anzeige (14.12.2026, eingebaut, Tests grün)

- PlaybackView: Phase im Puls entlang der Abspielachse, `tempoNow()` = Regler × Faktor; BPM-Feld zeigt es live.
- Lauflicht (sinceMs über τ), Flam-Versatz und Editor-Swing/Lag über τ hin und zurück (auch über Tempopunkte hinweg).
- Tempo-Regler: `fittedTempo` – Grundtempo so begrenzt, dass Tempo × Faktor in 20..400 bleibt (gehörter und zuletzt gesendeter Plan); beim Senden eines Plans nachgeklemmt.
- Einzähler im Faktor des Einstiegstakts. Arranger-Spieldauer über τ.
- Codex-Review 3 behoben: Seek gehört genau seinem Plan (nicht „>= Nummer“), überholter Seek verfällt; Seek-Auftrag als Seqlock (ungerade Seriennummer beim Schreiben); Arranger vergleicht mit dem gehörten Plan; Tempogrenze auch für neuen Plan.
- Offen aus Review 3 (nicht angefasst): Start wird nach Seeks/Plänen gelesen (Reihenfolge im Audioblock); Pause/Weiter: Phase springt bei Tempopunkt im Puls; Regleränderung rechnet seit letztem Puls rückwirkend; Trainer zählt intern ungeklemmt weiter; seekToBar/Einzähler während wartendem Planwechsel nehmen Takte des alten Plans; Altfehler Metronomwechsel-Klick und Stop→Start im selben Block; Kapazitätsanzeige ohne 8192-Grenze; Fehler von parseRational bei swing.subdivision ignoriert.

## Schritt 4 – Export (14.12.2026, eingebaut, Tests grün, Codex-Review)

- `ExportPlan`: Karte durch den Export-Zeitplan – Einzähler im Faktor des ersten Takts, je Durchgang der Ausschnitt der Karte
  (geltender Faktor am Anfang), Nachlauf im letzten Faktor; Ohne Karte bleibt der Plan wie bisher.
- `MidiExport`: Tempo-Ereignis je Segment (Song-Tempo × Faktor), Ticks = geschriebene Viertel (qAt(τ)), Ende über τ.
- `AudioExport`: Musikende über τ.
- Test `testTempoMap` (export_tests): Karte, Ausschnitt mit Einzähler, MIDI-Zeiten = Spielzeiten < 1 ms, WAV-Länge.
- Codex (/home/hz/Data/.codex_responses/20261214_034321_3125424.md): ohne Karte WAV und MIDI bytegleich zu HEAD; Little Wing
  als MIDI 656/656 Schläge gegen die Video-Zeiten max. 0,43 ms (Mittel 0,12 ms).
- Offen (Codex): Tempopunkte zwischen Ticks (z. B. 1/7) runden auf Ticks, der Fehler läuft auf (Probe: 5,95 ms nach 16
  Durchgängen); 2^20-Rundung der Punkte im Exportplan (Extremprobe 1,3 ms). Live-Aufnahmen haben Punkte auf Zählzeiten → 0.
- Korrekturen danach (14.12.2026): #9 Audio-Export wartet bis 125 ms nach Musikende auf späte Schläge (Test schlägt ohne
  Korrektur fehl). #10 `wantedTempo` + `refitTempo()`: gewünschtes Tempo gemerkt, nach jedem Planwechsel so weit
  zurückgeholt, wie die Karten erlauben; gespeichert und in der Menü-Vorschau gesichert wird das gewünschte Tempo.
  Codex-Befund Use-after-free: `fittedTempo` und Einzählen lesen den gehörten Plan nicht mehr nach `registerPlan` über einen
  alten Zeiger (Tag-Suche bzw. vorher gelesen). Offen als Issues: #11 (Rundung bei Tempopunkten zwischen Ticks), #12
  (Begrenzung während ausstehendem Wechsel / beim Einzählen).
