# DOA3 costumes in the Model Viewer: research

Research notes for drawing a Dead or Alive 3 costume model on Player 1's girl
in the [Model Viewer](model-viewer.md), read at runtime from the player's own
DOA3 disc. Nothing here is implemented yet. No game bytes, asset names or
numeric table contents are recorded: only addresses, layouts and counts.

Executables:

| Game | Title id | Version | Notes |
|---|---|---|---|
| DOAXVB (USA) | `0x54430007` | `0x11106` | the verified executable the runtime targets |
| DOA3 | `0x54430001` | `0x1` | region mask 7 (all regions); the disc's `default.xbe` |

Addresses below are guest virtual addresses in each game's own executable.
All were read by static disassembly; none were observed live.

## 1. How DOAXVB loads a girl

### One index space over two archives

The loader addresses archive entries with one 16-bit number. Numbers 0 to 256
are `datadvd.afs` entries; numbers from 257 are `datahdd.afs` entry
`number - 257`. Checked over every swimsuit record in the executable: all 6,295
model and companion numbers land on the expected kind of entry under this rule.

Model entries are XPR files whose first word is not the usual magic; the
`MDL` user record still starts at file offset 20. Companion entries begin with
the five-word header described in
[model-format.md](wayfinder/research/model-format.md).

### The loader task and its three per-slot loaders

The loader task (`0x000A0530`) calls `0x000A0910` each turn, which moves on,
for each of the four slots: `0x000A0C90` (body), `0x000A0F90` (motion) and
`0x000A1E80` (swimsuit), then other loaders. Each request reads two archive
entries through `0x000A2DB0` (number in SI, destination in EDI) and waits on
`0x000A3020` before binding.

Per-slot buffers live in a 0x44-byte record at `0x4D9308 + slot * 0x44`:

| Offset | Holds |
|---|---|
| `+0x00`, `+0x04` | motion entries (bank and its companion) |
| `+0x08`, `+0x0C` | body model, body companion |
| `+0x10`, `+0x14` | swimsuit model, swimsuit companion |
| `+0x20`..`+0x2C` | body companion sections (`+4`, `+8`, `+0x10`, `+0xC` of its header) |
| `+0x38`..`+0x40` | swimsuit companion sections (`+4`, `+8`, `+0xC`) |

The `+8` section of each companion is the draw program; `0x00056D60` (slot in
ESI) reads both programs and the slot's bone bank while building her draw
list in a per-slot buffer at `0x4256F8 + slot * 0x1B668`.

**Body** (`0x000A0C90`). Request record `0x5DEA8E + slot * 6`: `+0` phase
(`0xFF` idle), `+2` character, `+3` body variant; asked for by `0x000A0E00`
(character in BL, variant in CL). The pair of entry numbers comes from the
list at `[0x2FB204 + character * 8]`, 4 bytes per variant (model, companion),
six variants per girl, all in `datadvd.afs`. When both are read the model's
XPR resources are registered (`0x0017F8E0`, EAX 0, descriptor block
`0xB35E80 + slot * 0x48`) and `0x00062820` binds the companion: it decodes the
companion header (`0x000627B0`), stores the character's skeleton pointer (see
2) at `0x4C974C + slot * 12`, records the sections above, builds the draw
records (`0x00062D40`), the morph sets (`0x00066020`, see
[body-morph.md](body-morph.md)) and the joint pieces (`0x000672B0`, see
[body-joints.md](body-joints.md)), and selects a per-character table at
`0x4C9858 + slot * 16 + 8` through a switch on the character.

The body model is the whole girl outside her swimsuit: skin, head, face and
hair. Her hands, face and chest are morphed meshes in it.

**Motion** (`0x000A0F90`). Request record `0x5DEAA6 + slot * 6`; entry pairs
from `[0x2FB200 + character * 8]`, three variants. `0x000A04C0` turns the
bank's offset list into pointers and prepares the second entry (`0x000AF110`).

**Swimsuit** (`0x000A1E80`). Request record `0x5DEBD0 + slot * 16`, as in
`suit_switch_adapter.c`; asked for by `0x000A2060`, released by `0x000A2260`.
The suit's records are found by `0x000A0170` (suit in DX, character in AL):
`[0x315F88 + suit * 4]` points at a list of 12-byte records, ended by a mask of
`0xFFFFFFFF`:

| Offset | Holds |
|---|---|
| `+0` | mask of characters (the bit for character c is the word at `0x2F5F78 + c * 4`; `0x40000000` and `0x80000000` stand for the special numbers 0xFE and 0xFF) |
| `+4` | model entry number (`0xFFFF`: none) |
| `+6` | companion entry number |
| `+8` | further words, unread here |

The first record whose mask has the character's bit is used. Girls of similar
build share a record, so several suits use one model for two girls. A suit the
girl cannot wear falls back to her default suit, `[0x2758A4 + girl * 4]`,
where girl is the byte at `0x2F5F54 + character`. When read, the model is
registered (`0x0017F8E0`, EAX 1, descriptor `0xB36BA0 + slot * 0x48`) and
`0x00062A70` binds the companion like the body's (draw records, then
`0x0005F050`, `0x0005FC10` and `0x000662B0` for the suit's morph sets).

