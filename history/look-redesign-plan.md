# Plan: SquareDesk bekommt einen neuen Look

Stand: 2026-12-17. Beispiele: [look-redesign-examples.html](look-redesign-examples.html)

**Umgesetzt (2026-12-17):** Light = Stil A, Dark = Stil B (Themes.qss, Farb-Tokens oben in der Datei);
Play/Pause-Icons pro Theme (mainwindow_init_music.cpp); Cuesheet rechts im Musik-Tab
(mainwindow_cuesheetpanel.cpp, Splitter in mainwindow.ui, View > Show Cuesheet in Music Tab).
Das eine Cuesheet-Feld wandert beim Tab-Wechsel zwischen Panel und Cuesheet-Tab, daher keine Synchronisation nötig.
Der Player-Bereich darf mit Panel auf 380 px schrumpfen; der EQ bleibt sichtbar.
Screenshots: [hell](look-redesign-light.jpg), [dunkel](look-redesign-dark.jpg).
Nachgezogen (2026-12-17), näher ans Mockup: Cuesheet im Dark-Theme dunkel gezeichnet (nur die Anzeige,
CuesheetNightEffect in mainwindow_cuesheetpanel.cpp, aus beim Bearbeiten), gespielter Teil der Waveform mit
Akzent-Schleier (svgWaveformSlider playedColor), Abschnittsköpfe in der Seitenleiste, etwas höhere Zeilen.
Bewusst nicht: Typ-Pills und waagerechte Regler.
Offen: Dialoge (Preferences, Abendplaner, …) nur über die allgemeinen Regeln mitgestylt, nicht einzeln geprüft;
die Cuesheet-Seite selbst bleibt cremefarben (kommt aus cuesheet2.css).

## Ausgangslage

- Der ganze Look kommt aus `SquareDesk-DEV/test123/themes/Themes.qss` (rund 1300 Zeilen).
  Die Regeln hängen am dynamischen Property `theme` (`Light` / `Dark`).
- `mainwindow_themes.cpp` setzt das Property auf allen Widgets, wenn im Theme-Menü umgeschaltet wird.
  Es lädt `Themes.qss` auch neu, sobald die Datei sich ändert (gut zum Ausprobieren).
- Selbst gezeichnete Widgets bringen eigene Farben mit, die QSS nicht erreicht:
  `svgClock`, `svgVUmeter`, `svgSlider`, `svgDial`, `svgWaveformSlider`.
- Die Song-Typ-Farben (Patter, Singing, Called, Extras) stehen in den Preferences und
  werden heute als Textfarbe benutzt.

## Richtungen (Beispiele im HTML)

- **A · Modern und ruhig (shadcn-Stil):** hell, Zink-Grautöne, feine Ränder, 8 px Radius, eine Akzentfarbe.
- **B · Bühnentauglich dunkel:** fast schwarz, Bernstein-Akzent, großer Titel und große Zeit.
- **C · Warm und farbkodiert:** Papiertöne, runde Formen, Song-Typ als Farbe überall.

Ein Vorschlag, der sich gut kombinieren lässt: A als neues Light, B als neues Dark.

Rückmeldung 2026-12-17: A und B gefallen. Dazu soll das Cuesheet rechts im Musik-Tab stehen.

## Layout: Cuesheet rechts im Musik-Tab

Das ist kein Stylesheet-Thema mehr, sondern eine Änderung am Layout in `mainwindow.ui` und im Code:

- Im `MusicTab` kommt ein neuer horizontaler `QSplitter`. Links stehen die bisherigen Inhalte
  (Steuerung, Playlists, Songtabelle), rechts ein Cuesheet-Panel mit einem nur lesbaren `QWebEngineView`
  oder `QTextBrowser`.
- Das Panel zeigt dasselbe Cuesheet wie der Cuesheet-Tab, wenn ein Song geladen wird. Dafür wird
  die vorhandene Lade-Logik wiederverwendet und nicht kopiert.
- Die Leiste oben hat Spalten, Schriftgröße, Auto-Scroll und „Bearbeiten“. „Bearbeiten“ springt in den
  Cuesheet-Tab, der zum Bearbeiten bleibt.
