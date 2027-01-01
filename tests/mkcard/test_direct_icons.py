# SPDX-License-Identifier: MPL-2.0
import struct
import sys
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/mkcard'))
import direct_icons


class DirectIcons(unittest.TestCase):
    def test_disk_objects(self):
        normal = set()
        for name in ('PiNet', 'PiMon', 'AmiPiPlay', 'UpdateStatus'):
            tool = name != 'UpdateStatus'
            data = direct_icons.icon(name, tool=tool)
            self.assertEqual(data[:4], b'\xe3\x10\0\1')
            self.assertEqual(data[48], 3 if tool else 4)
            offset = 78
            for _ in range(2):
                self.assertEqual(struct.unpack_from('>HHH', data, offset+4), (64, 64, 2))
                self.assertTrue(any(data[offset+20:offset+1044]))
                offset += 1044
            if not tool:
                self.assertEqual(data[offset+4:offset+12], b'C:IconX\0')
                offset += 12
            self.assertEqual(data[offset:offset+4], b'FORM')
            self.assertEqual(struct.unpack_from('>I', data, offset+4)[0], len(data)-offset-8)
            self.assertEqual(data[offset+8:offset+16], b'ICONFACE')
            offset += 26
            images = []
            for _ in range(2):
                tag, size, version, limit, flags = struct.unpack_from('>4sIIIH', data, offset)
                self.assertEqual((tag, version, limit, flags), (b'ARGB', 1, size-11, 0))
                pixels = zlib.decompress(data[offset+18:offset+8+size])
                self.assertEqual(len(pixels), 64*64*4)
                self.assertEqual((min(pixels[::4]), max(pixels[::4])), (0, 255))
                images.append(pixels)
                offset += 8 + size + size%2
            self.assertEqual(offset, len(data))
            self.assertNotEqual(*images)
            self.assertEqual(images[0][::4], images[1][::4])
            normal.add(images[0])
        self.assertEqual(len(normal), 4)
