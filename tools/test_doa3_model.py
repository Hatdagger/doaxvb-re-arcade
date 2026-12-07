# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic DOA3 model and companion fixtures; no game data."""
import struct
import unittest

from doa3_model import read_companion, read_model, strip_faces, strip_length


# Section offsets of the synthetic companion.
SECTIONS = (20, 96, 112, 128)


def model_fixture():
    data = bytearray(0x500)
    data[0:4] = b'XPR0'
    struct.pack_into('<4I', data, 4, 0x500, 0x400, 0x80000000, 0x12C)
    data[20:24] = b'MDL\0'
    struct.pack_into('<4I', data, 24, 1, 1, 0, 1)
    struct.pack_into('<I', data, 40, 0x30)
    data[0x30:0x34] = b'OBJ\0'
    struct.pack_into('<HH4I', data, 0x3C, 0, 4, 4, 0, 4, 0x130)
    struct.pack_into('<II', data, 0x90, 0x80000000, 0x25)
    struct.pack_into('<II', data, 0x90 + 0x68, 1, 0)
    struct.pack_into('<I', data, 0x90 + 0x7C, 1)
    struct.pack_into('<4I', data, 0x90 + 0x84, 0x80, 0, 2, 0)
    struct.pack_into('<4H', data, 0x130, 0, 1, 2, 3)
    struct.pack_into('<3I', data, 0x140, 0x00800001, 0, 0)
    struct.pack_into('<5I', data, 0x14C, 0x00040001, 0x80, 0, 0x0661012A, 0)
    for i in range(4):
        struct.pack_into('<8f', data, 0x400 + 32 * i, i & 1, i >> 1, 0, 0, 0, 1, 0, 0)
    return data


def companion_fixture():
    data = bytearray(0xA0)
    struct.pack_into('<5I', data, 0, 1, *SECTIONS)
    struct.pack_into('<II', data, 0x18, 1, 0x18)
    program = bytes([0xFE, 1, 0xE0, *range(2, 15), 0xFD, 20, 21, 0xF9, 30, 0xFF])
    data[0x2C:0x2C + len(program)] = program
    struct.pack_into('<I', data, 0x80, 8)
    data[0x90:0x94] = bytes([3, 4, 8, 1])
    return data


class Doa3ModelTests(unittest.TestCase):
    def test_strip_helpers(self):
        self.assertEqual(strip_length([(0, 0, 2, 0)]), 4)
        self.assertEqual(strip_length([(0, 0, 2, 0), (0, 4, 2, 0), (0, 10, 3, 2)]), 18)
        self.assertEqual(strip_faces((0, 1, 2, 3)), (0, 1, 2, 2, 1, 3))
        self.assertEqual(strip_faces((0, 1, 1, 2)), ())

    def test_model(self):
        model = read_model(bytes(model_fixture()))
        self.assertEqual(len(model.objects), 1)
        obj = model.objects[0]
        self.assertEqual((obj.vertex_data, obj.vertex_count, obj.split), (0x400, 4, (0, 4)))
        self.assertEqual(obj.subsets[0].texture, 0)
        self.assertEqual(obj.subsets[0].faces, (0, 1, 2, 2, 1, 3))
        self.assertEqual(model.textures[0].data, 0x480)

    def test_model_refusals(self):
        data = model_fixture()
        struct.pack_into('<H', data, 0x136, 9)
        with self.assertRaises(ValueError):
            read_model(bytes(data))
        data = model_fixture()
        struct.pack_into('<I', data, 0x94, 0x26)
        with self.assertRaises(ValueError):
            read_model(bytes(data))

    def test_companion(self):
        companion = read_companion(bytes(companion_fixture()))
        self.assertEqual(companion.sections, SECTIONS)
        self.assertEqual(companion.lists[0xFE][:3], (1, 0xFF, 2))
        self.assertEqual(companion.lists[0xFD], (20, 21))
        self.assertEqual(companion.joints[0].object, 3)
        self.assertEqual((companion.joints[0].bone_a, companion.joints[0].bone_b), (4, 8))

    def test_salted_companion(self):
        data = companion_fixture()
        word0 = (0x40 << 5) | 1
        key = word0 >> 5
        plain = struct.unpack_from('<4I', data, 4)
        struct.pack_into('<I', data, 0, word0)
        for i, value in enumerate(plain):
            struct.pack_into('<I', data, 4 + 4 * i, value ^ key)
            key = key * 5 // 7
        self.assertEqual(read_companion(bytes(data)).sections, SECTIONS)

    def test_bad_program(self):
        data = companion_fixture()
        data[0x2F] = 0xE5
        with self.assertRaises(ValueError):
            read_companion(bytes(data))


if __name__ == '__main__':
    unittest.main()