Girls are characters 1, 5, 7, 12, 13, 14, 15 and 20 (bits `0x01`..`0x80`).
Character 10 has a skeleton of its own; other numbers share a default one.

## 2. DOAXVB skeleton tables

The bind builder `0x000AF3E0` (character in EAX, destination bank in EDI) walks
one byte stream at `0x2CFCF0`, shared by every character, 34 bytes long:

- a value below 254 translates the current matrix (`0xA24190`) by offset
  vector `value` (`0x0017B320`) and stores it in bank slot `value`;
- 254 makes slot `next byte` the current matrix;
- 255 ends the stream.

It builds 24 joints. The offsets are per character: `[0x2D0C18 + character *
4]` points at 24 vectors of four floats (0x180 bytes; the fourth float is
zero). The blocks run from `0x2CFD18`, one per girl and one for character 10;
other characters point at a default block. A per-character scale factor sits
at `0x2D11A0 + character * 4` (used by `0x000B0150`).

Per-actor skeleton state is `0x5E5FE8 + slot * 0x180` (its `+0x10` holds the
offset table pointer); the 32-slot bone bank is `0x4D3650 + slot * 0x800`,
with a second bank at `0x4D72F0 + slot * 0x800`. `0x000B01E0` builds the
skeleton each frame. Animation, IK and derived joints are described in
[model-format.md](wayfinder/research/model-format.md).

## 3. DOA3

### Archive and costume table

The root AFS archive has 1,102 entries; the file name pointer list at `0x307430`
is indexed by entry number. A costume is five consecutive entries: model (an
XPR with the usual magic and `MDL` at file offset 20), companion, then three
further files (one is a morph file of the kind DOAXVB keeps in a section);
those three are 16-byte placeholders in the costumes checked. Kasumi's first
costume is entries 296 (model) and 297 (companion).

The costume table at `0x308770` has 10-byte records (companion, model, and the
three others, `0xFFFF` for none), indexed by `costume * 25 + character`.
Unused slots repeat character 5's first costume. Costume numbers from `0x40`
come from another source at `0x4A0DF0` (indexed through `0x309CB8`).

DOA3 character numbers (0..24) as the tables use them: 0 to 9, 11 to 14, 18
to 20, 23 and 24 have costumes; 10, 15 to 17, 21 and 22 do not. Character 5 is
Kasumi.

### Loading a costume

`0x0007E9C0` (character, costume, slot) loads the model entry into the
buffer at `[0x4889B8 + slot * 0x1C]` and walks its XPR resources
(`0x000810A0` → `0x00080F10`), then loads the companion into `+8` of that
record and binds it with `0x00046B40`:

| Slot record offset | Holds |
|---|---|
| `+0x00` | model buffer |
| `+0x08` | companion buffer |
| `+0x0C`, `+0x10`, `+0x14` | companion sections from header words 2, 3, 4 |
| `+0x18` | section from header word 1 |

### The companion header

DOA3 hides some headers with a scheme different from DOAXVB's:

```text
k = 0 if word1 == 0x14 else word0 >> 5
section_i = word_i XOR k,  then k = (k * 5) // 7      for i = 1..4
```

Word 0's low five bits are flags (1 or `0x11` seen); `0x00046B40` sets its
top bit once bound. All 70 non-empty companions in the archive decode to
section 1 at `0x14` and increasing section offsets within the file.

Sections, by what they look like (Kasumi costume 0):

- section 1 (`0x14`): a short header and then a byte program with
  `0xF7`..`0xFE` codes among object numbers: likely the draw program;
- section 2: pairs of (1, offset);
- section 3: starts with the tag `LNK` and a version: likely joint pieces;
- section 4: an offset table.

None of these has been decoded. They are not laid out like DOAXVB's sections.

### The model record

DOA3's `OBJ` record is shorter than DOAXVB's: vertex count at `+0x10`, vertex
offset `+0x14`, index count `+0x18`, index offset `+0x1C` (file-relative),
no bounding sphere and no layout blocks; `+0x0C` holds two 16-bit counts.
Vertices are 32 bytes (no stored weights). Kasumi costume 0 has 72 objects
and 87 textures. DOAXVB's readers and draw records cannot take these as they
are.

### Skeleton

The per-character offsets are a pointer table at `0x32DE78`, indexed by
character number (25 entries). Each block is 17 vectors of four floats
(0x110 bytes), from `0x32C848` to `0x32DD88`; characters without costumes
share the last, and character 15 uses Kasumi's. Values are in the same units
as DOAXVB's (leg lengths about the same), but the joint set and order
differ.

