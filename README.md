# usb-flash-id

[![CI](https://github.com/4e696b6f/usb-flash-id/actions/workflows/ci.yml/badge.svg)](https://github.com/4e696b6f/usb-flash-id/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A strictly read-only Linux CLI diagnostic & forensics tool (plus `libufid.so` shared library and zero-dependency Python binding) written in pure C11 for USB flash drives — inspired by *ChipGenius* and *Flash Drive Information Extractor*, built directly on Linux `sysfs` and `<scsi/sg.h>` (`SG_IO`) with zero external dependencies.

> **Safety first:** Every operation is strictly **read-only** (`O_RDONLY`, `SG_DXFER_FROM_DEV` / `SG_DXFER_NONE` only). No write, format, erase, or firmware flashing commands exist anywhere in the codebase. Vendor-specific SCSI Flash-ID probes require explicit opt-in (`--probe-vendor`).

## Features (`v0.3.0`)

* **Zero-dependency C11 binary + `libufid.so`:** Builds cleanly with `gcc` and standard Linux headers (`<scsi/sg.h>`).
* **Works without `root`:** Enumerates USB descriptors, SCSI INQUIRY data, block capacity, and kernel SCSI I/O error/timeout counters directly from `/sys` (including broken/Mask-ROM sticks exposing `0 B` or no block node).
* **Live SCSI diagnostics (`SG_IO`):** With read permission on `/dev/sdX` or `/dev/sgX` (e.g. via `sudo`), issues standard `INQUIRY`, `TEST UNIT READY`, `READ CAPACITY(10)`, and decodes Fixed & Descriptor **SCSI Sense Codes** (`SK/ASC/ASCQ`).
* **Controller & ROM-mode heuristics:** Identifies major USB flash controller families (Silicon Motion, Phison, Alcor Micro, SanDisk/WD, Chipsbank, FirstChip, Skymedi, Innostor, etc.) and automatically flags Mask-ROM / 0-byte fallback states (such as `090c:3259` `SM3259AA MEMORY BAR`).
* **Opt-in read-only vendor Flash-ID drivers (`--probe-vendor`):**
  * **`smi`** — Silicon Motion (`SM325x`/`SM326x`/`SM328x`, read-only `F0 06` / `F0 20` Flash-ID query, with silent `00`/`FF` NAND bus detection)
  * **`phison`** — Phison (`PS2251-xx`/`PS23xx`, read-only `06 05` controller/firmware info & `06 56` NAND Flash ID)
  * **`--force-driver <name>`** — target OEM-rebranded sticks (e.g. Kingston, Transcend) whose controller sits behind an OEM VID
* **External NAND Flash ID database (`--nand-db`):**
  * Built-in zero-dependency parsers for both TSV ([data/nand_db.tsv](data/nand_db.tsv), 50+ common NAND IDs included) and **`iTXTech/fdfdb` JSON** files with longest-prefix matching.
  * Automatically loads `./data/nand_db.tsv`, `/usr/local/share/usb-flash-id/nand_db.tsv`, `/usr/share/usb-flash-id/nand_db.tsv`, and `~/.config/usb-flash-id/{nand_db.tsv,fdfdb.json}` when present.
* **Script & Python integration:**
  * RFC 8259 compliant `--json` output, raw hex dumps via `--raw`, ABI-stable shared library `libufid.so` ([include/ufid_api.h](include/ufid_api.h)), and zero-dependency `ctypes` Python wrapper ([bindings/python/ufid.py](bindings/python/ufid.py)).
* **Protocol forensics (`tools/usbmon_cdb.py`):**
  * Decodes Linux `usbmon` captures into USB Mass Storage CBW/CDB commands and correlated CSW statuses — ideal for safely verifying new vendor SCSI protocols (e.g. Alcor, Chipsbank) from VM/tool captures.
* **Packaging:** Manpage ([man/usb-flash-id.1](man/usb-flash-id.1)), `make install` (`PREFIX`/`DESTDIR`), and Arch Linux [packaging/PKGBUILD](packaging/PKGBUILD).

## Build, Test & Install

```bash
make          # builds usb-flash-id and libufid.so
make test     # runs C unit tests, Python libufid.so binding tests, and usbmon_cdb tests
make asan     # runs unit tests under AddressSanitizer + UndefinedBehaviorSanitizer
sudo make install
```

## Usage

```bash
# Scan all attached USB mass-storage / flash-controller devices (no root required)
./usb-flash-id

# Run live SG_IO diagnostics + read-only vendor Flash-ID probe with raw hex dumps
sudo ./usb-flash-id --probe-vendor --raw

# Force a specific read-only driver on an OEM-rebranded USB stick
sudo ./usb-flash-id --device /dev/sda --probe-vendor --force-driver phison

# Decode a raw NAND Flash ID using an external iTXTech/fdfdb JSON or TSV database
./usb-flash-id --nand-db /path/to/extra.json --decode-id 983e99b37af2

# List compiled-in read-only controller drivers
./usb-flash-id --list-drivers

# Machine-readable JSON output
./usb-flash-id --json | jq .

# Use directly from Python via libufid.so
python3 -c 'import sys; sys.path.insert(0, "bindings/python"); import ufid; print(ufid.scan_devices())'

# Inspect Linux usbmon captures for vendor-specific SCSI CDBs
sudo cat /sys/kernel/debug/usb/usbmon/1u | python3 tools/usbmon_cdb.py --vendor-only
```

## Status & Hardware Feedback

`usb-flash-id` is an early release (`v0.3.0`). All `sysfs` and standard `SG_IO` diagnostics, the TSV/`fdfdb` database loader, `libufid.so`, and the `--probe-vendor` binary parsers (`smi`, `phison`) are strictly read-only and verified via C, Python, and ASan/UBSan tests.

Because vendor SCSI response layouts can vary across controller revisions, hardware reports (e.g. `sudo ./usb-flash-id --probe-vendor --raw` or anonymized `usbmon_cdb.py` captures from Silicon Motion, Phison, Alcor, or Chipsbank drives) are very welcome via Issues or Pull Requests!

## License

MIT — see [LICENSE](LICENSE).

## Roadmap

See [docs/ROADMAP.md](docs/ROADMAP.md).
