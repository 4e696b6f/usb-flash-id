# Roadmap – `usb-flash-id`

## Session 1 (Abgeschlossen – v0.1.0): Fundament & Diagnose-CLI
- [x] Eigenständiges C11-Projekt ohne externe Abhängigkeiten (`gcc` + `make`)
- [x] `sysfs`-Discovery für USB-Massenspeicher (inkl. Geräten mit `0 B` / ROM-Mode ohne Block-Partition)
- [x] Strikte Read-Only `SG_IO`-Schicht (`INQUIRY`, `TEST UNIT READY`, `READ CAPACITY(10)`, Sense-Code-Decoder)
- [x] Controller-Identifikation (VID/PID + SCSI-Signatur) und Zustands-/ROM-Mode-Diagnose
- [x] NAND-Flash-ID-Decoder (`--decode-id`) mit JEDEC/ONFI-Herstellertabelle und Beispiel-Datenbank
- [x] Modulare Controller-Plugin-Schnittstelle (`ufid_controller_driver_t`) für Session 2
- [x] Human-Readable-, `--raw`- und `--json`-Ausgabe + Unit-Tests

## Session 2 (Geplant – v0.2.0): Controller-Plugins für Live-NAND-Flash-ID
- [ ] **Phison-Treiber (`src/drivers/phison.c`):** Verifizierte Read-Only-Vendor-CDBs (`0x06` Info/Flash-ID) für `PS2251-xx`
- [ ] **Silicon-Motion-Treiber (`src/drivers/smi.c`):** Verifizierte Read-Only-Vendor-CDBs (via `usbmon`/Wireshark-Capture verifiziert, strikt `SG_DXFER_FROM_DEV`) für `SM3257`/`SM3259`/`SM3267`/`SM3281`
- [ ] `--probe-vendor`-Flag (explizites Opt-in für herstellerspezifische Read-Only-Abfragen)
- [ ] Externer Datenbank-Loader für `iTXTech/fdfdb` (JSON/CSV)

## Session 3 (Geplant – v0.3.0): Härtung, Forensik & Packaging
- [ ] Weitere Controller-Familien (Alcor Micro, Chipsbank, FirstChip)
- [ ] `usbmon`-Capture-Hilfsskript / Protokoll-Inspektor
- [ ] Manpage, Arch/PKGBUILD-Vorlage und optionale Shared Library (`libufid.so`) für Python-Bindings
