# DLG1 Dialogue Package

`DLG1` is the host-converted dialogue data package written by
`tools/build_dialogue.py`. It follows Morrowind's `DIAL`/`INFO` records and
keeps speaker filters and response conditions for runtime evaluation. The
package preserves each INFO `INAM` identifier so the runtime can locate its
speaker-specific compiled `BNAM` result script in MWS1. Version 8 also carries
the actor's `SCRI` ID so the runtime can start its staged actor script. Version
9 adds the eight base NPC attributes from `NPDT` for script queries and combat
stat initialization. Version 10 adds NPC health, fatigue, and Hand-to-Hand;
auto-calculated NPC values use current host-side rules that still need comparison with OpenMW. Version 11
adds creature combat skill and three native attack damage ranges from `CREA` `NPDT`.
Version 12 adds the NPC's OpenMW-selected combat weapon and ammunition IDs
from its inventory. Version 13 adds the selected ammunition's stack count; `-1`
means the actor has unlimited or restocking ammunition.
The record model and
INFO `PNAM` ordering follow MW3DS's GPL-3.0-or-later dialogue
converter and OpenMW's ESM3 dialogue definitions; see [LICENSE](../LICENSE).

All integers and offsets are little-endian. Strings are CP1252, NUL-terminated.
Offsets are absolute from the beginning of the package.

| Structure | Layout | Size |
| --- | --- | ---: |
| Header | `<4sIIIIIIII`: magic `DLG1`, version `13`, topic count, response count, condition count, speaker count, global count, speaker/topic link count, topic table offset | 36 |
| Topic | `<IIII`: name offset, DIAL type, first response index, response count | 16 |
| Response | `<IIIIiiiiiiiiII`: text offset, sound offset, first condition index, condition count, disposition, speaker ID/race/class/faction/cell offsets, sex, rank, INFO ID offset, flags | 56 |
| Condition | `<BBHfI`: kind, operator, function code, comparison value, name offset | 12 |
| Speaker v9 | `<IIIIIIiiiiiiiiiII8i`: ID/race/class/faction/display-name/script-ID offsets, sex, rank, disposition, creature flag, level, fight, hello, alarm, flee, first topic link, topic link count, eight base attributes | 100 |
| Speaker v10 | `<IIIIIIiiiiiiiiiII11i`: v9 fields, current base health, fatigue, Hand-to-Hand | 112 |
| Speaker v11 | `<IIIIIIiiiiiiiiiII18i`: v10 fields, creature combat skill, three minimum/maximum attack ranges | 140 |
| Speaker v12 | `<IIIIIIiiiiiiiiiII18iII`: v11 fields, combat weapon and ammunition string offsets | 148 |
| Speaker v13 | `<IIIIIIiiiiiiiiiII18iIIi`: v12 fields, ammunition count | 152 |
| Speaker/topic link | `<I`: topic table index | 4 |
| Global | `<If`: ID offset, initial value after the ESM's short/long integer conversion | 8 |

Response flag bit 0 marks a journal quest title INFO (`QSTN`); other bits must be
zero. For Journal-type DIAL records, the response disposition field carries
the entry stage from INFO `DATA`.

The topic table begins at the header offset and is sorted case-insensitively by
topic ID for binary search. The response table follows the topic table, then
the condition, ID-sorted speaker, speaker/topic link, ID-sorted global tables,
and shared string data. Each speaker's link range contains the sorted topic
indexes that have at least one INFO whose static speaker filters match. Runtime
still evaluates cell and other response conditions before presenting a topic. Topic
response ranges and response condition ranges are indexes into their respective
tables. An empty speaker filter string means no filter; sex and rank of `-1`
mean unrestricted. Condition kind and operator are the original one-byte
Morrowind codes. Function conditions use the function code field; named
conditions use the name string offset.
The PSP reader accepts versions 7 through 13; version 7 rows have no script-ID
field and therefore do not start actor scripts. Versions before 9 have no
attributes; versions before 10 have no combat stats and use runtime fallbacks.

Pass each staged cell manifest to keep the actor and topic index limited to the
content being packaged, for example:

```sh
python3 tools/build_dialogue.py /path/to/Morrowind build/dialogue.dlg \
  --cell-manifest build/cell-assets/imperial-prison-ship/manifest.json \
  --cell-manifest build/cell-assets/seyda-neen-census-and-excise-office/manifest.json
```

The converter currently reads the base `Morrowind.esm`; plugin load-order
merging and script-modified global state are still pending.
`src/components/dialogue/dlg1.c` provides a bounded PSP reader that keeps the
package on disk and reads topics, response rows, conditions, speaker metadata,
speaker/topic links, and strings on demand. `src/components/dialogue/select.c` applies INFO ordering,
speaker identity and cell filters, disposition thresholds, and supported
condition comparisons. `Item` checks use the player's current inventory,
matching OpenMW's `Function_Item` behavior. Player level, attributes, skills,
dynamic stats, gender, same-sex/same-race, and actor health-percent conditions
are evaluated from runtime state. Initial global values and base NPC/creature level and
AI dialogue fields come from the ESM; NPC attributes are exported for script
queries, and NPC `GetHealth` uses the Strength/Endurance average. Creature
Creature combat attributes, health, fatigue, hit skill, and damage ranges are
read from their ESM records. `Local` and `NotLocal` read the current actor
script's named VM locals. Faction membership, several diseases/effects, and
other condition families remain unavailable or partial.
The initial NPC
conversation interaction targets placed actors with a forward cone and static
collision line-of-sight check. Square checks Greeting 0 through Greeting 9 in
order, then opens the list of available filtered topics. Up/Down browses the
list, Square selects a topic and displays its first currently matching INFO,
and Circle returns to topics or ends the conversation. Player faction ranks,
dynamic effect state, and several other dialogue conditions remain
unimplemented.
`stage_psp_cells.py --dialogue build/dialogue.dlg` copies the package to
`data/dialogue.dlg`; the PSP opens it at startup and reports its topic,
response, speaker, and global counts in `boot.log`.
