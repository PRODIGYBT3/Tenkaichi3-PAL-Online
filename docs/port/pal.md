# The European disc (SLES-54945) as the only disc

The port is the USA program (SLUS-21678) compiled for PC. This fork lets it be set up from the European disc
alone. The state of that work, with what was checked and what was not, is in `PROGRESS.md` at the top of the
repository; this page is how to use it.

## Setting up

From source (Linux, or Windows with Python 3):

```
python3 port/tools/pal/install_pal.py <your SLES-54945 image.iso>      # writes gamedata/
```

or, on Linux, the whole wizard: `python3 install.py --iso <image.iso>` (it notices the European disc, sets up the
data with `install_pal.py` and builds the program from the blank data tables).

With a release folder: start the setup window and choose the European image as the disc image; it does the same
steps without Python (`port/setup/native.cpp`, numbers from `port/setup/pal_tab.h`).

## What happens to the disc's contents

- `SLES_549.45` is packed with SjCRUNCH v0.3 (LZO1X); it is unpacked as its own loader does.
- The port's data tables (the USA program's addresses, `port/data`) are found in the European program
  (`port/tools/pal/map_exe.py`) and copied to the USA places; the names of the archives and of the program in
  them are turned back to the USA ones (`pzs3eu*` → `pzs3us*`, `SLES_549.45` → `SLUS_216.78`).
- The archives are written in the USA numbering (`port/tools/pal/sles54945_afs_map.json`): an entry that is
  identical on both discs is taken as it is (45 485 of 68 601), the others from the same place in the European
  archive (the European version of that file).
- `gamedata/disc/PAL.txt` says all this and carries the checksum the game computes from these tables; the game
  accepts the European data only when that checksum is named there (`Port_PalDataAccepted`, `port/src/plat_mem.c`).

## Limits known now

- The data cannot match the USA release (see PROGRESS.md, stage 2). Online play (upstream's lobbies, quick match,
  by address, rollback: unchanged) compares the two players' gameplay fingerprints (`port/src/plat_fprint.c`,
  `net.c`) and refuses a match when they differ: two PAL installs made from the same image have the same data;
  a PAL install and a USA install are expected to be refused as "not this game's data" wherever the gameplay
  files differ. Not tried yet.
- 21 small tables (about 1.7 KB) are placed by a guess; numbers that name archive files inside the tables may still
  be in the European numbering.
- On the image this was made with, the English battle voices of PZS3EU2 are 202-byte stubs.
- Any image of SLES-54945 is taken: `SLES_549.45` as a plain ELF (the retail layout) or packed with SjCRUNCH v0.3
  (re-packed images). What is checked is the European program's data tables after reading it (SHA-1 of the table
  image) and the archives' entry counts (2 / 3650 / 65201). The setup window needs the tables to be exactly the
  known ones; `install_pal.py` also places them on a European program whose tables differ (by search, reported
  in PAL.txt as not verified). Another packer than SjCRUNCH v0.3, or another archive layout, is refused with a
  message.
