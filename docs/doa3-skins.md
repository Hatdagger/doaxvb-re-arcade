# DOA3 skins (prototype)

With `RECOMP_DOA3_SKINS` set, a girl can wear a whole Dead or Alive 3
character model in place of her own body and swimsuit. She keeps DOAXVB's
skeleton, animation, voice and play; only what is drawn changes. The DOA3
files are read at run time from the player's own Dead or Alive 3 disc image,
and nothing of either game is copied into this repository.

The research behind it is in [`doa3-costumes-research.md`](doa3-costumes-research.md).

## Settings

| Setting | Meaning |
|---|---|
| `RECOMP_DOA3_SKINS` | Who wears what: `girl=xyzNN` entries split by commas, for example `kasumi=kas00,leifang=lei00,partner=ryu00`. `1` means `kasumi=kas00`. `men` puts the male cast over the girls: Hayabusa
(`ryu00`) over Kasumi, Zack (`zac00`) over Hitomi, Bass (`bas00`) over
Tina, Jann Lee (`jan00`) over Lei Fang, Leon (`sam00`) over Christie,
Bayman (`bay00`) over Helena, Hayate (`nin00`) over Ayane and Brad Wong
(`sui00`) over Lisa. Only Kasumi's, Hitomi's, Helena's and Lei Fang's
numbers have been seen in a match so far. Unset or `0` turns the feature off. |
| `RECOMP_DOA3_ISO` | Path of the player's Dead or Alive 3 disc image (XISO, or a full image with a video partition). The title must be Dead or Alive 3; another disc turns the feature off. |
| `RECOMP_DOA3_RIG` | Optional placement overrides for tuning, `bone=doax/ax,ay,az/x,y,z` entries split by `;` (see below). |
| `RECOMP_DOA3_BEND` | `0` draws joint pieces rigid on their first bone, as the first prototype did. On by default. |
| `RECOMP_DOA3_LIGHT` | `0` draws the pieces unlit. On by default. |
| `RECOMP_DOA3_TRACE` | Logs the player slots, the first frames' draws and one bone bank, for diagnosis. |

The left side of an entry is a girl's name (`kasumi`, `helena`, `leifang`,
`hitomi`, and `tina`, `ayane`, `christie`, `lisa`), a player slot `slot0`
to `slot3`, or `partner`. Slot 0 is Player 1 and slot 2 is her teammate in a
match, so `partner=ryu00` puts Hayabusa on Kasumi's team whoever the game
picks for her. A slot entry wins over a name entry. Kasumi (5), Helena (7),
Lei Fang (12) and Hitomi (14) were seen in a match; the other names use
DOA3's character numbers and are not yet checked.

The right side is DOA3's three-letter character code and a two-digit
costume: `kas` Kasumi, `lei` Lei Fang, `ryu` Hayabusa, `aya` Ayane, `hik`
Hitomi, `tin` Tina, `zac` Zack, `bas` Bass, `jan` Jann Lee, `bay` Bayman,
`gen` Gen Fu, and others from DOA3's own list. Costume `00` is each
character's first.

## How it works

`recomp-runtime/doa3_skin_adapter.c` does the run-time work and
`recomp-runtime/doa3_skin.c` the reading and placement, tested by
`doa3_skin_test.c`. `tools/doa3_model.py` is the same reader in Python for
offline checks, tested by `tools/test_doa3_model.py`.

**Seam.** The hand-owned D3D `DrawIndexedVertices` adapter (`0x001E78B0`,
`d3d_draw_adapter.c`) asks `recomp_doa3_skin_draw` about every draw it has
built, just before submitting it. No guest function is replaced and no
guest memory is written. A draw whose vertex data lies inside a skinned
slot's body or swimsuit model, inside any other model the slot record
points to (a tagged pointer to an XPR with `MDL` in its user record), or in
one of the slot's joint-piece vertex buffers (`0x4CA640 + slot * 0x400`,
32-byte records, count byte at `0x4CB644 + slot`; see
[`body-joints.md`](body-joints.md)) is left out of the host frame. The
first prototype hid only body and swimsuit, and the girl's joint pieces
showed through the DOA3 model. The first such
draw in a frame is used as a template (camera, depth, fog and render target)
for the DOA3 pieces, which are submitted in its place. Draws to off-screen
targets, such as the shadow pass, keep the girl's own shape.

Guest state read, per player slot 0 to 3:

