#ifndef DOAXBV_RECOMP_DOA3_SKIN_H
#define DOAXBV_RECOMP_DOA3_SKIN_H

/* Dead or Alive 3 character models worn over DOAXVB's girls: the file
   readers, the bone placement and the settings text. No guest memory, no
   files, no D3D: doa3_skin_adapter.c does those. docs/doa3-skins.md. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RECOMP_DOA3_VERTEX_STRIDE = 32u,
    /* Bank slots 0..14 carry the body, 15 and 16 the eyes. */
    RECOMP_DOA3_BODY_BONES = 15u,
    RECOMP_DOA3_EYE_BONES = 2u,
    RECOMP_DOA3_BONES = 17u,
    RECOMP_DOA3_MAX_JOINTS = 16u,
    RECOMP_DOA3_NO_OBJECT = 0xffu,
};

/* One material's triangles: `count` indices from `first` in the object's
   triangle list. A texture at or past the model's count names a shared
   texture the game binds itself; such a subset is drawn untextured. */
typedef struct RecompDoa3Subset {
    uint32_t texture;
    uint32_t first;
    uint32_t count;
} RecompDoa3Subset;

typedef struct RecompDoa3Object {
    /* Byte offset of 32-byte vertices (position, normal, UV) in the file. */
    uint32_t vertex_offset;
    uint32_t vertex_count;
    uint16_t *indices;
    uint32_t index_count;
    RecompDoa3Subset *subsets;
    uint32_t subset_count;
} RecompDoa3Object;

typedef struct RecompDoa3Texture {
    uint32_t offset; /* Pixels, as a byte offset in the file. */
    uint32_t format; /* D3DResource Format word. */
    uint32_t size;   /* D3DResource Size word; zero for swizzled. */
} RecompDoa3Texture;

typedef struct RecompDoa3Model {
    RecompDoa3Object *objects;
    uint32_t object_count;
    RecompDoa3Texture *textures;
    uint32_t texture_count;
} RecompDoa3Model;

typedef struct RecompDoa3Joint {
    uint8_t object;
    uint8_t bone_a;
    uint8_t bone_b;
    uint8_t flags;
} RecompDoa3Joint;

/* What the companion's draw program and joint table say to draw. */
typedef struct RecompDoa3Rig {
    uint8_t primary[RECOMP_DOA3_BODY_BONES];
    uint8_t eyes[RECOMP_DOA3_EYE_BONES];
    RecompDoa3Joint joints[RECOMP_DOA3_MAX_JOINTS];
    uint32_t joint_count;
} RecompDoa3Rig;

bool recomp_doa3_model_read(const uint8_t *data, size_t size, RecompDoa3Model *out);
void recomp_doa3_model_free(RecompDoa3Model *model);
bool recomp_doa3_companion_read(const uint8_t *data, size_t size, RecompDoa3Rig *out);

/* Index count of one stitched strip group, as DOA3's draw adds it: the
   first strip, then each later one with its two joining indices and one
   more for a kind-2 strip. */
uint32_t recomp_doa3_strip_length(const uint32_t (*records)[4], uint32_t count);

/* Where a DOA3 bone sits on a DOAXVB bone: `axes` rows are the DOA3 bone's
   x, y and z axes in the DOAXVB bone's frame, `offset` its origin there.
   `anchor` is the DOAXVB bone whose origin a joint piece bending at this
   DOA3 bone's far end is placed on, or 0xff for this bone's own origin. */
typedef struct RecompDoa3Placement {
    uint8_t doax_bone;
    uint8_t anchor;
    float axes[3][3];
    float offset[3];
} RecompDoa3Placement;

void recomp_doa3_default_placements(RecompDoa3Placement out[RECOMP_DOA3_BONES]);
/* Overrides from text: entries "bone=doax/ax,ay,az/x,y,z" split by ';',
   each axis one of x y z -x -y -z (the DOA3 axis's DOAXVB direction). The
   offset part may be left out. False, with nothing changed, on bad text. */
bool recomp_doa3_parse_placements(const char *text, RecompDoa3Placement placements[RECOMP_DOA3_BONES]);
/* Row-vector world matrix of a DOA3 bone: placement times the DOAXVB bone. */
void recomp_doa3_place(const RecompDoa3Placement *placement, const float doax[16], float out[16]);

/* Joint pieces bend between two bones. `rigid` is the piece's world matrix
   on its first bone, `doax_a` and `doax_b` the two DOAXVB bones under it and
   `pivot` the world point they turn about (bone b's origin). Writes the
   piece's world matrix as if it were carried by bone b instead: its rest
   relation to bone a is kept, because DOAXVB's bind rig only translates.
   False, with `out` unchanged, for a degenerate bone. */
bool recomp_doa3_joint_world(const float rigid[16], const float doax_a[16], const float doax_b[16],
    const float pivot[3], float out[16]);

/* Bends `count` 32-byte vertices (position, normal, UV) into world space:
   each vertex blends from `world_a` to `world_b` by a smoothstep along
   `axis` (in the piece's own frame, pointing toward bone b) over the
   piece's own extent. Normals are blended and renormalized; UVs are copied.
   False, with `out` unchanged, when the axis or the extent is degenerate. */
bool recomp_doa3_bend(const uint8_t *vertices, uint32_t count, const float world_a[16],
    const float world_b[16], const float axis[3], uint8_t *out);

/* `world` (row vectors) expressed in a matrix's own frame: the local
   direction that `m` carries to `world`. Rows may be scaled. */
bool recomp_doa3_local_direction(const float m[16], const float world[3], float out[3]);

/* A skin choice: DOAXVB character number (or RECOMP_DOA3_SLOT_CHOICE with
   a player slot 0..3) and the DOA3 character and costume to wear. */
enum { RECOMP_DOA3_SLOT_CHOICE = 0x80u };
typedef struct RecompDoa3SkinChoice {
    uint8_t doax_character;
    uint8_t doa3_character;
    uint8_t costume;
} RecompDoa3SkinChoice;

enum { RECOMP_DOA3_MAX_CHOICES = 8u };

/* "kasumi=kas00,leifang=lei00,partner=ryu00": a girl's name, a player
   slot (slot0 is Player 1, slot2 her teammate) or "partner" for slot2, then DOA3's three-letter character code and a
   two-digit costume. A slot choice wins over a name choice.
   Returns the number of choices, or -1 on bad text. */
int recomp_doa3_parse_skins(const char *text, RecompDoa3SkinChoice out[RECOMP_DOA3_MAX_CHOICES]);

#ifdef __cplusplus
}
#endif

#endif
