# Roadmap – `usb-flash-id`

## Session 1 (Abgeschlossen – v0.1.0): Fundament & Diagnose-CLI
- [x] Eigenständiges C11-Projekt ohne externe Abhängigkeiten (`gcc` + `make`)
- [x] `sysfs`-Discovery für USB-Massenspeicher (inkl. Geräten mit `0 B` / ROM-Mode ohne Block-Partition)
- [x] Strikte Read-Only `SG_IO`-Schicht (`INQUIRY`, `TEST UNIT READY`, `READ CAPACITY(10)`, Sense-Code-Decoder)
- [x] Controller-Identifikation (VID/PID + SCSI-Signatur) und Zustands-/ROM-Mode-Diagnose
- [x] NAND-Flash-ID-Decoder (`--decode-id`) mit JEDEC/ONFI-Herstellertabelle und Beispiel-Datenbank
- [x] Human-Readable-, `--raw`- und `--json`-Ausgabe + Unit-Tests

## Session 2 (Abgeschlossen – v0.2.0): Controller-Plugins & Externe NAND-DB
- [x] **Phison-Treiber (`src/drivers/phison.c`):** Read-Only `06 05` Info-Block & `06 56` NAND-Flash-ID für `PS2251-xx`/`PS23xx`
- [x] **Silicon-Motion-Treiber (`src/drivers/smi.c`):** Read-Only `F0 06` / `F0 20` Flash-ID-Abfrage für `SM325x`/`SM326x`/`SM328x` (inkl. Bus-Stille-Erkennung `00`/`FF`)
- [x] `--probe-vendor`, `--force-driver <name>` und `--list-drivers` CLI-Flags
- [x] Externer Datenbank-Loader (`src/nand_db.c`) für TSV (`data/nand_db.tsv`) **und** `iTXTech/fdfdb` JSON-Dateien (`--nand-db`)
- [x] Erweiterte Unit-Tests für TSV/fdfdb-Parser und Phison-/SMI-Binärparser

## Session 3 (Abgeschlossen – v0.3.0): Library, Python-Binding, Forensik & Packaging
- [x] Shared Library (`libufid.so`) mit ABI-stabiler C-API ([include/ufid_api.h](include/ufid_api.h))
- [x] Zero-Dependency Python-Binding ([bindings/python/ufid.py](bindings/python/ufid.py)) via `ctypes` + CLI-Fallback
- [x] Linux-`usbmon` CBW/CDB & CSW Protokoll-Inspektor ([tools/usbmon_cdb.py](tools/usbmon_cdb.py)) zur sicheren Verifikation neuer Controller-Protokolle
- [x] Manpage ([man/usb-flash-id.1](man/usb-flash-id.1)), `make install` (`PREFIX`/`DESTDIR`), systemweite DB-Suche und Arch/Omarchy `packaging/PKGBUILD`

## Ausblick (v0.4.0+): Community & weitere verifizierte Controller
- [ ] Weitere Controller-Treiber (z. B. Alcor `AU698x`, Chipsbank `CBM209x`, FirstChip) nach sicherer `usbmon`-Capture-Verifikation an echten Test-Sticks
