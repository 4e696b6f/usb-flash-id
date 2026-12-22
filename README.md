# usb-flash-id

Ein rein lesendes Linux-Diagnose- und Forensik-CLI in C für USB-Flash-Speicher (USB-Sticks) – inspiriert von *ChipGenius* und *Flash Drive Information Extractor*, gebaut ohne externe Abhängigkeiten direkt auf Linux `sysfs` und `<scsi/sg.h>` (`SG_IO`).

> **Sicherheit zuerst:** Dieses Tool arbeitet strikt **read-only**. Es sendet keinerlei Schreib-, Formatier-, Erase- oder Flash-Befehle an USB-Sticks.

## Features (Session 1 – v0.1.0)

* **Zero-Dependency C11 Binary:** Kompiliert direkt mit `gcc` und Linux-Standard-Headern (`<scsi/sg.h>`).
* **Funktioniert auch ohne `root`:** Liest USB-Deskriptoren, SCSI-INQUIRY, Blockgröße und SCSI-Fehlerzähler aus `/sys` aus.
* **Live-SCSI-Diagnose (`SG_IO`):** Mit Leserechten auf `/dev/sdX` bzw. `/dev/sgX` (z. B. `sudo`) werden zusätzlich `INQUIRY`, `TEST UNIT READY`, `READ CAPACITY(10)` und detaillierte **SCSI Sense Codes** (Sense Key / ASC / ASCQ) abgefragt.
* **Controller- & ROM-Mode-Heuristik:** Erkennt gängige USB-Flash-Controller (Silicon Motion, Phison, Alcor, SanDisk, Chipsbank u. a.) sowie defekte/abgestürzte Zustände (z. B. Silicon Motion `SM3259AA` im Mask-ROM-Modus mit `0 B` / „Media removed“).
* **NAND-Flash-ID-Decoder (`--decode-id`):** Dekodiert rohe JEDEC/ONFI-Flash-ID-Bytes (Hersteller, Zelltyp-/Speicherhinweise, bekannte NAND-Chips) – vorbereitet für die Controller-Plugins in Session 2.
* **Integrationsfreundlich:** Sauberer Terminal-Output und maschinenlesbares `--json` (RFC 8259) sowie `--raw` (Hexdumps).

## Bauen & Testen

```bash
make
make test
```

## Benutzung

```bash
# Alle angeschlossenen USB-Massenspeicher analysieren (funktioniert ohne sudo)
./usb-flash-id

# Mit Live-SG_IO-SCSI-Probing (Sense Codes, TEST UNIT READY, READ CAPACITY)
sudo ./usb-flash-id

# Nur ein bestimmtes Gerät analysieren
./usb-flash-id --device /dev/sda

# Maschinenlesbare JSON-Ausgabe (z. B. für Python/jq/Skripte)
./usb-flash-id --json

# Inkl. roher Hexdumps (USB-Deskriptoren & SCSI INQUIRY)
./usb-flash-id --raw

# Rohe NAND-Flash-ID direkt dekodieren
./usb-flash-id --decode-id 98de94937651
```

## Architektur & Roadmap

Siehe [docs/ROADMAP.md](docs/ROADMAP.md) für den Plan zu Session 2 (Controller-Protokoll-Plugins für Phison & Silicon Motion) und Session 3 (erweiterte Flash-ID-Datenbank & Verpackung).
