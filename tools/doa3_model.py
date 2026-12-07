# SPDX-License-Identifier: GPL-3.0-or-later
"""Readers for Dead or Alive 3 character models and their companions.

Layouts are described in docs/doa3-skins.md. Nothing here reads a game file
by itself; callers pass bytes they read from their own disc.
"""
from dataclasses import dataclass
import struct

MATERIAL_TAG = 0x80000000
RESOURCE_TYPE_MASK = 0x00070000
RESOURCE_VERTEX_BUFFER = 0x00000000
RESOURCE_TEXTURE = 0x00040000
VERTEX_STRIDE = 32
PRIMARY_BONES = 15
EYE_BONES = 2
LIST_EMPTY = 0xFF


def unpack(data, offset, fmt):
    size = struct.calcsize('<' + fmt)
    if offset < 0 or offset + size > len(data):
        raise ValueError('Record outside input')
    return struct.unpack_from('<' + fmt, data, offset)


@dataclass(frozen=True)
class Texture:
    data: int
    format: int
    size: int


@dataclass(frozen=True)
class Subset:
    texture: int
    faces: tuple


@dataclass(frozen=True)
class Object:
    vertex_data: int
    vertex_count: int
    split: tuple
    subsets: tuple


@dataclass(frozen=True)
class Model:
    objects: tuple
    textures: tuple


@dataclass(frozen=True)
class Joint:
    object: int
    bone_a: int
    bone_b: int
    flags: int


@dataclass(frozen=True)
class Companion:
    flags: int
    sections: tuple
    lists: dict
    joints: tuple


def strip_length(records):
    """Index count of one stitched strip group, as the game's draw adds it."""
    total = 0
    for i, (_, _, count, kind) in enumerate(records):
        if i == 0:
            total += count + 2
        else:
            total += count + 4 + (1 if kind == 2 else 0)
    return total


def strip_faces(indices):
    """Triangle list from one strip; degenerate triangles are dropped."""
    faces = []
    for i in range(len(indices) - 2):
        a, b, c = indices[i:i + 3]
        if i & 1:
            a, b = b, a
        if len({a, b, c}) == 3:
            faces.extend((a, b, c))
    return tuple(faces)


def read_materials(data, offset, end):
    """Material blocks after an object's bounds: [(texture, [(start, length)])]."""
    cursor, result = offset + 0x60, []
    while True:
        tag, words, kind = unpack(data, cursor, 'IIH')
        if not tag & MATERIAL_TAG or words < 0x1C or cursor + words * 4 > end:
            raise ValueError('Invalid material block')
        material_end = cursor + words * 4
        stages = unpack(data, cursor + 0x68, 'I')[0]
        if not 1 <= stages <= 4:
            raise ValueError('Unsupported texture stage count')
        texture = unpack(data, cursor + 0x6C, 'I')[0]
        cursor += 0x6C + stages * 16
        count = unpack(data, cursor, 'I')[0]
        cursor += 8
        groups = []
        while True:
            if not 0 < count < 0x10000:
                raise ValueError('Invalid strip group')
            records = [unpack(data, cursor + i * 16, '4I') for i in range(count)]
            groups.append((records[0][1], strip_length(records)))
            cursor += count * 16
            count = unpack(data, cursor, 'I')[0]
            if count == 0 or count & 0x80000000:
                break
        if cursor != material_end:
            raise ValueError('Material block size mismatch')
        result.append((texture, groups))
        if count == 0:
            return result