There is no bind byte stream. The hierarchy is in code: `0x00091C30`
(player) places the root from block vector 0 through matrix-stack helpers
(`0x00155800`, `0x001557A0`, `0x00155740` rotations, `0x00154420` translate,
`0x00154690` store), then `0x0008F970` builds the rest (`0x0008E6B0` or
`0x0008EAE0`, `0x0008F400`, `0x0008F5A0`), reading the block from `+0x10`.
The bank is 23 matrices: `0x4785D0 + player * 0x5C0`. The player's character
is the byte at `0x484C49 + player * 0x68`.

## 4. Simplest seam for a prototype

Loading DOA3 files through DOAXVB's own loader does not work: the model
records, companion sections and skeleton differ. The smallest working path
keeps DOAXVB's girl, her animation and her bones, and replaces only what is
drawn for Player 1:

1. **Read.** A runtime module opens the DOA3 image (plain XDVDFS), reads
   `default.xbe` for the costume table and the root AFS archive's entries for the
   chosen costume (296/297 for Kasumi's first), into host memory. The path
   comes from a launcher setting; nothing is copied into the repository.
2. **Decode.** Readable code for the header XOR above, the `OBJ` records,
   the XPR textures (the runtime's texture model already reads XPR) and the
   section-1 draw program, which says which bone each object follows.
3. **Map bones.** A hand-written table from DOA3's 23 bank slots to DOAXVB's
   32, built by comparing the two hierarchies (DOAXVB's from the byte stream,
   DOA3's from `0x00091C30` and `0x0008F970`).
4. **Hide and draw.** In the viewer, skip Player 1's body and suit draws (the
   per-girl walk `0x00056D60`, slot 0, registered through
   `recomp_lookup_manual()` so slot 0 does nothing and others run the
   generated function), and draw the DOA3 objects with the D3D draw adapter,
   each object's world matrix taken from her live DOAXVB bank
   (`0x4D3650`) through the map. Joint pieces can follow
   [body-joints.md](body-joints.md)'s bend once section 3 is read.

Rigid objects with mapped bones are enough for a first picture; joints,
morphs and materials come after. Unknowns that decide whether this works:
the draw-program encoding in section 1, whether a DOA3 object is bound to
one bone or two (the two counts at `OBJ + 0x0C` suggest a split), and how far
DOA3's joints line up with DOAXVB's.

## 5. First milestone: per-player skins

The prototype that follows from this section is described in
[`doa3-skins.md`](doa3-skins.md).

The milestone is an Exhibition match with Kasumi and Hayabusa on one team
and Lei Fang in a DOA3 costume. In DOA3's tables Hayabusa is character 4
(first costume: model 265, companion 266, a hidden header that decodes) and
Lei Fang is character 12 (first costume: model 536, companion 537, plain
header).

### Skin the slot, not the character

Everything a girl is drawn with hangs off the **slot** (0 to 3), not the
character number:

| Per slot | Where | Set by |
|---|---|---|
| model and companion buffers, sections | `0x4D9308 + slot * 0x44` | the loaders in 1 |
| XPR resources | `0xB35E80` / `0xB36BA0 + slot * 0x48` | `0x0017F8E0` |
| draw list | `0x4256F8 + slot * 0x1B668` | `0x00056D60` |
| skeleton offsets pointer | `0x4C974C + slot * 12` and `0x5E5FE8 + slot * 0x180 + 0x10` | `0x00062820`, `0x000B0150` (read by `0x00063000`, `0x000B3740`) |
| bone banks | `0x4D3650` / `0x4D72F0 + slot * 0x800` | `0x000B01E0` |

The character number at `0x4D6FF0 + slot * 0xBC + 1` is read in about 90
places (voices, menus, motion, the per-character switch in `0x00062820`).
A skin should leave it alone: the slot stays a real girl to the match, and
only her drawing changes. So Hayabusa is a skin on the slot of the girl the
player picked for him, drawn by the slot-0 seam of 4 generalised to any
slot, with a table of which slot wears which DOA3 costume. Lei Fang in a
DOA3 costume is the same thing on her own slot.

A skin must override:

- **model**: done by the draw seam (skip her body and suit draws, draw the
  DOA3 objects). Nothing in the guest loaders changes.
- **skeleton**: optional at first. Her DOAXVB bones keep animating; the DOA3
  objects follow them through the bone map. For a man's proportions, point
  the two skeleton pointers above at a runtime-built 24-vector block derived
  from DOA3's 17-vector block. That changes leg and arm lengths, so foot IK
  and terrain contact change too; it is a test, not a given.
- **voice**: not located yet. The voice archive and its selection by
  character still have to be found; until then the slot speaks with the
  girl's voice.

### No unpicked slot needs drawing

The skin is drawn in the picked girl's own slot, at her own bones, so the
question of drawing a slot no player picked does not come up. Kasumi with
Hayabusa therefore means Kasumi plus any other girl (Hitomi in the proposed
cast list) skinned as Hayabusa. Kasumi plus a second Kasumi skinned as
Hayabusa would need the game to accept one girl twice in a team; that has
not been checked.
