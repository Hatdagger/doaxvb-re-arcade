#include "doa3_skin.h"

#include <math.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Layouts: docs/doa3-skins.md. Every read is bounds checked; a file that
   does not match is refused whole. */

enum {
    MATERIAL_TAG = 0x80000000u,
    RESOURCE_TYPE_MASK = 0x00070000u,
    RESOURCE_VERTEX_BUFFER = 0x00000000u,
    RESOURCE_TEXTURE = 0x00040000u,
};

static bool u32_at(const uint8_t *data, size_t size, size_t offset, uint32_t *out)
{
    if (offset > size || size - offset < 4u) return false;
    memcpy(out, data + offset, 4u);
    return true;
}

static bool u16_at(const uint8_t *data, size_t size, size_t offset, uint16_t *out)
{
    if (offset > size || size - offset < 2u) return false;
    memcpy(out, data + offset, 2u);
    return true;
}

uint32_t recomp_doa3_strip_length(const uint32_t (*records)[4], uint32_t count)
{
    uint32_t total = 0u;

    for (uint32_t i = 0u; i < count; ++i) {
        total += records[i][2] + (i == 0u ? 2u : 4u + (records[i][3] == 2u ? 1u : 0u));
    }
    return total;
}

/* Appends one strip's triangles, flipping every other one and dropping the
   degenerate joins. */
static void append_strip(const uint16_t *strip, uint32_t length, uint16_t *out, uint32_t *count)
{
    for (uint32_t i = 0u; i + 2u < length; ++i) {
        uint16_t a = strip[i], b = strip[i + 1u], c = strip[i + 2u];

        if (i & 1u) {
            uint16_t t = a;
            a = b;
            b = t;
        }
        if (a == b || b == c || a == c) continue;
        out[(*count)++] = a;
        out[(*count)++] = b;
        out[(*count)++] = c;
    }
}

typedef struct Group {
    uint32_t start;
    uint32_t length;
} Group;

/* Reads the material blocks after an object's bounds. Each block: tag,
   size in words, kind, stage count at +0x68, 16-byte stages from +0x6C
   (texture first), then a strip group (count, parameter, 16-byte records
   of size, start, triangles, kind). A positive word after the records
   starts another group, a tagged word another block, zero ends. */
