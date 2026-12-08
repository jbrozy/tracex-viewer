# TraceX Viewer

Ein Viewer für ThreadX-Trace-Dateien (`.trx`, erzeugt mit `tx_trace_enable` und als Speicherabzug gesichert). Er ist in C geschrieben und nutzt raylib.

## Bauen

**Fertige Builds**: Die GitHub-Actions-Pipeline (`.github/workflows/build.yml`) baut bei jedem Push und Pull Request für Windows x64, x86 und ARM64, Linux x64 und ARM64 sowie macOS (eine Universal-Binary für Apple Silicon und Intel). Die Archive liegen im jeweiligen Workflow-Lauf unter „Artifacts“.

**Releases** (unter „Releases“ im Repository):

- **Versioniert:** Ein Tag `v*` erzeugt ein Release mit diesem Namen, automatischen Release Notes und allen sechs Archiven. Tags mit Bindestrich (z. B. `v1.2.0-rc1`) werden als Pre-Release markiert.
  ```sh
  git tag v1.0.0
  git push origin v1.0.0
  ```
- **Nightly:** Jeder Push auf den Default-Branch ersetzt das Pre-Release `nightly` durch den neuesten Stand.

Ein Release entsteht nur, wenn alle sechs Builds durchlaufen. Wird ein Workflow für einen bestehenden Tag erneut ausgeführt, ersetzt er die Archive im Release.

**Mit CMake** (alle Plattformen, unter Windows mit Visual Studio 2022):

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

**Mit make** (macOS, Linux):

```sh
make
```

