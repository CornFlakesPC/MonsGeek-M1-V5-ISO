# MonsGeek M1 V5 VIA ISO · Test und Wiederherstellung

Der erste Build übernimmt [twelhos Firmware](https://github.com/twelho/qmk_firmware/tree/efed3c2aa1a01cafbb184c42be34e0cb71cead36) unverändert. Ziel ist ein Vergleich der Doppeleingaben im 2,4-GHz-Betrieb. Ob sich das Verhalten verbessert, muss sich am Gerät zeigen. Der Empfänger bekommt kein Update.

## Vor dem Flashen

1. **Modell prüfen.** Nur für die mechanische M1 V5 **VIA ISO**. ANSI, TMR, M1W, frühere M1 und Varianten mit MonsGeek Driver sind ausgeschlossen. Im normalen USB-Betrieb muss Windows `VID_342D&PID_E4C2` melden. Die Kennung allein bestätigt keine Platinenrevision.
2. **Rückweg sichern.** Auf der [Herstellerseite](https://www.monsgeek.com/faq/how-to-fix-double-tapping-issue-on-m1-v5-via-keyboard/) unter **ISO Firmware** die Originaldatei lokal speichern und bei Bedarf entpacken. Wenn sie fehlt oder die Variante unklar ist, hier stoppen.
3. **Belegung sichern.** Über USB in [VIA](https://usevia.app/) das Layout exportieren und die FN-Ebenen dokumentieren. Bei Bedarf die [offizielle ISO-Definition](https://files.monsgeek.com/M1_V5_VIA_V3_ISO.json) laden. Sie beschreibt die Tastatur und ist keine Firmware. Bootloader und Firmwarewechsel können gespeicherte Einstellungen zurücksetzen. Die neue Belegung hat eigene Funktionstasten. Alte Layouts nicht ungeprüft importieren.
4. **Build prüfen.** Aus einem erfolgreichen [Actions-Lauf](https://github.com/CornFlakesPC/MonsGeek-M1-V5-ISO/actions/workflows/m1-v5-iso.yml) das Artefakt entpacken oder die drei Dateien eines [Test-Releases](https://github.com/CornFlakesPC/MonsGeek-M1-V5-ISO/releases) zusammen ablegen. Die Prüfsumme in PowerShell im Downloadordner kontrollieren.

```powershell
$expected = ((Get-Content .\SHA256SUMS.txt -Raw) -split '\s+')[0]
$actual = (Get-FileHash .\MonsGeek-M1-V5-VIA-ISO.bin -Algorithm SHA256).Hash
if ($actual -ne $expected) { throw 'Pruefsumme stimmt nicht. Abbrechen.' }
Get-Content .\build-info.txt
```

## Firmware wechseln oder Original wiederherstellen

1. [QMK Toolbox](https://github.com/qmk/qmk_toolbox/releases/latest) starten und bei Bedarf die Treiber installieren. Automatisches Flashen ausgeschaltet lassen. Den Schalter unter Caps Lock in die Mitte stellen.
2. Unter **Open** die gewünschte Datei wählen. Für den Test ist das `MonsGeek-M1-V5-VIA-ISO.bin`. Für die Rückkehr zur Werksfirmware die separat gesicherte **ISO-Datei von MonsGeek** auswählen.
3. USB-Kabel abziehen, Esc gedrückt halten, das Datenkabel wieder anschließen und Esc loslassen. Die Tastatur direkt per USB verbinden. Der Funkempfänger reicht dafür nicht.
4. Nur wenn die Toolbox das passende Gerät im Bootloader erkennt, **Flash** anklicken. Kabel bis zur Erfolgsmeldung angeschlossen lassen. Bei Bedarf **Exit DFU** wählen. Falls die Erkennung fehlt, abbrechen und die [Anleitung des Herstellers](https://www.monsgeek.com/faq/how-to-fix-double-tapping-issue-on-m1-v5-via-keyboard/) prüfen.
5. Zuerst über USB die Tasten einschließlich Enter, < >, #, Umlaute und Drehregler testen. Nach Rückkehr zur Originalfirmware bei Bedarf das gesicherte VIA-Layout wiederherstellen.

## Geänderte Tasten im Test-Build

Die Angaben beziehen sich auf die [Standardbelegung](keyboards/monsgeek/m1_v5/m1_v5_uk/keymaps/default/keymap.c) mit deutschen Tastenkappen. Für Funk den Schalter aus der Mittelstellung in die Windows- bzw. Mac-Position bringen.

| Funktion | Tastenkombination |
| --- | --- |
| USB wählen | Fn + H |
| 2,4 GHz wählen | Fn + # (direkt links neben Enter) |
| 2,4 GHz neu koppeln | Fn + # etwa 3 Sekunden halten |
| Status einblenden | Fn + rechte Strg-Taste |
| Hilfe einblenden | Fn + AltGr |
| Bootloader aus dem Test-Build | Fn + AltGr + rechte Strg-Taste halten, dann Esc |
| Transportsperre aktivieren | Fn + Esc |
| Transportsperre aufheben | Nacheinander ↑ ↑ ↓ ↓ ← → ← → |

**Achtung:** Fn + AltGr + rechte Strg-Taste + Entf löscht die gespeicherten Einstellungen.

## Vergleich im Funkbetrieb

Vor und nach dem Wechsel mit gleicher Empfängerposition und demselben Text testen. Jeweils die Dauer, betroffene Tasten und ungewollte Wiederholungen festhalten. Schnelles Tippen und die ersten Anschläge nach einer Ruhephase getrennt betrachten. USB dient als Gegenprobe. Für einen Fehlerbericht genügen die Build-ID aus `build-info.txt` und das beobachtete Verhalten.

## Build und Veröffentlichung

- Der Workflow baut nur `monsgeek/m1_v5/m1_v5_uk:default`. Die geerbten QMK-Workflows liegen in `.github/upstream-workflows/`.
- Bei einem Push auf `twelho` oder über **Run workflow** entsteht ein Build-Artefakt mit Firmware, SHA-256 und Build-Informationen. Falls Actions im neuen Fork deaktiviert ist, muss der Eigentümer sie einmal freischalten.
- Für einen Test-Release auf `twelho` bei **Run workflow** die Option **Publish a test build on GitHub Releases** aktivieren. Weitere Auslöser für einen Pre-Release sind ein Tag nach dem Muster `m1-v5-iso-v*` oder ein Push auf `twelho`, dessen letzter Commit mit `release(iso): ` beginnt.
- Lokal mit Docker und einem Klon mit Submodulen im Repository-Stamm ausführen.

```bash
git submodule update --init --recursive
SKIP_FLASHING_SUPPORT=1 ./util/docker_build.sh monsgeek/m1_v5/m1_v5_uk:default
```

Die lokale Ausgabedatei heißt `monsgeek_m1_v5_m1_v5_uk_default.bin`. Der Workflow benennt sie für den Download um.