static bool read_object(const uint8_t *data, size_t size, uint32_t offset, uint32_t end,
    RecompDoa3Object *object)
{
    uint16_t low, high;
    uint32_t vertices, index_count, index_offset, cursor = offset + 0x60u;
    uint32_t subset_capacity = 0u, face_capacity = 0u;
    const uint8_t *index_bytes;

    if (end > size || offset + 0x60u > end || memcmp(data + offset, "OBJ", 4u) != 0 ||
        !u16_at(data, size, offset + 12u, &low) || !u16_at(data, size, offset + 14u, &high) ||
        !u32_at(data, size, offset + 16u, &vertices) ||
        !u32_at(data, size, offset + 24u, &index_count) ||
        !u32_at(data, size, offset + 28u, &index_offset) ||
        (uint32_t)low + high != vertices || vertices == 0u || index_count == 0u ||
        index_offset > size || (size - index_offset) / 2u < index_count) return false;
    object->vertex_count = vertices;
    index_bytes = data + index_offset;
    for (;;) {
        uint32_t tag, words, stages, texture, count, material_end;

        if (!u32_at(data, size, cursor, &tag) || !u32_at(data, size, cursor + 4u, &words) ||
            !(tag & MATERIAL_TAG) || words < 0x1cu || words > (end - cursor) / 4u ||
            !u32_at(data, size, cursor + 0x68u, &stages) || stages < 1u || stages > 4u ||
            !u32_at(data, size, cursor + 0x6cu, &texture)) return false;
        material_end = cursor + words * 4u;
        cursor += 0x6cu + stages * 16u;
        if (!u32_at(data, size, cursor, &count)) return false;
        cursor += 8u;
        if (object->subset_count == subset_capacity) {
            subset_capacity = subset_capacity ? subset_capacity * 2u : 4u;
            RecompDoa3Subset *grown = realloc(object->subsets, subset_capacity * sizeof *grown);
            if (grown == NULL) return false;
            object->subsets = grown;
        }
        RecompDoa3Subset *subset = &object->subsets[object->subset_count++];
        subset->texture = texture;
        subset->first = object->index_count;
        for (;;) {
            uint32_t start = 0u, length = 0u;

            if (count == 0u || count > 0x1000u || count * 16u > material_end - cursor) return false;
            for (uint32_t i = 0u; i < count; ++i) {
                uint32_t record[4];
                for (uint32_t k = 0u; k < 4u; ++k) {
                    if (!u32_at(data, size, cursor + i * 16u + k * 4u, &record[k])) return false;
                }
                if (i == 0u) start = record[1];
                record[1] = 0u;
                /* Only the first record counts as first. */
                length += i == 0u ? recomp_doa3_strip_length((const uint32_t (*)[4])&record, 1u)
                    : record[2] + 4u + (record[3] == 2u ? 1u : 0u);
            }
            if (start > index_count || length > index_count - start || length > 0x10000u) return false;
            if (object->index_count + length * 3u > face_capacity) {
                face_capacity = (object->index_count + length * 3u) * 2u;
                uint16_t *grown = realloc(object->indices, face_capacity * sizeof *grown);
                if (grown == NULL) return false;
                object->indices = grown;
            }
            {
                uint16_t *strip = malloc(length * sizeof *strip + 1u);
                bool inside = strip != NULL;
                if (inside) memcpy(strip, index_bytes + start * 2u, length * 2u);
                for (uint32_t i = 0u; inside && i < length; ++i) inside = strip[i] < vertices;
                if (inside) append_strip(strip, length, object->indices, &object->index_count);
                free(strip);
                if (!inside) return false;
            }
            cursor += count * 16u;
            if (!u32_at(data, size, cursor, &count)) return false;
            if (count == 0u || (count & MATERIAL_TAG)) break;
        }
        subset->count = object->index_count - subset->first;
        if (cursor != material_end) return false;
        if (count == 0u) return true;
    }
}

void recomp_doa3_model_free(RecompDoa3Model *model)
{
    if (model == NULL) return;
    for (uint32_t i = 0u; model->objects != NULL && i < model->object_count; ++i) {
        free(model->objects[i].indices);
        free(model->objects[i].subsets);
    }
    free(model->objects);
    free(model->textures);
    memset(model, 0, sizeof *model);
}

