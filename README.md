# usb-flash-id

Ein rein lesendes Linux-Diagnose- und Forensik-CLI (plus `libufid.so` Shared Library & Python-Binding) in C für USB-Flash-Speicher – inspiriert von *ChipGenius* und *Flash Drive Information Extractor*, gebaut ohne externe Abhängigkeiten direkt auf Linux `sysfs` und `<scsi/sg.h>` (`SG_IO`).

> **Sicherheit zuerst:** Dieses Tool arbeitet strikt **read-only** (`O_RDONLY`, ausschließlich `SG_DXFER_FROM_DEV` / `SG_DXFER_NONE`). Herstellerspezifische Flash-ID-Befehle werden zudem nur per explizitem Opt-in (`--probe-vendor`) ausgeführt.

## Features (v0.3.0)

* **Zero-Dependency C11 Binary + `libufid.so`:** Kompiliert direkt mit `gcc` und Linux-Standard-Headern (`<scsi/sg.h>`).
* **Funktioniert auch ohne `root`:** Liest USB-Deskriptoren, SCSI-INQUIRY, Blockgröße und SCSI-Fehlerzähler aus `/sys` aus.
* **Live-SCSI-Diagnose (`SG_IO`):** Mit Leserechten auf `/dev/sdX` bzw. `/dev/sgX` (z. B. `sudo`) werden zusätzlich `INQUIRY`, `TEST UNIT READY`, `READ CAPACITY(10)` und detaillierte **SCSI Sense Codes** abgefragt.
* **Read-Only Controller-Treiber (`--probe-vendor`):**
  * **`smi`** – Silicon Motion (`SM325x`/`SM326x`/`SM328x`, Read-Only `F0 06` / `F0 20` Flash-ID-Abfrage, inkl. Erkennung stummer `00`/`FF`-NAND-Busse)
  * **`phison`** – Phison (`PS2251-xx`/`PS23xx`, Read-Only `06 05` Controller-/Firmware-Info & `06 56` NAND-Flash-ID)
  * **`--force-driver <name>`** – für OEM-Sticks (z. B. Kingston, Transcend), deren Controller sich hinter einer fremden VID verbirgt
* **Externe NAND-Flash-ID-Datenbank (`--nand-db`):**
  * Unterstützt sowohl das mitgelieferte TSV-Format ([data/nand_db.tsv](data/nand_db.tsv) mit 50+ gängigen NAND-IDs) als auch das **`iTXTech/fdfdb`-JSON-Format** nativ in C (Longest-Prefix-Matching).
  * Lädt automatisch `./data/nand_db.tsv` und `~/.config/usb-flash-id/{nand_db.tsv,fdfdb.json}`, falls vorhanden.
* **Nahtlose Python- & Skript-Integration:**
  * RFC-8259-konformer `--json`-Output **und** `libufid.so` ([include/ufid_api.h](include/ufid_api.h)) + Zero-Dependency-Wrapper ([bindings/python/ufid.py](bindings/python/ufid.py)).
* **Protokoll-Forensik (`tools/usbmon_cdb.py`):**
  * Dekodiert Linux-`usbmon`-Captures und extrahiert USB-Mass-Storage-CBW/CDB-Pakete inkl. CSW-Status – ideal, um sicher neue Controller-Protokolle (z. B. Alcor, Chipsbank) zu verifizieren.
* **System-Installation & Packaging:** Manpage ([man/usb-flash-id.1](man/usb-flash-id.1)), `make install` und Arch/Omarchy-Vorlage ([packaging/PKGBUILD](packaging/PKGBUILD)).

## Bauen, Testen & Installieren

```bash
make          # baut usb-flash-id + libufid.so
make test     # startet C-Unit-Tests + Python-libufid- & usbmon-Tests
sudo make install
```

## Benutzung

```bash
# Alle angeschlossenen USB-Massenspeicher analysieren (funktioniert ohne sudo)
./usb-flash-id

# Mit Live-SG_IO-Probing + Read-Only Vendor-Flash-ID-Abfrage (SMI / Phison)
sudo ./usb-flash-id --probe-vendor --raw

# OEM-Stick explizit mit Phison- oder SMI-Treiber abfragen
sudo ./usb-flash-id --device /dev/sda --probe-vendor --force-driver phison

# Externe iTXTech/fdfdb JSON- oder eigene TSV-Datenbank nutzen
./usb-flash-id --nand-db /pfad/zu/extra.json --decode-id 983e99b37af2

# Aus Python direkt über libufid.so nutzen
python3 -c 'import sys; sys.path.insert(0, "bindings/python"); import ufid; print(ufid.scan_devices())'

# Linux usbmon-Traffic auf Vendor-SCSI-CDBs untersuchen
sudo cat /sys/kernel/debug/usb/usbmon/1u | python3 tools/usbmon_cdb.py --vendor-only
```

## Status & Hardware-Feedback

`usb-flash-id` ist ein frühes Release (`v0.3.0`). Alle `sysfs`-/Standard-`SG_IO`-Diagnosen, der externe TSV-/`fdfdb`-Decoder, `libufid.so` sowie die Binärparser der `--probe-vendor`-Treiber (`smi`, `phison`) sind strikt read-only implementiert und per C-, Python- und ASan/UBSan-Tests geprüft.

Da sich Vendor-SCSI-Antworten je nach Controller-Revision unterscheiden können, sind Hardware-Reports (z. B. `sudo ./usb-flash-id --probe-vendor --raw` oder anonymisierte `usbmon_cdb.py`-Mitschnitte von Silicon-Motion-, Phison-, Alcor- oder Chipsbank-Sticks) als Issues oder Pull Requests sehr willkommen!

## Lizenz

MIT – siehe [LICENSE](LICENSE).

## Roadmap

Siehe [docs/ROADMAP.md](docs/ROADMAP.md).
