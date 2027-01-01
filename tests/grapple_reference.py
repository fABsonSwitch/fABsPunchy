"""Compare ParCool's active Bedrock attachment to the supplied Java item."""
from pathlib import Path
import json
import subprocess
import sys
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
from held_models import FACES, corners, transform, uv


def check(exe, jar, package):
    with ZipFile(jar) as archive:
        hook = json.loads(archive.read("assets/parcool/models/item/grappling_hook_in_hand.json"))
    with ZipFile(package) as archive:
        root = "fABsParcool/resource_packs/ParCool/"
        entity = archive.read(root+"attachables/parcool.grappling_hook.json")
        geo = archive.read(root+"models/entity/parcool.grappling_hook.geo.json")
    vertex = transform(hook, {})
    ref = exe.with_suffix(".vertices")
    with ref.open("w") as output:
        for part in hook["elements"]:
            points = list(corners(part))
            for side, indices in FACES.items():
                if side not in part["faces"] or len({tuple(points[i]) for i in indices})<4:
                    continue
                for i, tex in zip(indices, uv(part["faces"][side]), strict=True):
                    print(*vertex(points[i]), *tex, file=output)
    a, b = exe.with_suffix(".entity"), exe.with_suffix(".geometry")
    a.write_bytes(entity)
    b.write_bytes(geo)
    subprocess.run([exe,a,b,ref],check=True)


if __name__ == "__main__":
    check(*map(Path,sys.argv[1:]))