bool recomp_doa3_model_read(const uint8_t *data, size_t size, RecompDoa3Model *out)
{
    RecompDoa3Model model = {0};
    uint32_t total, header_size, user_size, objects, textures, buffers, cursor;

    if (out == NULL || data == NULL || size < 0x28u || memcmp(data, "XPR0", 4u) != 0 ||
        memcmp(data + 20, "MDL", 4u) != 0) return false;
    memcpy(&total, data + 4, 4u);
    memcpy(&header_size, data + 8, 4u);
    memcpy(&user_size, data + 16, 4u);
    memcpy(&objects, data + 24, 4u);
    memcpy(&textures, data + 28, 4u);
    memcpy(&buffers, data + 36, 4u);
    if (total > size || header_size < 0x28u || header_size > total || user_size > header_size ||
        objects == 0u || objects >= 0x400u || buffers != objects || textures >= 0x400u ||
        40u + objects * 4u > 0x14u + user_size) return false;
    model.objects = calloc(objects, sizeof *model.objects);
    model.textures = calloc(textures ? textures : 1u, sizeof *model.textures);
    model.object_count = objects;
    model.texture_count = textures;
    if (model.objects == NULL || model.textures == NULL) goto fail;
    cursor = 0x14u + user_size;
    for (uint32_t i = 0u; i < objects; ++i, cursor += 12u) {
        uint32_t common, offset;
        if (!u32_at(data, header_size, cursor, &common) ||
            !u32_at(data, header_size, cursor + 4u, &offset) ||
            (common & RESOURCE_TYPE_MASK) != RESOURCE_VERTEX_BUFFER ||
            offset > total - header_size) goto fail;
        model.objects[i].vertex_offset = header_size + offset;
    }
    for (uint32_t i = 0u; i < textures; ++i, cursor += 20u) {
        uint32_t common, offset;
        if (!u32_at(data, header_size, cursor, &common) ||
            !u32_at(data, header_size, cursor + 4u, &offset) ||
            !u32_at(data, header_size, cursor + 12u, &model.textures[i].format) ||
            !u32_at(data, header_size, cursor + 16u, &model.textures[i].size) ||
            (common & RESOURCE_TYPE_MASK) != RESOURCE_TEXTURE ||
            offset > total - header_size) goto fail;
        model.textures[i].offset = header_size + offset;
    }
    for (uint32_t i = 0u; i < objects; ++i) {
        uint32_t offset, end;
        memcpy(&offset, data + 40u + i * 4u, 4u);
        if (i + 1u < objects) memcpy(&end, data + 44u + i * 4u, 4u);
        else end = 0x14u + user_size;
        if (!read_object(data, size, offset, end, &model.objects[i]) ||
            model.objects[i].vertex_offset > total ||
            (total - model.objects[i].vertex_offset) / RECOMP_DOA3_VERTEX_STRIDE <
                model.objects[i].vertex_count) goto fail;
    }
    *out = model;
    return true;
fail:
    recomp_doa3_model_free(&model);
    return false;
}

/* Section 1's byte program writes object lists: a selector byte picks a
   list, bytes below 0xE0 are objects, 0xE0 empty, 0xE1 a marker, 0xFF ends. */
static bool run_program(const uint8_t *data, size_t size, uint32_t cursor, RecompDoa3Rig *rig)
{
    uint8_t scratch[15];
    uint8_t *list = NULL;
    uint32_t length = 0u, position = 0u;

    for (;;) {
        if (cursor >= size) return false;
        uint8_t op = data[cursor++];
        switch (op) {
        case 0xff: return true;
        case 0xfe: list = rig->primary; length = RECOMP_DOA3_BODY_BONES; position = 0u; continue;
        case 0xfd: list = rig->eyes; length = RECOMP_DOA3_EYE_BONES; position = 0u; continue;
        case 0xf9: case 0xf8: list = scratch; length = 15u; position = 0u; continue;
        case 0xf7: case 0xf6: list = scratch; length = 4u; position = 0u; continue;
        case 0xfb: list = scratch; length = 2u; position = 0u; continue;
        default: break;
        }
        if (list == NULL || position >= length || op > 0xe1u) return false;
        list[position++] = op < 0xe0u ? op : RECOMP_DOA3_NO_OBJECT;
    }
}

