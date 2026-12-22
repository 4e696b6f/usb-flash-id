# usb-flash-id

Ein rein lesendes Linux-Diagnose- und Forensik-CLI in C für USB-Flash-Speicher (USB-Sticks) – inspiriert von *ChipGenius* und *Flash Drive Information Extractor*, gebaut ohne externe Abhängigkeiten direkt auf Linux `sysfs` und `<scsi/sg.h>` (`SG_IO`).

> **Sicherheit zuerst:** Dieses Tool arbeitet strikt **read-only** (`O_RDONLY`, ausschließlich `SG_DXFER_FROM_DEV` / `SG_DXFER_NONE`). Herstellerspezifische Flash-ID-Befehle werden zudem nur per explizitem Opt-in (`--probe-vendor`) ausgeführt.

## Features (v0.2.0 – Session 1 & 2)

* **Zero-Dependency C11 Binary:** Kompiliert direkt mit `gcc` und Linux-Standard-Headern (`<scsi/sg.h>`).
* **Funktioniert auch ohne `root`:** Liest USB-Deskriptoren, SCSI-INQUIRY, Blockgröße und SCSI-Fehlerzähler aus `/sys` aus.
* **Live-SCSI-Diagnose (`SG_IO`):** Mit Leserechten auf `/dev/sdX` bzw. `/dev/sgX` (z. B. `sudo`) werden zusätzlich `INQUIRY`, `TEST UNIT READY`, `READ CAPACITY(10)` und detaillierte **SCSI Sense Codes** abgefragt.
* **Read-Only Controller-Treiber (`--probe-vendor`):**
  * **`smi`** – Silicon Motion (`SM325x`/`SM326x`/`SM328x`, Read-Only `F0 06` / `F0 20` Flash-ID-Abfrage, inkl. Erkennung stummer `00`/`FF`-NAND-Busse)
  * **`phison`** – Phison (`PS2251-xx`/`PS23xx`, Read-Only `06 05` Controller-/Firmware-Info & `06 56` NAND-Flash-ID)
  * **`--force-driver <name>`** – für OEM-Sticks (z. B. Kingston, Transcend), deren Controller sich hinter einer fremden VID verbirgt
* **Externe NAND-Flash-ID-Datenbank (`--nand-db`):**
  * Unterstützt sowohl das mitgelieferte TSV-Format ([data/nand_db.tsv](data/nand_db.tsv) mit 50+ gängigen NAND-IDs) als auch das **`iTXTech/fdfdb`-JSON-Format** nativ in C (Longest-Prefix-Matching).
  * Lädt automatisch `./data/nand_db.tsv` und `~/.config/usb-flash-id/{nand_db.tsv,fdfdb.json}`, falls vorhanden.
* **Integrationsfreundlich:** Terminal-Output, `--raw` (Hexdumps inkl. Vendor-Antwort) und RFC-8259-konformes `--json`.

## Bauen & Testen

```bash
make
make test
```

## Benutzung

```bash
# Alle angeschlossenen USB-Massenspeicher analysieren (funktioniert ohne sudo)
./usb-flash-id

# Mit Live-SG_IO-Probing + Read-Only Vendor-Flash-ID-Abfrage (SMI / Phison)
sudo ./usb-flash-id --probe-vendor

# Rohdaten-Hexdumps inkl. Vendor-Antwort für Protokoll-Analyse / Forensik
sudo ./usb-flash-id --probe-vendor --raw

# OEM-Stick explizit mit Phison- oder SMI-Treiber abfragen
sudo ./usb-flash-id --device /dev/sda --probe-vendor --force-driver phison

# Externe iTXTech/fdfdb JSON- oder eigene TSV-Datenbank nutzen
./usb-flash-id --nand-db /pfad/zu/extra.json --decode-id 983e99b37af2

# Alle verfügbaren Read-Only-Controller-Treiber anzeigen
./usb-flash-id --list-drivers

# Maschinenlesbare JSON-Ausgabe (z. B. für Python/jq)
./usb-flash-id --json | jq .
```

## Roadmap

Siehe [docs/ROADMAP.md](docs/ROADMAP.md).
