# Niimbot B1 am ESP32-S3

Die Firmware verbindet einen ESP32 über Bluetooth Low Energy mit dem Niimbot B1. Über USB-Serial lässt sich ein Drucker auswählen und ein einzelnes Etikett mit einem QR-Code für `https://www.google.com` drucken.

## Inbetriebnahme

Du brauchst einen Niimbot B1 mit eingelegten Etiketten, ein ESP32-S3-WROOM-DevKit und ein USB-Datenkabel. Das Projekt verwendet das Boardprofil `esp32-s3-devkitc-1` mit 8 MB Flash. Der ESP32 kommuniziert per BLE mit dem Drucker.

1. Installiere **Visual Studio Code** und darin die Erweiterung **PlatformIO IDE**.
2. Lade das Repository über **Code → Download ZIP** herunter und entpacke es. Alternativ kannst du es mit `git clone https://github.com/Dutchy94/Niimbot_BT.git` klonen.
3. Öffne in VS Code den Ordner, der die Datei `platformio.ini` enthält. PlatformIO installiert die darin festgelegte ESP32-Plattform und die BLE-Bibliothek beim ersten Build.
4. Verbinde den PC per USB-Datenkabel mit dem **USB-UART-Anschluss** des DevKits (oft **UART** oder **COM**). Wähle in PlatformIO unter **Project Tasks → esp32-s3-devkitc-1 → General** zuerst **Upload** und nach erfolgreichem Upload **Monitor**. Die Baudrate ist auf **115200** voreingestellt.
5. Gib `HELP` ein und drücke Enter. Sobald die Befehlsliste erscheint, ist die serielle Verbindung zum ESP32 bereit.

Mit installiertem PlatformIO Core kannst du Upload und Monitor auch im Projektordner starten.

```sh
pio run -t upload
pio device monitor -b 115200
```

## Drucker verbinden und erstes Etikett drucken

Schalte den B1 ein und trenne eine eventuell aktive Verbindung in der NIIMBOT-Handy-App. Gib im seriellen Monitor `SCAN` ein. Nach fünf Sekunden erscheint eine nummerierte Liste. Suche den Namen deines Druckers (z. B. `B1-…`) und verwende die Nummer aus dem aktuellen Scan. Steht der B1 in Zeile 2, gib die folgenden Befehle einzeln ein und bestätige jeweils mit Enter. Warte nach `CONNECT 2` auf **OK B1 verbunden und gespeichert**.

```text
CONNECT 2
STATUS
LABEL 30 50
PRINT QR
```

## Befehle

| Befehl | Wirkung |
|---|---|
| `HELP` | Befehle anzeigen |
| `SCAN` | Fünf Sekunden suchen und nummerierte BLE-Geräte mit Name, Adresse und Signalstärke auflisten |
| `CONNECT 2` | Treffer 2 aus dem letzten Scan verbinden. Nach erfolgreicher B1-Modellprüfung das Ziel im Flash speichern |
| `CONNECT` | Gespeicherten Drucker sofort verbinden und Autoconnect fortsetzen |
| `STATUS` | Verbindung, gespeicherte Adresse, Autoconnect und Etikettenmaß anzeigen |
| `DISCONNECT` | Verbindung trennen und Autoconnect bis zum nächsten CONNECT oder ESP32-Neustart pausieren |
| `FORGET` | Druckeradresse löschen und Verbindung trennen |
| `LABEL 30 50` | Etikettenbreite und Vorschublänge in ganzen Millimetern speichern |
| `PRINT QR` | Genau ein Google-Etikett drucken und die Bestätigung des B1 abwarten |

Der ESP32 versucht die Verbindung beim Start und nach einem Verbindungsverlust. Schlägt ein Versuch fehl, wartet er 15 Sekunden bis zum nächsten. Scan, Verbindungsaufbau und Druck laufen nacheinander. Vor dem nächsten Befehl die Abschlussmeldung abwarten. Zum Druckerwechsel erst `DISCONNECT`, dann `SCAN` und `CONNECT <Nummer>` eingeben.

## Papier und QR-Code

Voreingestellt sind gestanzte Einzeletiketten mit Lücke, **30 mm quer zum Druckkopf × 50 mm Vorschub**. Bei einer 50 mm breiten Rolle mit 30 mm langen Etiketten gilt `LABEL 50 30`. Die Firmware akzeptiert 10–50 mm Breite und 10–200 mm Länge. Die nutzbare Breite ist durch den B1-Druckkopf auf 384 Punkte (48 mm) begrenzt.

Der QR-Code wird auf der Druckfläche zentriert und in ganzen Druckpunkten skaliert. Rundherum bleiben mindestens vier Module weiß. Bei 30 × 50 mm ergibt das sieben Druckpunkte je Modul. Ein Verbindungsabbruch löst keinen zweiten Druck aus. Erscheint eine Fehlermeldung, vor einem erneuten `PRINT QR` das ausgegebene Etikett prüfen.

Das BLE-Protokoll und der Druckablauf folgen den dokumentierten Abläufen für den B1 mit 203 dpi. [B1-Protokoll und BLE-Verbindungsablauf](https://github.com/iscarelli/niimbot-web-bluetooth/blob/main/docs/protocol-v4.md)

## Wenn die Einrichtung hakt

- **Keine Antwort auf `HELP`** — Prüfe USB-UART-Anschluss, seriellen Port und 115200 Baud. Aktiviere in anderen Terminalprogrammen CR oder LF als Zeilenende.
- **B1 fehlt im Scan** — Schalte den Drucker ein, trenne die Handy-App und starte `SCAN` erneut. Die Nummer kann sich bei jedem Scan ändern.
- **`CONNECT` meldet einen Fehler** — Schalte den B1 aus und wieder ein, scanne erneut und verbinde die aktuelle Nummer. Die Ausgabe ab `Verbinde …` zeigt den fehlgeschlagenen Schritt.

## Lizenz

Die Firmware steht unter der [MIT-Lizenz](LICENSE).
