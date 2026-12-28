"""Check native first-person wrist and weapon-tip coordinates against source tracks."""
import argparse
import bisect
import csv
import math
import sys
from pathlib import Path
from zipfile import ZipFile

from export_animations import FIRST, RIGS, decode

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("source", type=Path)
parser.add_argument("pose_math_directory", type=Path, help="Directory containing Epic Fight tools/pose_math.py")
parser.add_argument("samples", type=Path)
args = parser.parse_args()
sys.path.insert(0, str(args.pose_math_directory.resolve()))
from pose_math import apply


def curve(channel, t, default):
    if channel is None:
        return default
    if not isinstance(channel, dict):
        return channel if isinstance(channel, list) else [channel] * 3
    pairs = sorted((float(k), v) for k, v in channel.items())
    stamps = [x for x, _ in pairs]

    def key(i, side="post"):
        v = pairs[max(0, min(len(pairs)-1, i))][1]
        if isinstance(v, dict):
            return v.get(side, v["post"])
        return v

    i = bisect.bisect_right(stamps, t) - 1
    if i < 0 or i + 1 >= len(stamps):
        return key(i)
    a, b = key(i), key(i+1, "pre")
    u = (t - stamps[i]) / (stamps[i+1] - stamps[i])
    if any(isinstance(v, dict) and v.get("lerp_mode") == "catmullrom" for _, v in pairs[i:i+2]):
        return [0.5 * (2*p + (q-r)*u + (2*r-5*p+4*q-s)*u*u + (3*p-r-3*q+s)*u**3)
                for r,p,q,s in zip(key(i-1), a, b, key(i+2, "pre"))]
    dest = pairs[i+1][1]
    if isinstance(dest, dict):
        if dest.get("easing") == "easeInOutSine":
            u = (1-math.cos(math.pi*u))/2
        elif dest.get("easing") == "easeOutBack":
            u = 1+2.70158*(u-1)**3+1.70158*(u-1)**2
    return [x + u*(y-x) for x,y in zip(a,b)]


with ZipFile(args.source) as source:
    clips = decode(source.read(FIRST))["animations"]
    bones = {b["name"]: b for b in decode(source.read(RIGS["first"]))["minecraft:geometry"][0]["bones"]}


def point(name, t, part, end):
    p = bones[part]["pivot"]
    if end:
        p = [v+d for v,d in zip(p, [1.5, -.4, -9.5])]
    while part:
        node = bones[part]
        track = clips[name]["bones"].get(part, {})
        pivot = node["pivot"]
        shift = curve(track.get("position"), t, [0]*3)
        scale = curve(track.get("scale"), t, [1]*3)
        angles = curve(track.get("rotation"), t, [0]*3)
        angles = [(a+r)*s for a,r,s in zip(angles,node.get("rotation",[0]*3),[-1,1,-1])]
        p = [o+(v-o)*s for v,o,s in zip(p,pivot,scale)]
        p = apply(p, [(pivot,shift,angles)])
        part = node.get("parent")
    return p


counts = {}
worst = (0, "")
with args.samples.open() as f:
    for name, left, stamp, *coords in csv.reader(f, delimiter="\t"):
        t = float(stamp)
        joint = "itemgrip_left" if int(left) else "itemgrip_right"
        if coords[0] == "hidden":
            raw = curve(clips[name]["bones"][joint]["position"], t, [0]*3)
            if max(map(abs, raw)) <= 4096:
                raise ValueError(f"Visible grip hidden in {name} at {t}")
            continue
        for end in (0,1):
            ref = point(name,t,joint,end)
            error = math.dist(ref, list(map(float, coords[3*end:3*end+3])))
            if not math.isfinite(error):
                raise ValueError(name)
            counts[name] = max(counts.get(name,0),error)
            worst = max(worst,(error,(name,left,t,end)))
print("Checked",len(counts),"animated clips. Worst error in model pixels:",worst)
failures = {k:v for k,v in counts.items() if v > .005}
print("Outside 0.005 model pixels",failures)
if set(counts) != {k for k,v in clips.items() if v.get("bones")} or failures:
    raise SystemExit(1)