bool recomp_doa3_companion_read(const uint8_t *data, size_t size, RecompDoa3Rig *out)
{
    RecompDoa3Rig rig;
    uint32_t words[5], sections[4], key, cursor;

    if (out == NULL || data == NULL || size < 20u) return false;
    memcpy(words, data, sizeof words);
    key = words[1] == 0x14u ? 0u : words[0] >> 5;
    for (uint32_t i = 0u; i < 4u; ++i) {
        sections[i] = words[i + 1u] ^ key;
        key = key * 5u / 7u;
    }
    if (sections[0] != 0x14u || sections[3] >= size) return false;
    for (uint32_t i = 1u; i < 4u; ++i) {
        if (sections[i] <= sections[i - 1u]) return false;
    }
    memset(&rig, 0, sizeof rig);
    memset(rig.primary, RECOMP_DOA3_NO_OBJECT, sizeof rig.primary);
    memset(rig.eyes, RECOMP_DOA3_NO_OBJECT, sizeof rig.eyes);
    bool found = false;
    for (cursor = sections[0] + 4u;; cursor += 8u) {
        uint32_t kind, relative;
        if (!u32_at(data, size, cursor, &kind) || !u32_at(data, size, cursor + 4u, &relative)) return false;
        if (kind == 0u) break;
        if (kind == 1u) {
            if (relative >= size - sections[0] || !run_program(data, size, sections[0] + relative, &rig)) return false;
            found = true;
        }
    }
    if (!found) return false;
    for (uint32_t i = 0u;; ++i) {
        uint32_t relative;
        if (!u32_at(data, size, sections[3] + i * 4u, &relative)) return false;
        if (relative == 0u) break;
        if (i >= RECOMP_DOA3_MAX_JOINTS || relative >= size - sections[3] ||
            size - sections[3] - relative < 12u) return false;
        memcpy(&rig.joints[i], data + sections[3] + relative + 8u, 4u);
        rig.joint_count = i + 1u;
    }
    *out = rig;
    return true;
}

/* Bones, the same numbers in both games: 0 chest, 1 head, 2 hips, 3 and 9
   feet, 4 and 10 forearms, 5 and 11 hands, 6 and 12 thighs, 7 and 13
   shins, 8 and 14 upper arms; DOA3's eyes 15 and 16 are DOAXVB's 17 and
   21. Each bone sits at its joint in both. DOA3 runs an upper limb along
   +z and a lower limb along -z, the thigh's y to the front and the shin's
   to the back; DOAXVB runs legs along -y, the left arm along +x and the
   right along -x, with +z to the front. Measured from DOAXVB's live bone
   bank and DOA3's piece extents, then checked by eye in the model viewer;
   the arms' turn about their length is the least certain. */
void recomp_doa3_default_placements(RecompDoa3Placement out[RECOMP_DOA3_BONES])
{
    static const struct {
        uint8_t doax, anchor;
        int8_t axes[3][3];
        float offset[3];
    } table[RECOMP_DOA3_BONES] = {
        {0, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0.0f, -0.055f, 0.0f}},
        {1, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0.0f, -0.068f, -0.02f}},
        {2, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0}},
        {3, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0}},
        {4, 0xff, {{0,1,0},{0,0,-1},{-1,0,0}}, {0}},
        {5, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0}},
        {6, 0xff, {{1,0,0},{0,0,1},{0,-1,0}}, {0}},
        {7, 0xff, {{1,0,0},{0,0,-1},{0,1,0}}, {0}},
        {8, 0xff, {{0,-1,0},{0,0,-1},{1,0,0}}, {0}},
        {9, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0}},
        {10, 0xff, {{0,-1,0},{0,0,-1},{1,0,0}}, {0}},
        {11, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0}},
        {12, 0xff, {{1,0,0},{0,0,1},{0,-1,0}}, {0}},
        {13, 0xff, {{1,0,0},{0,0,-1},{0,1,0}}, {0}},
        {14, 0xff, {{0,1,0},{0,0,-1},{-1,0,0}}, {0}},
        {17, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0}},
        {21, 0xff, {{1,0,0},{0,1,0},{0,0,1}}, {0}},
    };

    for (uint32_t i = 0u; i < RECOMP_DOA3_BONES; ++i) {
        out[i].doax_bone = table[i].doax;
        out[i].anchor = table[i].anchor;
        for (uint32_t r = 0u; r < 3u; ++r) {
            for (uint32_t c = 0u; c < 3u; ++c) out[i].axes[r][c] = table[i].axes[r][c];
            out[i].offset[r] = table[i].offset[r];
        }
    }
}

