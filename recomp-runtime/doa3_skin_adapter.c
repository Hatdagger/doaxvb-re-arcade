#include "doa3_skin_adapter.h"

#include "d3d_draw_model.h"
#include "d3d_frame_adapter.h"
#include "d3d_texture_model.h"
#include "doa3_skin.h"
#include "runtime.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* DOA3 skins (docs/doa3-skins.md).

   Seam: the hand-owned DrawIndexedVertices adapter (0x001E78B0,
   d3d_draw_adapter.c) asks recomp_doa3_skin_draw about every draw it has
   built. A draw whose vertices lie in a skinned girl's body or swimsuit
   model is left out of the host frame, and her first such draw in a frame
   is replaced by the DOA3 model's pieces, each on a DOAXVB bone matrix.
   No guest code is replaced and no guest memory is written: the girl's
   loader, animation and draw walk (0x00056D60) all still run, so turning
   the skin off changes nothing else.

   Guest state read, per girl slot (0..3):
   - 0x4D9308 + slot * 0x44: +8 body model, +0x10 swimsuit model (XPR
     bases; the XPR's second word is its size).
   - 0x4D6FF0 + slot * 0xBC + 1: the slot's character number.
   - 0x4D3650 + slot * 0x800: the bone bank, 32 row-vector matrices.

   The DOA3 files come from the player's own disc image at run time
   (RECOMP_DOA3_ISO): default.xbe's costume table and the root AFS archive. */

enum {
    SLOT_COUNT = 4u,
    SLOT_RECORDS = 0x004d9308u,
    SLOT_RECORD_SIZE = 0x44u,
    SLOT_ROOTS = 0x004d6ff0u,
    SLOT_ROOT_SIZE = 0xbcu,
    BONE_BANKS = 0x004d3650u,
    BONE_BANK_SIZE = 0x800u,
    /* Joint pieces (docs/body-joints.md): 32-byte records, up to 32 a slot,
       the first word the piece's vertex buffer; the count is a byte. */
    JOINT_RECORDS = 0x004ca640u,
    JOINT_RECORD_STRIDE = 0x400u,
    JOINT_RECORD_SIZE = 0x20u,
    JOINT_COUNTS = 0x004cb644u,
    JOINT_MAX = 32u,
    DOA3_TITLE = 0x54430001u,
    DOA3_COSTUME_TABLE = 0x00308770u,
    DOA3_CHARACTERS = 25u,
    /* Host-side identities for the presenter's caches, past guest RAM. */
    FAKE_VERTEX_BASE = 0x0d000000u,
    FAKE_TEXTURE_BASE = 0x0e000000u,
    D3D_FVF_XYZ_NORMAL_TEX1 = 0x112u,
};

typedef struct Skin {
    RecompDoa3SkinChoice choice;
    bool ready;
    uint8_t *model_bytes;
    size_t model_size;
    RecompDoa3Model model;
    RecompDoa3Rig rig;
    RecompD3dTextureDesc *textures;
    uint32_t *texture_bytes;
    /* World-space vertices of each joint piece, bent between its two bones
       this frame (RECOMP_DOA3_BEND, on by default). */
    uint8_t *bent[RECOMP_DOA3_MAX_JOINTS];
} Skin;

static int state = -1; /* -1 unread, 0 off, 1 on */
static Skin skins[RECOMP_DOA3_MAX_CHOICES];
static int skin_count;
static RecompDoa3Placement placements[RECOMP_DOA3_BONES];
static uint32_t drawn_frame[SLOT_COUNT] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
static RecompD3dPresenterCommand piece;
static int bend_joints = -1;  /* RECOMP_DOA3_BEND: 0 draws joint pieces rigid. */
static int light_pieces = -1; /* RECOMP_DOA3_LIGHT: 0 draws pieces unlit. */

static bool setting_on(const char *name)
{
    const char *value = getenv(name);
    return value == NULL || strcmp(value, "0") != 0;
}

static int64_t seek_read(FILE *file, uint64_t offset, void *buffer, size_t size)
{
#ifdef _WIN32
    if (_fseeki64(file, (int64_t)offset, SEEK_SET) != 0) return -1;
#else
    if (fseeko(file, (off_t)offset, SEEK_SET) != 0) return -1;
#endif
    return fread(buffer, 1u, size, file) == size ? (int64_t)size : -1;
}

/* XDVDFS: the volume descriptor is 32 sectors in, after any video
   partition; the root directory is a binary tree of entries. */
typedef struct Volume {
    FILE *file;
    uint64_t base;
    uint32_t root_sector, root_size;
} Volume;

static bool open_volume(const char *path, Volume *volume)
{
    static const uint64_t bases[] = {0u, 0x18300000u, 0xfd90000u};
    uint8_t header[28];

    volume->file = fopen(path, "rb");
    if (volume->file == NULL) return false;
    for (size_t i = 0u; i < sizeof bases / sizeof bases[0]; ++i) {
        if (seek_read(volume->file, bases[i] + 32u * 2048u, header, sizeof header) < 0) continue;
        if (memcmp(header, "MICROSOFT*XBOX*MEDIA", 20u) == 0) {
            volume->base = bases[i];
            memcpy(&volume->root_sector, header + 20, 4u);
            memcpy(&volume->root_size, header + 24, 4u);
            return volume->root_size > 0u && volume->root_size <= 0x100000u;
        }
    }
    fclose(volume->file);
    volume->file = NULL;
    return false;
}

/* Finds a root-directory file by its whole name or, for a name starting
   with '.', by its extension: the largest such file (the disc's root holds
   three AFS archives, and the costume archive is the largest). */
static bool find_root_file(const Volume *volume, const char *name, uint64_t *offset, uint32_t *size)
{
    size_t want = strlen(name);
    bool by_extension = name[0] == '.';
    uint8_t *table = malloc(volume->root_size);
    uint32_t stack[64], depth = 0u;
    bool found = false;

    if (table == NULL) return false;
    if (seek_read(volume->file, volume->base + (uint64_t)volume->root_sector * 2048u, table,
            volume->root_size) < 0) {
        free(table);
        return false;
    }
    stack[depth++] = 0u;
    while (depth > 0u && (by_extension || !found)) {
        uint32_t entry = stack[--depth] * 4u;
        uint16_t left, right;
        uint32_t sector, length;
        uint8_t name_length;

        if (entry + 14u > volume->root_size) continue;
        memcpy(&left, table + entry, 2u);
        memcpy(&right, table + entry + 2u, 2u);
        if (left == 0xffffu) continue;
        memcpy(&sector, table + entry + 4u, 4u);
        memcpy(&length, table + entry + 8u, 4u);
        name_length = table[entry + 13u];
        if (entry + 14u + name_length <= volume->root_size &&
            (by_extension ? name_length > want : name_length == want)) {
            const uint8_t *text = table + entry + 14u + (name_length - want);
            bool same = true;
            for (size_t i = 0u; i < want; ++i) {
                same = same && tolower(text[i]) == tolower((unsigned char)name[i]);
            }
            if (same && !(table[entry + 12u] & 0x10u) && (!found || length > *size)) {
                *offset = volume->base + (uint64_t)sector * 2048u;
                *size = length;
                found = true;
            }
        }
        if (left != 0u && depth < 64u) stack[depth++] = left;
        if (right != 0u && depth < 64u) stack[depth++] = right;
    }
    free(table);
    return found;
}

/* Reads `size` bytes at a virtual address of the XBE image in memory. */
static bool xbe_read(const uint8_t *xbe, size_t xbe_size, uint32_t address, void *out, uint32_t size)
{
    uint32_t base, sections, headers;

    if (xbe_size < 0x180u || memcmp(xbe, "XBEH", 4u) != 0) return false;
    memcpy(&base, xbe + 0x104, 4u);
    memcpy(&sections, xbe + 0x11c, 4u);
    memcpy(&headers, xbe + 0x120, 4u);
    for (uint32_t i = 0u; i < sections && i < 64u; ++i) {
        uint32_t record = headers - base + i * 56u, virtual_address, raw, raw_size;
        if (record + 20u > xbe_size) return false;
        memcpy(&virtual_address, xbe + record + 4u, 4u);
        memcpy(&raw, xbe + record + 12u, 4u);
        memcpy(&raw_size, xbe + record + 16u, 4u);
        if (address >= virtual_address && address - virtual_address + size <= raw_size &&
            raw + (address - virtual_address) + size <= xbe_size) {
            memcpy(out, xbe + raw + (address - virtual_address), size);
            return true;
        }
    }
    return false;
}

static uint8_t *read_afs_entry(FILE *file, uint64_t afs, uint32_t afs_size, uint32_t index, size_t *size)
{
    uint8_t header[8];
    uint32_t count, entry[2];

    if (seek_read(file, afs, header, sizeof header) < 0 || memcmp(header, "AFS", 3u) != 0) return NULL;
    memcpy(&count, header + 4, 4u);
    if (index >= count || seek_read(file, afs + 8u + index * 8u, entry, sizeof entry) < 0 ||
        entry[0] > afs_size || entry[1] > afs_size - entry[0] || entry[1] == 0u) return NULL;
    uint8_t *bytes = malloc(entry[1]);
    if (bytes == NULL) return NULL;
    if (seek_read(file, afs + entry[0], bytes, entry[1]) < 0) {
        free(bytes);
        return NULL;
    }
    *size = entry[1];
    return bytes;
}

static uint32_t texture_bits(uint32_t format_byte)
{
    switch (format_byte) {
    case RECOMP_D3D_TEXTURE_FORMAT_DXT1: return 4u;
    case RECOMP_D3D_TEXTURE_FORMAT_DXT3:
    case RECOMP_D3D_TEXTURE_FORMAT_DXT5:
    case RECOMP_D3D_TEXTURE_FORMAT_P8:
    case RECOMP_D3D_TEXTURE_FORMAT_A8: return 8u;
    case RECOMP_D3D_TEXTURE_FORMAT_A8R8G8B8: return 32u;
    default: return 0u;
    }
}

static bool load_skin(FILE *file, const uint8_t *xbe, size_t xbe_size, uint64_t afs, uint32_t afs_size,
    uint32_t index, Skin *skin)
{
    uint16_t record[2];
    uint8_t *companion;
    size_t companion_size;
    const RecompDoa3SkinChoice *choice = &skin->choice;

    if (!xbe_read(xbe, xbe_size, DOA3_COSTUME_TABLE +
            ((uint32_t)choice->costume * DOA3_CHARACTERS + choice->doa3_character) * 10u,
            record, sizeof record)) return false;
    companion = read_afs_entry(file, afs, afs_size, record[0], &companion_size);
    skin->model_bytes = read_afs_entry(file, afs, afs_size, record[1], &skin->model_size);
    bool rig_ok = companion != NULL && recomp_doa3_companion_read(companion, companion_size, &skin->rig);
    free(companion);
    if (!rig_ok || skin->model_bytes == NULL ||
        !recomp_doa3_model_read(skin->model_bytes, skin->model_size, &skin->model)) {
        fprintf(stderr, "recomp doa3 skins: archive entries %u/%u did not read as a DOA3 model\n",
            record[1], record[0]);
        return false;
    }
    skin->textures = calloc(skin->model.texture_count + 1u, sizeof *skin->textures);
    skin->texture_bytes = calloc(skin->model.texture_count + 1u, sizeof *skin->texture_bytes);
    if (skin->textures == NULL || skin->texture_bytes == NULL) return false;
    for (uint32_t i = 0u; i < skin->model.texture_count; ++i) {
        const RecompDoa3Texture *texture = &skin->model.textures[i];
        RecompD3dTextureDesc *desc = &skin->textures[i];
        uint32_t span;
        if (!recomp_d3d_texture_describe(texture->format, texture->size, 0u,
                texture_bits((texture->format >> 8u) & 0xffu), desc)) continue;
        span = recomp_d3d_texture_mip_span(desc);
        if (desc->bits_per_pixel == 0u || span == 0u || texture->offset > skin->model_size ||
            span > skin->model_size - texture->offset) continue;
        desc->data = FAKE_TEXTURE_BASE + index * 0x10000u + i * 0x100u;
        skin->texture_bytes[i] = span;
    }
    for (uint32_t i = 0u; i < RECOMP_DOA3_BODY_BONES; ++i) {
        if (skin->rig.primary[i] != RECOMP_DOA3_NO_OBJECT && skin->rig.primary[i] >= skin->model.object_count)
            skin->rig.primary[i] = RECOMP_DOA3_NO_OBJECT;
    }
    for (uint32_t i = 0u; i < RECOMP_DOA3_EYE_BONES; ++i) {
        if (skin->rig.eyes[i] != RECOMP_DOA3_NO_OBJECT && skin->rig.eyes[i] >= skin->model.object_count)
            skin->rig.eyes[i] = RECOMP_DOA3_NO_OBJECT;
    }
    for (uint32_t j = 0u; j < skin->rig.joint_count; ++j) {
        uint32_t object = skin->rig.joints[j].object;
        if (object < skin->model.object_count && skin->model.objects[object].vertex_count != 0u)
            skin->bent[j] = malloc((size_t)skin->model.objects[object].vertex_count * RECOMP_DOA3_VERTEX_STRIDE);
    }
    fprintf(stderr, "recomp doa3 skins: %s %u wears DOA3 character %u costume %u "
        "(%u objects, %u textures, %u joints)\n",
        (choice->doax_character & RECOMP_DOA3_SLOT_CHOICE) ? "slot" : "character",
        choice->doax_character & 0x7fu, choice->doa3_character,
        choice->costume, skin->model.object_count, skin->model.texture_count, skin->rig.joint_count);
    skin->ready = true;
    return true;
}

static void load(void)
{
    const char *setting = getenv("RECOMP_DOA3_SKINS");
    const char *iso = getenv("RECOMP_DOA3_ISO");
    const char *rig = getenv("RECOMP_DOA3_RIG");
    RecompDoa3SkinChoice choices[RECOMP_DOA3_MAX_CHOICES];
    Volume volume = {0};
    uint64_t xbe_offset, afs_offset;

    bend_joints = setting_on("RECOMP_DOA3_BEND");
    light_pieces = setting_on("RECOMP_DOA3_LIGHT");
    uint32_t xbe_size, afs_size, title = 0u, certificate, base;
    uint8_t *xbe = NULL;

    state = 0;
    if (setting == NULL || setting[0] == 0 || strcmp(setting, "0") == 0) return;
    skin_count = recomp_doa3_parse_skins(strcmp(setting, "1") == 0 ? "kasumi=kas00" : setting, choices);
    /* Two choices may wear the same costume; each loads its own copy. */
    if (skin_count <= 0) {
        fprintf(stderr, "recomp doa3 skins: RECOMP_DOA3_SKINS is not girl=xyzNN,...; off\n");
        return;
    }
    recomp_doa3_default_placements(placements);
    if (rig != NULL && !recomp_doa3_parse_placements(rig, placements))
        fprintf(stderr, "recomp doa3 skins: RECOMP_DOA3_RIG not understood; default placements\n");
    if (iso == NULL || !open_volume(iso, &volume)) {
        fprintf(stderr, "recomp doa3 skins: RECOMP_DOA3_ISO does not name a readable Xbox disc image; off\n");
        return;
    }
    if (!find_root_file(&volume, "default.xbe", &xbe_offset, &xbe_size) ||
        !find_root_file(&volume, ".afs", &afs_offset, &afs_size) ||
        xbe_size < 0x180u || xbe_size > 0x1000000u || (xbe = malloc(xbe_size)) == NULL ||
        seek_read(volume.file, xbe_offset, xbe, xbe_size) < 0) goto done;
    memcpy(&base, xbe + 0x104, 4u);
    memcpy(&certificate, xbe + 0x118, 4u);
    if (certificate - base + 12u <= xbe_size) memcpy(&title, xbe + certificate - base + 8u, 4u);
    if (title != DOA3_TITLE) {
        fprintf(stderr, "recomp doa3 skins: the disc image is not Dead or Alive 3; off\n");
        goto done;
    }
    for (int i = 0; i < skin_count; ++i) {
        skins[i].choice = choices[i];
        load_skin(volume.file, xbe, xbe_size, afs_offset, afs_size, (uint32_t)i, &skins[i]);
    }
    state = 1;
done:
    if (state != 1) fprintf(stderr, "recomp doa3 skins: Dead or Alive 3 files not found in the disc image; off\n");
    free(xbe);
    fclose(volume.file);
}

static void multiply(const float a[16], const float b[16], float out[16])
{
    for (uint32_t r = 0u; r < 4u; ++r) {
        for (uint32_t c = 0u; c < 4u; ++c) {
            float sum = 0.0f;
            for (uint32_t k = 0u; k < 4u; ++k) sum += a[r * 4u + k] * b[k * 4u + c];
            out[r * 4u + c] = sum;
        }
    }
}

/* `vertices` replaces the model's own (bent joint pieces, already in world
   space with an identity `world`); NULL draws the model's. */
static void submit_object(const Skin *skin, uint32_t skin_index, uint32_t object_index, const float world[16],
    const uint8_t *vertices)
{
    const RecompDoa3Object *object = &skin->model.objects[object_index];
    RecompD3dPresenterDrawCommand *draw = &piece.data.draw;

    draw->vertex_count = object->vertex_count;
    draw->vertex_bytes = vertices != NULL ? vertices : skin->model_bytes + object->vertex_offset;
    draw->vertex_address = FAKE_VERTEX_BASE + skin_index * 0x100000u + object_index * 0x1000u;
    memcpy(draw->world[0], world, 64u);
    multiply(world, draw->view_projection, draw->transform);
    if (draw->directional.enabled) {
        memcpy(draw->directional.world_transforms[0], world, 64u);
        if (!recomp_d3d_normal_transform(world, draw->directional.normal_transforms[0])) return;
    }
    for (uint32_t s = 0u; s < object->subset_count; ++s) {
        const RecompDoa3Subset *subset = &object->subsets[s];
        uint32_t texture = subset->texture;
        bool textured = texture < skin->model.texture_count && skin->texture_bytes[texture] != 0u;

        if (subset->count < 3u) continue;
        draw->index_count = subset->count;
        draw->triangle_count = subset->count / 3u;
        draw->index_bytes = object->indices + subset->first;
        draw->has_texture = textured;
        draw->texture_bytes = NULL;
        draw->texture_byte_count = 0u;
        if (textured) {
            draw->texture = skin->textures[texture];
            draw->texture_bytes = skin->model_bytes + skin->model.textures[texture].offset;
            draw->texture_byte_count = skin->texture_bytes[texture];
        }
        /* Cut-out hair and lace: keep texels with any real alpha. */
        draw->depth.alpha_test_enable = textured &&
            draw->texture.format_byte != RECOMP_D3D_TEXTURE_FORMAT_DXT1;
        draw->depth.alpha_func = RECOMP_D3D_COMPARE_GREATER;
        draw->depth.alpha_ref = 0x60u;
        RecompD3dPresenterError error = recomp_d3d_presenter_submit(recomp_d3d_frame_adapter_presenter(), &piece);
        recomp_d3d_frame_adapter_exit_if_closed(error);
    }
}

/* Light the pieces as the girl's own draw is lit when the game lights it
   with fixed-function lights; otherwise one light from the sun's direction
   over an ambient floor, so the pieces are not flat. The per-piece world
   and normal matrices are filled in by submit_object. */
static void light_like(const RecompD3dPresenterDrawCommand *template_draw, RecompD3dDirectionalLighting *out)
{
    const float *sun = template_draw->sun;
    float length;

    memset(out, 0, sizeof *out);
    if (template_draw->directional.enabled && template_draw->directional.count > 0u) {
        *out = template_draw->directional;
        for (uint32_t c = 0u; c < 4u; ++c) out->material_diffuse[c] = 1.0f;
        out->normalize = true;
        out->view[3] = 0.0f; /* no specular: DOA3's materials are not read */
        return;
    }
    length = sqrtf(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
    out->enabled = true;
    out->normalize = true;
    out->count = 1u;
    for (uint32_t c = 0u; c < 3u; ++c) {
        out->ambient_emissive[c] = 0.45f;
        out->material_diffuse[c] = 1.0f;
        out->colors[0][c] = 0.7f;
    }
    out->material_diffuse[3] = 1.0f;
    if (sun[3] > 0.5f && length > 1e-6f && isfinite(length)) {
        for (uint32_t c = 0u; c < 3u; ++c) out->directions[0][c] = sun[c] / length;
    } else {
        out->directions[0][1] = 1.0f; /* straight overhead */
    }
}

static void draw_skin(const Skin *skin, uint32_t skin_index, uint32_t slot,
    const RecompD3dPresenterDrawCommand *template_draw)
{
    float bank[32][16], bones[RECOMP_DOA3_BONES][16];
    RecompD3dPresenterDrawCommand *draw = &piece.data.draw;

    recomp_guest_load(bank, BONE_BANKS + slot * BONE_BANK_SIZE, sizeof bank);
    for (uint32_t i = 0u; i < RECOMP_DOA3_BONES; ++i) {
        recomp_doa3_place(&placements[i], bank[placements[i].doax_bone & 31u], bones[i]);
    }
    memset(&piece, 0, sizeof piece);
    piece.type = RECOMP_D3D_PRESENTER_COMMAND_DRAW;
    /* Keep the girl's camera, depth, fog and target; draw fixed function. */
    draw->cull_mode = RECOMP_D3D_CULL_NONE;
    draw->primitive_type = 5u; /* triangle list */
    draw->vertex_stride = RECOMP_DOA3_VERTEX_STRIDE;
    draw->fvf = D3D_FVF_XYZ_NORMAL_TEX1;
    draw->has_transform = true;
    memcpy(draw->view_projection, template_draw->view_projection, sizeof draw->view_projection);
    memcpy(draw->sun, template_draw->sun, sizeof draw->sun);
    draw->depth = template_draw->depth;
    draw->depth.depth_test_enable = true;
    draw->depth.depth_write_enable = true;
    draw->depth.stencil_enable = false;
    draw->fog = template_draw->fog;
    draw->fog_z = template_draw->fog_z;
    draw->blend.color_write_mask = 0x0fu;
    draw->plain_texture_material = true;
    if (light_pieces) light_like(template_draw, &draw->directional);
    draw->address_u = draw->address_v = 1u; /* wrap */
    draw->linear_mip_filter = true;
    draw->target = template_draw->target;

    for (uint32_t i = 0u; i < RECOMP_DOA3_BODY_BONES; ++i) {
        if (skin->rig.primary[i] != RECOMP_DOA3_NO_OBJECT) submit_object(skin, skin_index, skin->rig.primary[i], bones[i], NULL);
    }
    for (uint32_t i = 0u; i < RECOMP_DOA3_EYE_BONES; ++i) {
        if (skin->rig.eyes[i] != RECOMP_DOA3_NO_OBJECT)
            submit_object(skin, skin_index, skin->rig.eyes[i], bones[RECOMP_DOA3_BODY_BONES + i], NULL);
    }
    /* Joint pieces sit where the two bones meet. Each vertex is blended
       from the first bone to the second along the line between them, the way
       DOAXVB's own joint pieces follow both bones (docs/body-joints.md);
       DOA3's own per-vertex rule (0x0004F5B8) is not read yet. With
       RECOMP_DOA3_BEND=0, or for a degenerate pair, a piece stays rigid on
       its first bone. */
    for (uint32_t j = 0u; j < skin->rig.joint_count; ++j) {
        const RecompDoa3Joint *joint = &skin->rig.joints[j];
        const RecompDoa3Object *object;
        float world[16];
        if (joint->object >= skin->model.object_count || joint->bone_a >= RECOMP_DOA3_BODY_BONES) continue;
        object = &skin->model.objects[joint->object];
        memcpy(world, bones[joint->bone_a], sizeof world);
        if (placements[joint->bone_a].anchor < 32u)
            memcpy(world + 12, bank[placements[joint->bone_a].anchor] + 12, 3u * sizeof(float));
        if (bend_joints && joint->bone_b < RECOMP_DOA3_BODY_BONES && joint->bone_b != joint->bone_a &&
                skin->bent[j] != NULL) {
            const float *doax_a = bank[placements[joint->bone_a].doax_bone & 31u];
            const float *doax_b = bank[placements[joint->bone_b].doax_bone & 31u];
            const float *pivot = doax_b + 12;
            const float toward_b[3] = {pivot[0] - doax_a[12], pivot[1] - doax_a[13], pivot[2] - doax_a[14]};
            static const float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
            float world_b[16], axis[3];
            if (doax_a != doax_b && recomp_doa3_joint_world(world, doax_a, doax_b, pivot, world_b) &&
                    recomp_doa3_local_direction(world, toward_b, axis) &&
                    recomp_doa3_bend(skin->model_bytes + object->vertex_offset, object->vertex_count,
                        world, world_b, axis, skin->bent[j])) {
                submit_object(skin, skin_index, joint->object, identity, skin->bent[j]);
                continue;
            }
        }
        submit_object(skin, skin_index, joint->object, world, NULL);
    }
}

static bool inside_model(uint32_t model, uint32_t address)
{
    uint32_t size;
    /* Contiguous allocations carry the 0x80000000 tag. */
    model &= 0x0fffffffu;
    if (model == 0u || model >= RECOMP_XBOX_RAM_SIZE - 0x20u || address < model) return false;
    recomp_guest_load(&size, model + 4u, sizeof size);
    return address - model < size;
}

/* Any model the slot record holds besides body and swimsuit (head, hair or
   other pieces some girls load separately): a tagged pointer to an XPR whose
   user record starts with MDL. Companions and motions have no MDL there. */
static bool inside_slot_models(uint32_t record, uint32_t address)
{
    uint32_t words[SLOT_RECORD_SIZE / 4u];

    recomp_guest_load(words, record, sizeof words);
    for (uint32_t i = 0u; i < SLOT_RECORD_SIZE / 4u; ++i) {
        uint32_t model = words[i] & 0x0fffffffu;
        char tag[4];
        if ((words[i] & 0xf0000000u) != 0x80000000u || model == 0u || model >= RECOMP_XBOX_RAM_SIZE - 0x20u)
            continue;
        recomp_guest_load(tag, model + 20u, sizeof tag);
        if (memcmp(tag, "MDL", 4u) == 0 && inside_model(words[i], address)) return true;
    }
    return false;
}

/* The girl's joint pieces are bent into their own vertex buffers each frame,
   outside her models, so they need their own test. The record's first word
   is either the vertex data or a D3D vertex buffer whose data word is +4;
   either matches. */
static bool slot_joint_piece(uint32_t slot, uint32_t address)
{
    uint8_t count;

    recomp_guest_load(&count, JOINT_COUNTS + slot, 1u);
    if (count > JOINT_MAX) count = JOINT_MAX;
    for (uint32_t j = 0u; j < count; ++j) {
        uint32_t buffer, data;
        recomp_guest_load(&buffer, JOINT_RECORDS + slot * JOINT_RECORD_STRIDE + j * JOINT_RECORD_SIZE, sizeof buffer);
        if (buffer == 0u) continue;
        if ((buffer & 0x0fffffffu) == address) return true;
        if ((buffer & 0x0fffffffu) >= RECOMP_XBOX_RAM_SIZE - 8u) continue;
        recomp_guest_load(&data, (buffer & 0x0fffffffu) + 4u, sizeof data);
        if (data != 0u && (data & 0x0fffffffu) == address) return true;
    }
    return false;
}

bool recomp_doa3_skin_draw(const RecompD3dPresenterDrawCommand *draw, uint32_t vertex_data)
{
    if (state < 0) load();
    if (state != 1 || vertex_data == 0u) return false;
    {
        static int trace = -1;
        static uint32_t traced_frame = UINT32_MAX, frames, lines;
        if (trace < 0) trace = getenv("RECOMP_DOA3_TRACE") != NULL;
        uint32_t frame = recomp_d3d_frame_adapter_swap_counter();
        uint8_t character0;
        recomp_guest_load(&character0, SLOT_ROOTS + 1u, 1u);
        if (trace && character0 != 0u && frames < 3u) {
            if (frame != traced_frame) {
                traced_frame = frame;
                ++frames;
                lines = 0u;
                for (uint32_t slot = 0u; slot < SLOT_COUNT; ++slot) {
                    uint32_t words[6];
                    uint8_t character;
                    recomp_guest_load(words, SLOT_RECORDS + slot * SLOT_RECORD_SIZE, sizeof words);
                    recomp_guest_load(&character, SLOT_ROOTS + slot * SLOT_ROOT_SIZE + 1u, 1u);
                    fprintf(stderr, "recomp doa3 trace: frame %u slot %u char %u words %08x %08x %08x %08x %08x %08x\n",
                        frame, slot, character, words[0], words[1], words[2], words[3], words[4], words[5]);
                    if (slot == 0u && frames == 3u) {
                        float bank[32][16];
                        recomp_guest_load(bank, BONE_BANKS, sizeof bank);
                        for (uint32_t b = 0u; b < 32u; ++b) {
                            fprintf(stderr, "recomp doa3 bone %u", b);
                            for (uint32_t k = 0u; k < 16u; ++k) fprintf(stderr, " %.4f", bank[b][k]);
                            fputc('\n', stderr);
                        }
                    }
                }
            }
            if (lines++ < 200u)
                fprintf(stderr, "recomp doa3 trace: draw vb %08x prog %u fvf %x idx %u off %d\n", vertex_data,
                    draw->program_count, draw->fvf, draw->index_count, draw->target.offscreen);
        }
    }
    for (uint32_t slot = 0u; slot < SLOT_COUNT; ++slot) {
        uint32_t record = SLOT_RECORDS + slot * SLOT_RECORD_SIZE, body, suit;
        uint8_t character;

        recomp_guest_load(&body, record + 8u, sizeof body);
        recomp_guest_load(&suit, record + 0x10u, sizeof suit);
        if (!inside_model(body, vertex_data) && !inside_model(suit, vertex_data) &&
            !inside_slot_models(record, vertex_data) && !slot_joint_piece(slot, vertex_data)) continue;
        recomp_guest_load(&character, SLOT_ROOTS + slot * SLOT_ROOT_SIZE + 1u, 1u);
        int chosen = -1;
        for (int i = 0; i < skin_count; ++i) {
            uint8_t wanted = skins[i].choice.doax_character;
            if (!skins[i].ready) continue;
            if (wanted == (RECOMP_DOA3_SLOT_CHOICE | slot)) {
                chosen = i;
                break;
            }
            if (wanted == character && chosen < 0) chosen = i;
        }
        /* Shadow and other off-screen passes keep her own shape. */
        if (chosen < 0 || draw->target.offscreen) return false;
        uint32_t frame = recomp_d3d_frame_adapter_swap_counter();
        if (drawn_frame[slot] != frame) {
            drawn_frame[slot] = frame;
            draw_skin(&skins[chosen], (uint32_t)chosen, slot, draw);
        }
        return true;
    }
    return false;
}
