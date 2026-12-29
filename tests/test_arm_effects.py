"""Offline arm mesh checks. PUNCHY_JAR enables the private source comparison."""
from hashlib import sha256
import inspect
import os
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import export_arm_effects as exporter
import package


def vertices(data):
    return tuple(struct.iter_unpack('<5f', b''.join(data)))


class Geometry(unittest.TestCase):
    def test_winding(self):
        vs=vertices(exporter.faces((-1,1,-1,1,-1,1),[(0,0,1,1)]*6))
        self.assertEqual(len(vs),24)
        for i in range(0,24,4):
            a,b,c,d=vs[i:i+4]
            u=[x-y for x,y in zip(b[:3],a)]
            v=[x-y for x,y in zip(c[:3],a)]
            normal=[u[j-2]*v[j-1]-u[j-1]*v[j-2] for j in range(3)]
            self.assertGreater(sum(x*y for x,y in zip(a,normal)),0)

    def test_masks(self):
        for slim in (False,True):
            for left in (False,True):
                rows=[bytearray(64) for _ in range(64)]
                x,y=(32,60) if left else (40,28)
                for i in range(16):
                    rows[y+3][x+i]=1
                vs=vertices(exporter.mask(rows,left,slim,False))
                self.assertEqual(len(vs),16*24)
                width=3 if slim else 4
                start=-1 if left else 1-width
                self.assertAlmostEqual(min(v[0] for v in vs),start-.45,places=5)
                self.assertAlmostEqual(max(v[0] for v in vs),start+width+.45,places=5)
                self.assertEqual({v[1] for v in vs},{9,10})
                self.assertEqual({v[4] for v in vs},{(y+3)/64,(y+4)/64})
                self.assertEqual(len(vertices(exporter.burn(rows,left,slim))),24)

    def test_default_excludes_effects(self):
        self.assertIsNone(inspect.signature(package.package).parameters['local_effects'].default)

    def test_invalid_bank(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            (folder/'config').mkdir()
            for raw in (b'', struct.pack('<4sI',b'PHM3',48)+b'\1\0', struct.pack('<4sI',b'PHM3',1)):
                (folder/'config/arm_effects.bin').write_bytes(raw)
                with self.assertRaises(ValueError):
                    package.add_effects({},folder)

    @unittest.skipUnless(os.getenv('PUNCHY_JAR'), 'Private 3.2d jar not selected')
    def test_source(self):
        with tempfile.TemporaryDirectory() as tmp, ZipFile(os.environ['PUNCHY_JAR']) as z:
            folder=Path(tmp)
            cache=exporter.export(os.environ['PUNCHY_JAR'],folder)
            original=cache.read_bytes()
            self.assertEqual(struct.unpack_from('<4sI',original),(b'PHM3',48))
            self.assertEqual(exporter.export(os.environ['PUNCHY_JAR'],folder).read_bytes(),original)
            files={}
            package.add_effects(files,folder)
            self.assertEqual(len(files),13)
            for n in z.namelist():
                if not (n.startswith('assets/punchy/textures/misc/arm_') and n.endswith('.png')):
                    continue
                raw=z.read(n)
                digest=sha256(raw).hexdigest()[:24]
                self.assertEqual(files[f'resource_packs/Punchy/textures/punchy/items/{digest}.png'],raw)
            cache.write_bytes(original[:-1])
            with self.assertRaises(ValueError):
                package.add_effects({},folder)
            cache.write_bytes(original)
            path=next((folder/'resource_packs/Punchy/textures/punchy/items').glob('*.png'))
            path.write_bytes(b'corrupt')
            with self.assertRaises(ValueError):
                package.add_effects({},folder)


if __name__=='__main__':
    unittest.main()