static bool parse_axis(const char **cursor, float out[3])
{
    const char *p = *cursor;
    float sign = 1.0f;

    if (*p == '-') {
        sign = -1.0f;
        ++p;
    } else if (*p == '+') {
        ++p;
    }
    if (*p < 'x' || *p > 'z') return false;
    out[0] = out[1] = out[2] = 0.0f;
    out[*p - 'x'] = sign;
    *cursor = p + 1;
    return true;
}

bool recomp_doa3_parse_placements(const char *text, RecompDoa3Placement placements[RECOMP_DOA3_BONES])
{
    RecompDoa3Placement work[RECOMP_DOA3_BONES];
    const char *p = text;

    if (text == NULL) return false;
    memcpy(work, placements, sizeof work);
    while (*p) {
        char *end;
        while (*p == ';' || isspace((unsigned char)*p)) ++p;
        if (!*p) break;
        long bone = strtol(p, &end, 10);
        if (end == p || bone < 0 || bone >= (long)RECOMP_DOA3_BONES || *end != '=') return false;
        p = end + 1;
        long doax = strtol(p, &end, 10);
        if (end == p || doax < 0 || doax >= 32 || *end != '/') return false;
        p = end + 1;
        RecompDoa3Placement *placement = &work[bone];
        placement->doax_bone = (uint8_t)doax;
        for (uint32_t r = 0u; r < 3u; ++r) {
            if (!parse_axis(&p, placement->axes[r])) return false;
            if (r < 2u && *p++ != ',') return false;
        }
        if (*p == '/') {
            ++p;
            for (uint32_t r = 0u; r < 3u; ++r) {
                placement->offset[r] = strtof(p, &end);
                if (end == p) return false;
                p = end;
                if (r < 2u && *p++ != ',') return false;
            }
        }
        if (*p && *p != ';') return false;
    }
    memcpy(placements, work, sizeof work);
    return true;
}

void recomp_doa3_place(const RecompDoa3Placement *placement, const float doax[16], float out[16])
{
    float local[16] = {0};

    for (uint32_t r = 0u; r < 3u; ++r) {
        for (uint32_t c = 0u; c < 3u; ++c) local[r * 4u + c] = placement->axes[r][c];
        local[12u + r] = placement->offset[r];
    }
    local[15] = 1.0f;
    for (uint32_t r = 0u; r < 4u; ++r) {
        for (uint32_t c = 0u; c < 4u; ++c) {
            float sum = 0.0f;
            for (uint32_t k = 0u; k < 4u; ++k) sum += local[r * 4u + k] * doax[k * 4u + c];
            out[r * 4u + c] = sum;
        }
    }
}

static bool unit_rows(const float m[16], float out[3][3])
{
    for (uint32_t r = 0u; r < 3u; ++r) {
        float length = sqrtf(m[r * 4u] * m[r * 4u] + m[r * 4u + 1u] * m[r * 4u + 1u] +
            m[r * 4u + 2u] * m[r * 4u + 2u]);
        if (!(length > 1e-6f) || !isfinite(length)) return false;
        for (uint32_t c = 0u; c < 3u; ++c) out[r][c] = m[r * 4u + c] / length;
    }
    return true;
}

bool recomp_doa3_joint_world(const float rigid[16], const float doax_a[16], const float doax_b[16],
    const float pivot[3], float out[16])
{
    float ra[3][3], rb[3][3], q[3][3], result[16];

    if (!unit_rows(doax_a, ra) || !unit_rows(doax_b, rb)) return false;
    /* Row vectors: v * Ra * Q = v * Rb, so Q = transpose(Ra) * Rb. */
    for (uint32_t r = 0u; r < 3u; ++r) {
        for (uint32_t c = 0u; c < 3u; ++c) {
            q[r][c] = ra[0][r] * rb[0][c] + ra[1][r] * rb[1][c] + ra[2][r] * rb[2][c];
        }
    }
    for (uint32_t r = 0u; r < 3u; ++r) {
        for (uint32_t c = 0u; c < 3u; ++c) {
            result[r * 4u + c] = rigid[r * 4u] * q[0][c] + rigid[r * 4u + 1u] * q[1][c] +
                rigid[r * 4u + 2u] * q[2][c];
        }
        result[r * 4u + 3u] = 0.0f;
    }
    for (uint32_t c = 0u; c < 3u; ++c) {
        result[12u + c] = (rigid[12] - pivot[0]) * q[0][c] + (rigid[13] - pivot[1]) * q[1][c] +
            (rigid[14] - pivot[2]) * q[2][c] + pivot[c];
    }
    result[15] = 1.0f;
    for (uint32_t i = 0u; i < 16u; ++i) {
        if (!isfinite(result[i])) return false;
    }
    memcpy(out, result, sizeof result);
    return true;
}