- Die Splitter-Position und das Ein- oder Ausblenden des Panels werden in den Preferences gespeichert.
- Platz: Der EQ wandert in den FX-Dialog oder kann eingeklappt werden.
- Zu klären: Kann eine Web-View an zwei Stellen gleichzeitig dasselbe Cuesheet zeigen (Speicher,
  Synchronisation des Auto-Scrolls)? Oder wechselt dieselbe View zwischen den Tabs den Parent?

## Umsetzung in Schritten (nach der Entscheidung)

1. **Design-Tokens festlegen.** Pro Theme eine kleine Farbtabelle (Hintergrund, Panel, Linie, Text,
   gedämpfter Text, Akzent, Auswahl). QSS kennt keine Variablen. Deshalb kommen die Tokens als
   Kommentar-Kopf in `Themes.qss` und werden konsequent benutzt. Optional ersetzt `mainwindow_themes.cpp`
   beim Laden Platzhalter wie `@accent`.
2. **Grundflächen:** Fenster, Tabs (`QTabWidget::pane`, `QTabBar::tab`), Panels (die Frames
   `tempoPitchFrame`, `VUvolumeFrame`, `EQframe`, `clockFrame`) mit Rand und Radius.
3. **Tabellen und Baum:** `songTable`, `playlist1-3Table`, `treeWidget`. Dazu gehören Zeilenhöhe,
   Kopfzeile, Auswahl und Rasterlinien.
4. **Bedienelemente:** Push- und Toolbuttons, Suchfeld, Comboboxen, Spinboxen, Scrollbars.
5. **Typografie:** Titel (`#title`) und Zeit-Labels größer, Zahlen in Monospace.
6. **SVG-Widgets:** Farben für Uhr, VU, Regler, Knöpfe und Waveform an das Theme koppeln.
   `svgClock::setTheme` gibt es schon.
7. **Dialoge prüfen:** Abendplaner, Preferences, Song-History-Export und weitere, die feste Größen haben.
8. **Prüfen:** beide Themes in allen Tabs durchklicken, Screenshots vorher/nachher in `history/`.

## Offene Fragen

- Welche Richtung, oder eine Mischung (z. B. A hell und B dunkel)?
- Bleiben Light und Dark die Namen, oder kommt ein drittes Theme dazu, damit der alte Look wählbar bleibt?
- Für Richtung C: Ist ein Tabellen-Delegate für die Pills okay? Das ist Code, nicht nur QSS.

## Designer-Durchgang (2026-12-17)

- Listen: Text neutral, Typ-Farbe als Punkt in der Typ-Spalte (Songtabelle) bzw. als farbige Nummer (Paletten); Tag-Chips gedämpft (muteTagColors in mainwindow_themes.cpp). Die Farben selbst bleiben die aus den Einstellungen.
- Zeilen: Mindesthöhe 28 über den Vertical Header, alle Zellen auf einer Linie.
- Karten: Player (blobFrame) ist jetzt eine Karte wie die Regler; Listen mit runden Haarlinien-Rahmen.
- Paletten nur noch 1 pt kleiner als die Songtabelle (vorher bis zu 3 pt).
- Vorhör-Button: schlichtes gedämpftes Dreieck (listPlayIcon), Seitenleiste ohne bunte Icons.
- Linie unter dem Titel neutral, Panel-Buttons mit Rahmen, Palette-Köpfe größer.
- Nicht angefasst: Regler und Drehknöpfe.

## Regler, Knöpfe, Uhr (2026-12-17)

- Neue flache SVGs: graphics/sliders/slider_flat_*.svg, handle_flat_*.svg, graphics/knobs/knob_flat_*.svg, knob_needle_flat_*.svg (alte Dateien bleiben liegen, Themes.qss zeigt auf die neuen).
- Uhr: Striche statt Zahlen (Viertelstunden länger), dickere runde Zeiger, Nabe in Sekundenzeiger-Farbe, Digitalzeit kleiner, auf einem Schild in Kartenfarbe über den Zeigern (qproperty-faceColor).
- VU-Meter: Hintergrund und unbeleuchtete Segmente folgen dem Theme (vorher ein schwarzer Block).