| Address | Holds |
|---|---|
| `0x4D9308 + slot * 0x44` | `+8` body model and `+0x10` swimsuit model (XPR bases tagged `0x80000000`; the XPR's second word is its size) |
| `0x4D6FF0 + slot * 0xBC + 1` | the slot's character number |
| `0x4D3650 + slot * 0x800` | the bone bank: 32 row-vector world matrices |

**DOA3 files.** The adapter finds `default.xbe` and the largest AFS archive
in the image's root directory. The costume table in the executable gives, for a
character and costume, the archive entries of the companion and the model
(see the research page). Both are read whole, once, at the first draw.

### The model file

An XPR whose user record starts with `MDL`: object and texture counts, the
vertex-buffer count (equal to the objects), then the objects' file offsets.
After the user record come one 12-byte vertex-buffer resource per object (its
data offset, relative to the end of the XPR header) and one 20-byte texture
resource per texture (data offset, Format and Size words, as D3D keeps them).
Textures seen in the three milestone costumes are DXT1, DXT5 and swizzled
A8R8G8B8.

An object (`OBJ`) holds a 16-bit pair of vertex counts at `+0x0C` (their sum
is the vertex count, kept at `+0x10`), the index count at `+0x18` and the
file offset of its 16-bit indices at `+0x1C`. Vertices are 32 bytes:
position, normal and one UV, in the bone's own frame. Material blocks start at
`+0x60`: a tag word with the top bit set, the block's size in words, a kind,
the stage count at `+0x68` and 16-byte stages from `+0x6C` (texture number
first; a number past the model's textures names a texture the game binds
itself, drawn untextured here). A strip group follows: a count and a
parameter, then that many 16-byte records (size, first index, triangles,
kind). DOA3's draw (`0x00157700`) draws a group as one stitched strip of
`triangles + 2` indices for the first record and `triangles + 4` (one more
for kind 2) for each later one. A positive word after the records starts
another group, a tagged word the next block, and zero ends the object.

### The companion file

The header's four section offsets are salted as the research page describes.
Section 1 lists `(kind, offset)` pairs; kind 1 is a byte program that fills
object lists: `0xFE` the primary object of bones 0 to 14, `0xFD` the two eyes,
and others for alternates; bytes below `0xE0` are objects, `0xE0` empty and
`0xFF` the end. Section 4 is a table of joint-piece records: at `+8` the
object, the two bones it bends between and flags.

### Placement

The two games number the body bones alike: 0 chest, 1 head, 2 hips, 3 and 9
feet, 4 and 10 forearms, 5 and 11 hands, 6 and 12 thighs, 7 and 13 shins, 8
and 14 upper arms. DOA3's eyes 15 and 16 go on DOAXVB's 17 and 21. The
joint-piece table confirms the roles: it bends neck, waist, shoulders,
elbows (4 with 8), hips and knees (7 with 6) and ankles.

A bone's world matrix is a fixed placement times the DOAXVB bone's matrix.
Measured from DOAXVB's live bank (in a match) and the extents of DOA3's
pieces: DOAXVB runs legs along `-y`, the left arm along `+x` and the right
along `-x`, with `+z` to the front. DOA3 runs an upper limb along `+z` and a
lower limb along `-z`, the thigh's `y` to the front and the shin's to the
back. Trunk, head, feet and hands share DOAXVB's axes; the chest and head
are moved down a little so the neck meets. These were then checked by eye in
the model viewer. The arms' turn about their own length is the least certain.

`RECOMP_DOA3_RIG` overrides a bone for tuning without a rebuild. `7=7/x,-z,y`
puts DOA3 bone 7 on DOAXVB bone 7, with DOA3's x along DOAXVB's x, its y
along DOAXVB's `-z` and its z along DOAXVB's y; an optional third part moves
the origin, in the DOAXVB bone's frame.

## What the prototype leaves out

- **Joint pieces bend by an approximation.** DOA3 bends them per vertex
  between two bones (`0x0004F5B8`), which is not read yet. Here each vertex
  is blended from the first bone to the second by a smoothstep along the
  line from the first DOAXVB bone's origin to the second's, over the piece's
  own extent. The second bone keeps the piece's rest relation to the first,
  which holds because DOAXVB's bind rig only translates. Not yet checked in
  the game; `RECOMP_DOA3_BEND=0` restores the rigid pieces.
- **Hair physics.** Kasumi's ponytail strands and similar pieces that DOA3
  drives from section 2 and 3 are not drawn.
- **Alternate pieces** (other object lists in section 1, such as open hands)
  are not used, and an object's second vertex group is drawn on its bone.
- **Lighting is approximate.** When the girl's own draw carries
  fixed-function lights the pieces use the same lights; otherwise one light
  from the sun's direction over an ambient floor. DOA3's own material colours
  and specular are not read. Not yet checked in the game; `RECOMP_DOA3_LIGHT=0`
  draws them unlit. Her shadow is still DOAXVB's own shape.
- **Face.** DOAXVB's face and hand morphs do not reach the DOA3 head.