bool recomp_doa3_local_direction(const float m[16], const float world[3], float out[3])
{
    float result[3];
    for (uint32_t r = 0u; r < 3u; ++r) {
        float length2 = m[r * 4u] * m[r * 4u] + m[r * 4u + 1u] * m[r * 4u + 1u] + m[r * 4u + 2u] * m[r * 4u + 2u];
        if (!(length2 > 1e-12f) || !isfinite(length2)) return false;
        result[r] = (world[0] * m[r * 4u] + world[1] * m[r * 4u + 1u] + world[2] * m[r * 4u + 2u]) / length2;
    }
    memcpy(out, result, sizeof result);
    return true;
}

static void transform_point(const float v[3], const float m[16], float out[3])
{
    for (uint32_t c = 0u; c < 3u; ++c) out[c] = v[0] * m[c] + v[1] * m[4u + c] + v[2] * m[8u + c] + m[12u + c];
}

static void transform_vector(const float v[3], const float m[16], float out[3])
{
    for (uint32_t c = 0u; c < 3u; ++c) out[c] = v[0] * m[c] + v[1] * m[4u + c] + v[2] * m[8u + c];
}

bool recomp_doa3_bend(const uint8_t *vertices, uint32_t count, const float world_a[16],
    const float world_b[16], const float axis[3], uint8_t *out)
{
    float length = sqrtf(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    float low = INFINITY, high = -INFINITY;

    if (count == 0u || !(length > 1e-6f) || !isfinite(length)) return false;
    for (uint32_t i = 0u; i < count; ++i) {
        float p[3], t;
        memcpy(p, vertices + (size_t)i * RECOMP_DOA3_VERTEX_STRIDE, sizeof p);
        t = (p[0] * axis[0] + p[1] * axis[1] + p[2] * axis[2]) / length;
        if (!isfinite(t)) return false;
        if (t < low) low = t;
        if (t > high) high = t;
    }
    if (!(high - low > 1e-6f)) return false;
    for (uint32_t i = 0u; i < count; ++i) {
        const uint8_t *source = vertices + (size_t)i * RECOMP_DOA3_VERTEX_STRIDE;
        uint8_t *target = out + (size_t)i * RECOMP_DOA3_VERTEX_STRIDE;
        float p[3], n[3], pa[3], pb[3], na[3], nb[3], position[3], normal[3], t, w, normal_length;

        memcpy(p, source, sizeof p);
        memcpy(n, source + 12u, sizeof n);
        t = ((p[0] * axis[0] + p[1] * axis[1] + p[2] * axis[2]) / length - low) / (high - low);
        w = t * t * (3.0f - 2.0f * t);
        transform_point(p, world_a, pa);
        transform_point(p, world_b, pb);
        transform_vector(n, world_a, na);
        transform_vector(n, world_b, nb);
        for (uint32_t c = 0u; c < 3u; ++c) {
            position[c] = pa[c] + (pb[c] - pa[c]) * w;
            normal[c] = na[c] + (nb[c] - na[c]) * w;
        }
        normal_length = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (normal_length > 1e-6f) {
            for (uint32_t c = 0u; c < 3u; ++c) normal[c] /= normal_length;
        }
        memcpy(target, position, sizeof position);
        memcpy(target + 12u, normal, sizeof normal);
        memcpy(target + 24u, source + 24u, 8u);
    }
    return true;
}

int recomp_doa3_parse_skins(const char *text, RecompDoa3SkinChoice out[RECOMP_DOA3_MAX_CHOICES])
{
    /* DOAXVB's girls, by character number. Kasumi 5, Helena 7, Lei Fang 12
       and Hitomi 14 were seen in an Exhibition match; the rest follow DOA3's
       numbers and are not yet checked. */
    static const struct { const char *name; uint8_t character; } girls[] = {
        {"tina", 1}, {"kasumi", 5}, {"helena", 7}, {"leifang", 12},
        {"ayane", 13}, {"hitomi", 14}, {"christie", 15}, {"lisa", 20},
    };
    /* DOA3's character codes, by its own character numbers. */
    static const struct { const char *code; uint8_t character; } doa3[] = {
        {"zac", 0}, {"tin", 1}, {"jan", 2}, {"kte", 3}, {"ryu", 4}, {"kas", 5},
        {"gen", 6}, {"hik", 7}, {"bay", 8}, {"bas", 9}, {"nin", 11}, {"lei", 12},
        {"aya", 13}, {"kor", 14}, {"bni", 18}, {"sui", 19}, {"gok", 20},
        {"chi", 23}, {"sam", 24},
    };
    int count = 0;
    const char *p = text;

    if (text == NULL) return -1;
    /* The male cast over the girls, as the player chose it: Hayabusa over
       Kasumi, Zack over Hitomi, Bass over Tina, Jann Lee over Lei Fang, Leon
       over Christie, Bayman over Helena, Hayate over Ayane and Brad Wong over
       Lisa. */
    if (strcmp(text, "men") == 0 || strcmp(text, "MEN") == 0)
        return recomp_doa3_parse_skins("kasumi=ryu00,hitomi=zac00,tina=bas00,leifang=jan00,"
            "christie=sam00,helena=bay00,ayane=nin00,lisa=sui00", out);
    while (*p) {
        char name[16];
        size_t length = 0u;
        bool matched = false;

        while (*p == ',' || isspace((unsigned char)*p)) ++p;
        if (!*p) break;
        while (*p && *p != '=' && length + 1u < sizeof name) name[length++] = (char)tolower((unsigned char)*p++);
        name[length] = 0;
        if (*p++ != '=' || count >= (int)RECOMP_DOA3_MAX_CHOICES) return -1;
        for (size_t i = 0u; i < sizeof girls / sizeof girls[0]; ++i) {
            if (strcmp(name, girls[i].name) == 0) {
                out[count].doax_character = girls[i].character;
                matched = true;
            }
        }
        /* Player 1's teammate plays in slot 2. */
        if (strcmp(name, "partner") == 0) {
            out[count].doax_character = (uint8_t)(RECOMP_DOA3_SLOT_CHOICE | 2u);
            matched = true;
        }
        if (length == 5u && strncmp(name, "slot", 4u) == 0 && name[4] >= '0' && name[4] <= '3') {
            out[count].doax_character = (uint8_t)(RECOMP_DOA3_SLOT_CHOICE | (name[4] - '0'));
            matched = true;
        }
        if (!matched) return -1;
        matched = false;
        for (size_t i = 0u; i < sizeof doa3 / sizeof doa3[0]; ++i) {
            if (strncmp(p, doa3[i].code, 3u) == 0) {
                out[count].doa3_character = doa3[i].character;
                matched = true;
            }
        }
        if (!matched || !isdigit((unsigned char)p[3]) || !isdigit((unsigned char)p[4]) ||
            (p[5] && p[5] != ',' && !isspace((unsigned char)p[5]))) return -1;
        out[count].costume = (uint8_t)((p[3] - '0') * 10 + (p[4] - '0'));
        p += 5;
        ++count;
    }
    return count;
}
