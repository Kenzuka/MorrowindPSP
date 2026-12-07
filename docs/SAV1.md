# SAV1 Save Data

`SAV1` is the runtime's provisional save format. The PSP runtime has ten fixed
slots at `ms0:/PSP/GAME/MorrowindPSP/data/save01.sav` through `save10.sav`.
Press R in the game to open the save/load menu; use Left/Right while Save or
Load is selected to choose a slot. The title menu's Load Game screen lists
available slots. Existing `save01.sav` installations remain compatible.
This is not OpenMW save compatibility: the format stores only the bounded
runtime state listed below and does not serialize the complete OpenMW world,
GUI, mechanics, or mod state.

The 16-byte header is `<4sIII`: magic `SAV1`, version `25`, payload byte count,
and CRC-32/ISO-HDLC of the payload. All numbers are little-endian. Strings use
a 16-bit byte length followed by CP1252 bytes without a terminator. The
payload stores, in order:

- Cell name, staged mesh path, exterior/grid state, world position, and yaw.
- Player race/class indexes, sex, level, attributes, skills and their partial
  use progress, level progress, per-attribute skill increase counts and the
  fractional health gain and rest recovery remainders, and
  current/max health, magicka, and fatigue.
- Inventory stacks, journal quest indexes and visible entries, learned topics,
  actors already spoken to, and the MWS1 global values in package order.
- Up to 512 VM script instances, each with its script name, instance name
  (version 21 and later), active state, and up to 64 numeric locals.
  Actor instances use `<cell>#<content-file index>#<reference number>#<actor id>` as their instance
  name, so actors that share a script keep separate locals.
- Up to 2,048 placed actors across visited staged cells, identified by
  content-file index, ESM reference number, and object ID,
  with position, rotation, any active `AITravel` destination, disabled state,
  bounded `AIWander` state, combat status, remaining ammunition, whether the
  actor initiated the fight, and active guard pursuit of the player.
- Up to 64 changed placed-container inventories, keyed by content-file index,
  reference number,
  cell, and base container ID. Only containers the player has taken from are
  stored; untouched containers are rebuilt from the container catalog when
  opened. When the runtime cache is full, untouched containers are forgotten
  first; a changed container is forgotten only when all cached containers
  are changed, and the player sees a message when that happens.
- Up to 2,048 sparse reference-state entries keyed by content-file index and
  ESM reference number. Version 24 stores keyed-door unlock and trap-disarmed
  flags, so those changes survive save/load and cell reload. Entries use the
  plugin identity established by the current content load order.
- Version 25 appends the selected birthsign ID and up to 64 learned spell IDs.
  Race and birthsign powers are rebuilt from content records; the learned list
  also accepts scripted `AddSpell`/`RemoveSpell` changes.

Version 25 appends the birthsign and learned-spell fields; versions 1–24 load
with no birthsign and no learned spells. Version 24 appends the sparse
reference-state table; versions 1–23 load with no changed reference states. Version 23 stores each changed container's content-file index; versions 1–22
load that field as zero. Version 22 stores each actor's content-file index; versions 1–21 load that
field as zero. Version 21 stores each script instance's name, so named actor instances keep
their locals across saves. Version 20 and older saves load with the instance
name set to the script name, which matches the earlier one-instance-per-script
behavior.

Version 1 saves remain readable and retain the MWS1 package's initial global
values. Version 2 saves restore globals but have no script locals. Version 3
adds script locals; version 4 adds actor transforms and travel targets;
version 5 adds actor disabled state; version 6 adds `AIWander` runtime state;
version 7 preserves the active `AIWander` command latch, and version 8 adds
actor disposition, fight, and hello values. Version 9 adds per-skill progress;
version 10 adds level progress, attribute skill increase counts and fractional
health gain remainder; version 11 adds rest recovery remainders. Older
versions load the added counters as zero. Version 12 stores actor health and
fatigue values so combat damage survives a save/load cycle. Version 13 stores
the equipped weapon ID; version 14 stores actor hostility so retaliation and
pursuit continue after loading; version 15 stores the equipped armor item IDs
for all eleven ESM armor types. Version 16 stores remaining NPC ammunition
alongside the actor's social and combat state. Older saves load with empty
armor slots. Version 17 saves changed inventories for up to 16 cached
containers; older saves load with no changed container inventories. Version 18
stores the player's crime bounty; older saves load with bounty zero. Version 19
stores which actors initiated combat, separate from player-caused hostility;
older saves load with that flag clear. Version 20 stores guard pursuit state;
older saves load without an active pursuit. Actor state is retained in memory
when changing cells and restored when a visited cell is loaded again; the save
format's actor table remains append-compatible and now accepts up to 2,048
entries. The
payload is bounded to 2 MiB and checked before applying. A save with every
table at its limit (including 64 full containers and 2,048 actors) measures
1,260,979 bytes; `tests/test_sav1_worst_case.c` keeps that case under the bound. Writes
go to a temporary sibling file; the
completed file replaces the slot only after its checksum and payload have been
written. Trap effects and trap-trigger behavior are not implemented; an
undisarmed trap blocks door teleportation. Actor animation, lockpicking, and
other changed world objects are not stored yet. Reference identities are not
remapped after plugin load-order changes.
