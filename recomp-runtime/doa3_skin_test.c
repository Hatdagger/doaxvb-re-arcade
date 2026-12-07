#include "doa3_skin.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Synthetic files only: the layout of docs/doa3-skins.md, no game data. */

static int failures;

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static void put32(uint8_t *data, uint32_t offset, uint32_t value)
{
    memcpy(data + offset, &value, 4u);
}

static void put16(uint8_t *data, uint32_t offset, uint16_t value)
{
    memcpy(data + offset, &value, 2u);
}

/* One object of four vertices and one strip of two triangles. */
static size_t build_model(uint8_t *data)
{
    memset(data, 0, 0x500u);
    memcpy(data, "XPR0", 4u);
    put32(data, 4u, 0x500u);
    put32(data, 8u, 0x400u);
    put32(data, 12u, 0x80000000u);
    put32(data, 16u, 0x12cu);
    memcpy(data + 20u, "MDL", 4u);
    put32(data, 24u, 1u);
    put32(data, 28u, 1u);
    put32(data, 36u, 1u);
    put32(data, 40u, 0x30u);
    memcpy(data + 0x30u, "OBJ", 4u);
    put16(data, 0x30u + 12u, 0u);
    put16(data, 0x30u + 14u, 4u);
    put32(data, 0x30u + 16u, 4u);
    put32(data, 0x30u + 24u, 4u);
    put32(data, 0x30u + 28u, 0x130u);
    put32(data, 0x90u, 0x80000000u);
    put32(data, 0x94u, 0x25u);
    put32(data, 0x90u + 0x68u, 1u);
    put32(data, 0x90u + 0x6cu, 0u);
    put32(data, 0x90u + 0x7cu, 1u);
    put32(data, 0x90u + 0x84u, 0x80u);
    put32(data, 0x90u + 0x88u, 0u);
    put32(data, 0x90u + 0x8cu, 2u);
    put32(data, 0x90u + 0x94u, 0u);
    for (uint16_t i = 0u; i < 4u; ++i) put16(data, 0x130u + i * 2u, i);
    put32(data, 0x140u, 0x00800001u);
    put32(data, 0x144u, 0u);
    put32(data, 0x14cu, 0x00040001u);
    put32(data, 0x150u, 0x80u);
    put32(data, 0x158u, 0x0661012au);
    for (uint32_t i = 0u; i < 4u; ++i) {
        float vertex[8] = {(float)(i & 1u), (float)(i >> 1), 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
        memcpy(data + 0x400u + i * 32u, vertex, sizeof vertex);
    }
    return 0x500u;
}

static size_t build_companion(uint8_t *data)
{
    static const uint8_t program[] = {
        0xfe, 1, 0xe0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14,
        0xfd, 20, 21, 0xf9, 30, 0xff,
    };
    memset(data, 0, 0xa0u);
    put32(data, 0u, 1u);
    put32(data, 4u, 0x14u);
    put32(data, 8u, 0x60u);
    put32(data, 12u, 0x70u);
    put32(data, 16u, 0x80u);
    put32(data, 0x18u, 1u);
    put32(data, 0x1cu, 0x18u);
    memcpy(data + 0x2cu, program, sizeof program);
    put32(data, 0x80u, 8u);
    data[0x88u + 8u] = 3u;
    data[0x88u + 9u] = 4u;
    data[0x88u + 10u] = 8u;
    data[0x88u + 11u] = 1u;
    return 0xa0u;
}

static void test_model(void)
{
    uint8_t data[0x500];
    RecompDoa3Model model;
    size_t size = build_model(data);

    CHECK(recomp_doa3_model_read(data, size, &model));
    CHECK(model.object_count == 1u && model.texture_count == 1u);
    CHECK(model.objects[0].vertex_offset == 0x400u && model.objects[0].vertex_count == 4u);
    CHECK(model.objects[0].subset_count == 1u && model.objects[0].subsets[0].texture == 0u);
    CHECK(model.objects[0].index_count == 6u);
    if (model.objects[0].index_count == 6u) {
        const uint16_t expected[6] = {0, 1, 2, 2, 1, 3};
        CHECK(memcmp(model.objects[0].indices, expected, sizeof expected) == 0);
    }
    CHECK(model.textures[0].offset == 0x480u && model.textures[0].format == 0x0661012au);
    recomp_doa3_model_free(&model);

    /* An index past the object's vertices refuses the file. */
    put16(data, 0x136u, 9u);
    CHECK(!recomp_doa3_model_read(data, size, &model));
    build_model(data);
    /* So does a material block whose size disagrees with its records. */
    put32(data, 0x94u, 0x26u);
    CHECK(!recomp_doa3_model_read(data, size, &model));
    build_model(data);
    CHECK(!recomp_doa3_model_read(data, 0x4ffu, &model));
}

static void test_strip_length(void)
{
    const uint32_t records[3][4] = {{0, 0, 2, 0}, {0, 4, 2, 0}, {0, 10, 3, 2}};
    CHECK(recomp_doa3_strip_length(records, 1u) == 4u);
    CHECK(recomp_doa3_strip_length(records, 3u) == 4u + 6u + 8u);
}

static void test_companion(void)
{
    uint8_t data[0xa0];
    RecompDoa3Rig rig;
    size_t size = build_companion(data);

    CHECK(recomp_doa3_companion_read(data, size, &rig));
    CHECK(rig.primary[0] == 1u && rig.primary[1] == RECOMP_DOA3_NO_OBJECT && rig.primary[14] == 14u);
    CHECK(rig.eyes[0] == 20u && rig.eyes[1] == 21u);
    CHECK(rig.joint_count == 1u && rig.joints[0].object == 3u && rig.joints[0].bone_a == 4u &&
          rig.joints[0].bone_b == 8u);
    /* A salted header decodes to the same sections. */
    {
        uint8_t salted[0xa0];
        uint32_t key = 0x40u << 5, word0 = key | 1u, k = 0x40u;
        memcpy(salted, data, sizeof salted);
        put32(salted, 0u, word0);
        k = word0 >> 5;
        for (uint32_t i = 0u; i < 4u; ++i) {
            uint32_t plain;
            memcpy(&plain, data + 4u + i * 4u, 4u);
            put32(salted, 4u + i * 4u, plain ^ k);
            k = k * 5u / 7u;
        }
        CHECK(recomp_doa3_companion_read(salted, size, &rig));
        CHECK(rig.primary[0] == 1u);
    }
    data[0x2cu + 3u] = 0xe5u;
    CHECK(!recomp_doa3_companion_read(data, size, &rig));
}

static void test_placement(void)
{
    RecompDoa3Placement placements[RECOMP_DOA3_BONES];
    float doax[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 1,2,3,1};
    float out[16];

    recomp_doa3_default_placements(placements);
    /* The thigh's z (along the limb) becomes DOAXVB's -y. */
    recomp_doa3_place(&placements[6], doax, out);
    CHECK(out[8] == 0.0f && out[9] == -1.0f && out[10] == 0.0f);
    CHECK(out[12] == 1.0f && out[13] == 2.0f && out[14] == 3.0f);
    /* The shin runs back up its z, so z becomes DOAXVB's +y. */
    recomp_doa3_place(&placements[7], doax, out);
    CHECK(out[9] == 1.0f && out[13] == 2.0f);
    CHECK(recomp_doa3_parse_placements("6=12/-x,y,z/0.5,0,0; 1=19/x,y,z", placements));
    CHECK(placements[6].doax_bone == 12u && placements[6].axes[0][0] == -1.0f &&
          placements[6].offset[0] == 0.5f && placements[1].doax_bone == 19u);
    CHECK(!recomp_doa3_parse_placements("6=12/w,y,z", placements));
    CHECK(placements[6].doax_bone == 12u);
    CHECK(!recomp_doa3_parse_placements("17=1/x,y,z", placements));
}

static void test_skins(void)
{
    RecompDoa3SkinChoice choices[RECOMP_DOA3_MAX_CHOICES];

    CHECK(recomp_doa3_parse_skins("kasumi=kas00, LeiFang=lei00,hitomi=ryu00,slot1=ryu02", choices) == 4);
    CHECK(choices[0].doax_character == 5u && choices[0].doa3_character == 5u && choices[0].costume == 0u);
    CHECK(choices[1].doax_character == 12u && choices[1].doa3_character == 12u);
    CHECK(choices[2].doax_character == 14u && choices[2].doa3_character == 4u);
    CHECK(choices[3].doax_character == (RECOMP_DOA3_SLOT_CHOICE | 1u) && choices[3].costume == 2u);
    CHECK(recomp_doa3_parse_skins("slot4=kas00", choices) == -1);
    CHECK(recomp_doa3_parse_skins("partner=ryu00", choices) == 1);
    CHECK(choices[0].doax_character == (RECOMP_DOA3_SLOT_CHOICE | 2u));
    CHECK(recomp_doa3_parse_skins("kasumi=kas1", choices) == -1);
    CHECK(recomp_doa3_parse_skins("zack=kas00", choices) == -1);
    CHECK(recomp_doa3_parse_skins("", choices) == 0);
    CHECK(recomp_doa3_parse_skins("men", choices) == 8);
    CHECK(choices[0].doax_character == 5u && choices[0].doa3_character == 4u);
    CHECK(choices[7].doax_character == 20u && choices[7].doa3_character == 19u);
}

static void test_bend(void)
{
    /* Bone a is the identity at the origin; bone b turns 90 degrees about
       z at the pivot (0, 1, 0), as a bent knee. */
    const float a[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    const float b[16] = {0,1,0,0, -1,0,0,0, 0,0,1,0, 0,1,0,1};
    const float pivot[3] = {0.0f, 1.0f, 0.0f};
    const float axis[3] = {0.0f, 1.0f, 0.0f};
    float world_b[16], local[3];
    uint8_t vertices[3 * RECOMP_DOA3_VERTEX_STRIDE] = {0}, bent[sizeof vertices];
    const float points[3][3] = {{0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.5f, 0.0f}};
    float p[3], n[3];

    CHECK(recomp_doa3_joint_world(a, a, b, pivot, world_b));
    /* The pivot stays put; a point past it turns with bone b. */
    CHECK(fabsf(world_b[12] - 1.0f) < 1e-5f && fabsf(world_b[13] - 1.0f) < 1e-5f);
    for (uint32_t i = 0u; i < 3u; ++i) {
        const float normal[3] = {1.0f, 0.0f, 0.0f};
        const float uv[2] = {(float)i, 0.5f};
        memcpy(vertices + i * RECOMP_DOA3_VERTEX_STRIDE, points[i], 12u);
        memcpy(vertices + i * RECOMP_DOA3_VERTEX_STRIDE + 12u, normal, 12u);
        memcpy(vertices + i * RECOMP_DOA3_VERTEX_STRIDE + 24u, uv, 8u);
    }
    CHECK(recomp_doa3_bend(vertices, 3u, a, world_b, axis, bent));
    /* The low end stays on bone a. */
    memcpy(p, bent, 12u);
    CHECK(fabsf(p[0]) < 1e-5f && fabsf(p[1] - 0.5f) < 1e-5f);
    /* The pivot itself does not move. */
    memcpy(p, bent + RECOMP_DOA3_VERTEX_STRIDE, 12u);
    CHECK(fabsf(p[0]) < 1e-5f && fabsf(p[1] - 1.0f) < 1e-5f);
    /* The high end is fully on bone b: half a unit past the pivot along -x. */
    memcpy(p, bent + 2u * RECOMP_DOA3_VERTEX_STRIDE, 12u);
    memcpy(n, bent + 2u * RECOMP_DOA3_VERTEX_STRIDE + 12u, 12u);
    CHECK(fabsf(p[0] + 0.5f) < 1e-5f && fabsf(p[1] - 1.0f) < 1e-5f);
    CHECK(fabsf(n[1] - 1.0f) < 1e-5f);
    CHECK(memcmp(bent + 2u * RECOMP_DOA3_VERTEX_STRIDE + 24u, vertices + 2u * RECOMP_DOA3_VERTEX_STRIDE + 24u, 8u) == 0);
    /* A flat piece along the axis cannot be bent. */
    CHECK(!recomp_doa3_bend(vertices, 1u, a, world_b, axis, bent));
    const float zero[3] = {0};
    CHECK(!recomp_doa3_bend(vertices, 3u, a, world_b, zero, bent));
    /* Local direction through a scaled, turned matrix: 2 * row 0 = (0, 4, 0). */
    const float scaled[16] = {0,2,0,0, -2,0,0,0, 0,0,2,0, 5,5,5,1};
    const float world[3] = {0.0f, 4.0f, 0.0f};
    CHECK(recomp_doa3_local_direction(scaled, world, local));
    CHECK(fabsf(local[0] - 2.0f) < 1e-5f && fabsf(local[1]) < 1e-5f);
}

int main(void)
{
    test_model();
    test_strip_length();
    test_companion();
    test_placement();
    test_skins();
    test_bend();
    if (failures) {
        fprintf(stderr, "%d failures\n", failures);
        return 1;
    }
    puts("doa3 skin tests passed");
    return 0;
}
