# Feinschliff: aktive Pillen und Schriftstufen wie Longpath (2026-11-30)

- **Aktive Pillen** sind jetzt gelb wie in Longpath, nicht mehr flach
  `#f0a82c`. Die Werte stammen aus `StyleConstants.h` (`aktivGelb`):
  - Verlauf `#f0b44c` → `#d18f2a`,
  - Rand `#f5c56a`,
  - Oberkante `#f7d189`, wie Longpath per `shiftL` +16 berechnet,
  - Schrift `#17130a`.
- Dieselbe Form haben jetzt auch der aktive Reiter im Combined-Panel und
  der stummgeschaltete Lautsprecher.
- **Schriften:** Die acht Stellen mit 12 px stehen jetzt auf der Stufe
  `--f-small` (11 px). Das ist Longpaths Leiter mit 9, 11, 13, 16, 22 und
  38 px.
- **Hintergründe** stimmten schon (`#08080a`, `#0c0c0e`, `#050507`),
  daran ist nichts geändert.

![Pillen](pillen-gelb-wie-longpath.png)