def read_model(data):
    if data[0:4] != b'XPR0' or data[20:24] != b'MDL\0':
        raise ValueError('Missing model header')
    total, header_size, _, user_size = unpack(data, 4, '4I')
    if total > len(data) or not 0x28 <= header_size <= total:
        raise ValueError('Invalid model sizes')
    object_count, texture_count, _, buffer_count = unpack(data, 24, '4I')
    if buffer_count != object_count or not 0 < object_count < 0x400:
        raise ValueError('Vertex buffers do not match objects')
    cursor = 0x14 + user_size
    buffers = []
    for _ in range(buffer_count):
        common, offset = unpack(data, cursor, 'II')
        if common & RESOURCE_TYPE_MASK != RESOURCE_VERTEX_BUFFER:
            raise ValueError('Expected a vertex buffer resource')
        buffers.append(header_size + offset)
        cursor += 12
    textures = []
    for _ in range(texture_count):
        common, offset, _, fmt, size = unpack(data, cursor, '5I')
        if common & RESOURCE_TYPE_MASK != RESOURCE_TEXTURE:
            raise ValueError('Expected a texture resource')
        textures.append(Texture(header_size + offset, fmt, size))
        cursor += 20
    if cursor > header_size:
        raise ValueError('Resources overrun the header')
    offsets = unpack(data, 40, f'{object_count}I')
    objects = []
    for index, offset in enumerate(offsets):
        end = offsets[index + 1] if index + 1 < object_count else 0x14 + user_size
        if data[offset:offset + 4] != b'OBJ\0' or not offset < end:
            raise ValueError('Missing object record')
        low, high, vertices, _, index_count, index_offset = unpack(data, offset + 12, 'HH4I')
        if low + high != vertices or not vertices:
            raise ValueError('Invalid vertex split')
        if buffers[index] + vertices * VERTEX_STRIDE > len(data):
            raise ValueError('Invalid vertex span')
        all_indices = unpack(data, index_offset, f'{index_count}H')
        subsets = []
        for texture, groups in read_materials(data, offset, end):
            # An index past the model's textures names a shared texture the
            # game binds itself, such as an environment map: draw untextured.
            faces = []
            for start, length in groups:
                if start + length > index_count:
                    raise ValueError('Strip outside index list')
                faces.extend(strip_faces(all_indices[start:start + length]))
            if any(i >= vertices for i in faces):
                raise ValueError('Vertex index outside buffer')
            subsets.append(Subset(texture, tuple(faces)))
        objects.append(Object(buffers[index], vertices, (low, high), tuple(subsets)))
    return Model(tuple(objects), tuple(textures))


def companion_sections(data):
    words = list(unpack(data, 0, '5I'))
    key = 0 if words[1] == 0x14 else words[0] >> 5
    sections = []
    for word in words[1:]:
        sections.append(word ^ key)
        key = key * 5 // 7
    if sections[0] != 0x14 or not all(a < b for a, b in zip(sections, sections[1:])) \
            or sections[-1] > len(data):
        raise ValueError('Invalid companion header')
    return words[0] & 31, tuple(sections)


LIST_SIZES = {0xFE: 15, 0xFD: 2, 0xF9: 15, 0xF8: 15, 0xF7: 4, 0xF6: 4, 0xFB: 2}


def run_program(data, cursor):
    """Object lists written by one section-1 byte program."""
    lists, current, position = {}, None, 0
    while True:
        op = unpack(data, cursor, 'B')[0]
        cursor += 1
        if op == 0xFF:
            return lists
        if op in LIST_SIZES:
            current, position = op, 0
            lists[op] = [LIST_EMPTY] * LIST_SIZES[op]
            continue
        if current is None or position >= LIST_SIZES[current] or op > 0xE1:
            raise ValueError('Invalid draw program byte')
        lists[current][position] = op if op < 0xE0 else (0xFF if op == 0xE0 else 0xFE)
        position += 1


def read_companion(data):
    flags, sections = companion_sections(data)
    base = sections[0]
    cursor, lists = base + 4, {}
    while True:
        kind, relative = unpack(data, cursor, 'II')
        if kind == 0:
            break
        if kind == 1:
            lists.update(run_program(data, base + relative))
        cursor += 8
    if 0xFE not in lists:
        raise ValueError('Missing primary draw list')
    joints, base, i = [], sections[3], 0
    while True:
        relative = unpack(data, base + 4 * i, 'I')[0]
        if relative == 0:
            break
        obj, a, b, joint_flags = unpack(data, base + relative + 8, '4B')
        joints.append(Joint(obj, a, b, joint_flags))
        i += 1
        if i > 16:
            raise ValueError('Too many joints')
    return Companion(flags, sections, {k: tuple(v) for k, v in lists.items()}, tuple(joints))