Beide holen raylib 5.5 von GitHub und linken es statisch. Das braucht `git` und einen C-Compiler, auf dem Mac also die Xcode Command Line Tools. Unter Linux kommen die X11/OpenGL-Header dazu (`libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev`). Statisch deshalb, weil auf macOS „Tippen zum Klicken“ auf dem Trackpad Drücken und Loslassen im selben Frame liefert und raylib solche Klicks verliert (raylib-Issue #4749). Der Viewer hängt sich vor raylibs GLFW-Maus-Callback, und an GLFW kommt er nur bei statisch gelinktem raylib.

Die macOS-Builds aus der Pipeline sind nicht signiert. Beim ersten Start blockiert macOS sie, das hebt `xattr -d com.apple.quarantine tracex_viewer gen_trx` auf.

JetBrains Mono (OFL-Lizenz, siehe `fonts/OFL.txt`) ist über `src/fonts_embedded.h` in die Binärdatei eingebettet. Der Viewer läuft also aus jedem Ordner.

## Starten

```sh
./tracex_viewer datei.trx               # Zeiten in Ticks
./tracex_viewer datei.trx --hz 200M     # Takt der Zeitquelle angeben → Zeiten in s/ms/µs
./tracex_viewer datei.trx --zeit        # feste Zeitachse
./tracex_viewer datei.trx --sequenz     # feste Sequenzachse
./tracex_viewer datei.trx --hell        # helles Theme (gf2 "Classic")
```

Du kannst Dateien auch ins Fenster ziehen.

Zum Ausprobieren erzeugt `make beispiel` eine synthetische `beispiel.trx` mit 6 Threads, ISRs, Queues, Mutex, Semaphore, Pools und einem übergelaufenen Ringpuffer. Mit `./gen_trx -b` entsteht eine Big-Endian-Datei.

## Zeiten

Die Zeitstempel im Trace sind Zählerstände der Zeitquelle `TX_TRACE_TIME_SOURCE`, meist der DWT-Zykluszähler. Wie schnell dieser Zähler läuft, steht nicht in der Datei. Den Takt gibst du selbst an:

- in der Werkzeugleiste im Feld **Takt**: anklicken, z. B. `200 MHz`, `200M`, `200000000` oder `32,768 kHz` eintippen, Enter übernimmt, Esc verwirft, ein leeres Feld zeigt wieder Ticks,
- oder beim Start mit `--hz`, in denselben Schreibweisen.

Ohne Takt rechnet der Viewer in Ticks. Sind alle Zeitstempel gleich (z. B. 0, weil der DWT-Zähler nicht eingeschaltet war) oder zählen sie nur 1, 2, 3 (`TX_TRACE_TIME_SOURCE` nicht definiert), bleibt er auf der Sequenzachse und sagt das in der Statuszeile.

**CPU-Zeit**: Wer zwischen zwei Events die CPU hat, folgt aus dem nächsten Thread, den ThreadX mitschreibt (THREAD_SUSPEND/RESUME: Info 4, TIME_SLICE: Info 1, RELINQUISH: Info 2; 0 = Leerlauf). Die Balken in der Zeitleiste und die Prozentwerte zeigen diese CPU-Zeit, der Leerlauf steht in der Statistik. Events im Interrupt-Kontext haben ohne ISR_ENTER/ISR_EXIT keine messbare Dauer.

## Achse: Auto, Zeit, Sequenz

**Auto** ist der Standard. Nach jedem Zoomen oder Verschieben misst der Viewer, sobald die Ansicht 0,35 s ruht, wie viele der sichtbaren Events auf der Zeitachse weniger als 3 Pixel Abstand hätten:

- Bei mehr als 45 % schaltet er auf die **Sequenzachse**, weil dort jedes Event gleich viel Platz bekommt (typisch für die Gesamtansicht oder Interrupt-Bursts).
- Bei weniger als 20 % schaltet er zurück auf die **Zeitachse**, auf der echte Laufzeiten sichtbar werden.

Durch den Abstand zwischen den beiden Schwellen springt die Achse nicht hin und her. Beim Wechsel bleibt der sichtbare Event-Bereich gleich. Oben links in der Zeitleiste steht, welche Achse gerade aktiv ist, mit „(auto)“, wenn sie automatisch gewählt wurde.

## Was angezeigt wird

- **Zeitleiste**: Pro Thread gibt es eine Spur, dazu je eine für Interrupt und Initialisierung. Die Balken zeigen, welcher Thread gerade die CPU hat. ▲/▼ markieren Resume und Suspend des betroffenen Threads. Darüber zeigt eine Übersichtsleiste die Event-Dichte über den ganzen Trace; ein Klick oder Ziehen dort springt an die Stelle.
- **Ereignisse**: Die Tabelle zeigt alle Events. Objektadressen in den Info-Feldern erscheinen als Namen. Ein Klick auf einen Namen filtert nach diesem Objekt. Rechts stehen die Details mit benannten Info-Feldern, Thread-Zuständen und Wait-Optionen.
- **Objekte**: Die Tabelle zeigt die Objekt-Registry. Ein Klick filtert die Events.
- **Statistik**: Hier stehen die CPU-Zeit je Kontext mit Leerlauf und die Häufigkeit je Event-Typ. Ein Klick filtert.

## Bedienung

Alle Tastenkürzel zeigt auch der Dialog hinter „Tasten F1“ oben rechts.

| Eingabe | Wirkung |
|---|---|
| Mausrad über der Zeitleiste | Zoom um den Mauszeiger |
| Shift + Mausrad / Ziehen | verschieben |
| Klick auf Event / Tabellenzeile | auswählen |
| Klick auf Spurname | nur diesen Kontext in der Tabelle |
| ↑ ↓ ← →, Bild ↑/↓ | vorheriges/nächstes Event (im Filter) |
| Z | auf Auswahl zoomen |
| Pos1 | ganzen Trace zeigen |
| M | Achse: Auto, Zeit, Sequenz |
| `/` oder Strg/Cmd+F | Suche (Event-Name, Thread, Objektname) |
| Esc | Filter und Suche zurücksetzen |
| 1 / 2 / 3 | Tabs |
| T | helles oder dunkles Theme |
| F1 | Tastenkürzel |

## Gestaltung

- **Optik nach gf2**, dem GDB-Frontend von nakst: Die Farben stammen aus `uiThemeDark` und `uiThemeClassic` in `luigi2.h`. Flache Panels mit 1-px-Kanten, eingerastete Umschalter in der Auswahlfarbe, Zahlen und Namen in den Syntaxfarben von gf2. Abweichung im dunklen Theme: Der gedimmte Text ist aufgehellt (`#A0A6AB` statt `#787D81`), damit er 4,5:1 Kontrast erreicht.
- **Schrift**: JetBrains Mono in einer Größe, eingebettet und gezeichnet mit raylibs `DrawTextEx`. Die Schrift wird in physischen Pixeln geladen (Retina: doppelt). raylib schneidet die Zeichenbreite auf ganze Pixel ab; den Rest gleicht der Viewer über den Zeichenabstand aus, ebenfalls in ganzen Pixeln. Spaltenbreiten sind in Zeichen angegeben.

## Format

`src/trx.c` liest den Control-Header (`TXTB`, die Byte-Reihenfolge wird daran erkannt), die Objekt-Registry (16 Byte + Namenslänge je Eintrag) und den Ringpuffer (32 Byte je Event, der älteste Eintrag steht bei `buffer_current`). Die Event-IDs und die Bedeutung der Info-Felder folgen `tx_trace.h`. Unbekannte IDs werden roh angezeigt, IDs ab 4096 als `USER_<id>`. Zeitstempel werden mit `timer_valid_mask` entrollt, ein 32-Bit-Überlauf ist also kein Problem.

Einschränkung: Events von NetX, FileX und USBX werden nur mit ihrer ID angezeigt, ohne Namen.
