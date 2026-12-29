"""Check packed archery geometry independently of the exporter.

Run with Python 3.10+ and ARCHERY_ZIP PUNCHY_JAR CONFIG_DIR [CROSSBOW_ZIP].
For unittest discovery, set PUNCHY_ARCHERY_SOURCE, PUNCHY_JAR and PUNCHY_ARCHERY_CONFIG.
Set PUNCHY_CROSSBOW_SOURCE for the six crossbow stages.
"""
import hashlib
import io
import json
import math
import os
from pathlib import Path
import struct
import sys
import unittest
import zlib
from zipfile import ZipFile

ENV=("PUNCHY_ARCHERY_SOURCE","PUNCHY_JAR","PUNCHY_ARCHERY_CONFIG")
NAMES=("minecraft:bow",)+tuple("minecraft:bow#pulling_"+str(i) for i in range(3))
CROSS_STATES=("","pulling_0","pulling_1","pulling_2","arrow","firework")
CROSS_NAMES=tuple("minecraft:crossbow"+("#"+s if s else "") for s in CROSS_STATES)
FACES={"north":(6,4,0,2),"south":(3,1,5,7),"west":(2,0,1,3),
       "east":(7,5,4,6),"up":(2,3,7,6),"down":(1,0,4,5)}


def add(a,b,factor=1):
    return tuple(x+factor*y for x,y in zip(a,b,strict=True))


def rotate(p,angles):
    x,y,z=p
    a,b,c=map(math.radians,angles)
    co,si=math.cos,math.sin
    x,y=x*co(c)-y*si(c),x*si(c)+y*co(c)
    x,z=x*co(b)+z*si(b),-x*si(b)+z*co(b)
    return x,y*co(a)-z*si(a),y*si(a)+z*co(a)


def normal(quad):
    p,q,r=(v[:3] for v in quad[:3])
    a,b=add(q,p,-1),add(r,p,-1)
    return tuple(a[i-2]*b[i-1]-a[i-1]*b[i-2] for i in range(3))


def dot(a,b):
    return sum(x*y for x,y in zip(a,b,strict=True))


def vertex(element,index,view,hand,tuning):
    p=tuple(element["to" if mask&index else "from"][axis] for axis,mask in enumerate((4,2,1)))
    r=element.get("rotation")
    if r:
        angles=[r["angle"] if name==r["axis"] else 0 for name in "xyz"]
        p=add(rotate(add(p,r["origin"],-1),angles),r["origin"])
    scaled=[(v-8)*s for v,s in zip(p,view.get("scale",[1,1,1]),strict=True)]
    angles=list(view["rotation"])
    shift=list(view["translation"])
    if hand=="left":
        shift[0]*=-1
        angles[1]*=-1
        angles[2]*=-1
    p=add(rotate(scaled,angles),shift)
    if hand!="first":return p
    triple=lambda name:[tuning[name+k] for k in "XYZ"]
    p=add(p,add(triple("off"),(0,.11,-.13)),16)
    p=rotate(p,triple("rot"))
    p=add(p,add(triple("pivot"),(-.04,-.14,.11)),16)
    return tuple(v*tuning["scale"] for v in p)


class Bank(io.BytesIO):
    def unpack(self,fmt):
        st=struct.Struct("<"+fmt)
        return st.unpack(self.read(st.size))

    def text(self):
        length,=self.unpack("H")
        if not 0<length<=256:raise ValueError("bad string length")
        return self.read(length).decode("ascii")

    def bow_entries(self,keys=NAMES):
        signature,count=self.unpack("4sI")
        if signature!=b"PHM3" or count>8192:raise ValueError("expected PHM3")
        bows={}
        for _ in range(count):
            key=self.text()
            layers={}
            n,=self.unpack("H")
            if not 0<n<=16:raise ValueError("bad layer count")
            for _ in range(n):
                texture=self.text()
                steps,=self.unpack("H")
                if steps:self.seek(6+4*steps,1)
                flags,quads=self.unpack("BI")
                if not 0<quads<=16384:raise ValueError("bad quad count")
                if key not in keys:
                    self.seek(80*quads,1)
                    continue
                if steps or flags or texture in layers:raise ValueError("unexpected bow layer")
                layers[texture]=[self.unpack("5f") for _ in range(4*quads)]
            if key in keys:
                if key in bows:raise ValueError("duplicate bow")
                bows[key]=layers
            elif key.startswith(keys[0]+"#"):
                raise ValueError("unexpected bow stage")
        if self.tell()!=self.getbuffer().nbytes:raise ValueError("trailing or missing geometry")
        return bows


class GeometryChecks:
    keys=NAMES
    expected_count=1896
    textures={}

    def test_geometry_and_winding(self):
        for hand,bank in self.banks.items():
            self.assertEqual(set(bank),set(self.keys))
            largest=0
            total=nonzero=0
            for key,model in zip(self.keys,self.models,strict=True):
                view=(self.models[0]["display"]["thirdperson_righthand"] if hand=="first" else
                      model["display"]["thirdperson_"+hand+"hand"])
                layers={k:iter(v) for k,v in bank[key].items()}
                self.assertEqual(set(layers),{self.textures.get(tex,tex) for tex in model["textures"].values()})
                for part in model["elements"]:
                    points=[vertex(part,i,view,hand,self.profiles["right"]) for i in range(8)]
                    for side,face in part["faces"].items():
                        texture=model["textures"][face["texture"][1:]]
                        quad=[next(layers[self.textures.get(texture,texture)]) for _ in range(4)]
                        u,v,x,y=face["uv"]
                        uv=[(u,v),(u,y),(x,y),(x,v)]
                        target=[]
                        for i,index in enumerate(FACES[side]):
                            a,b=uv[(i+face.get("rotation",0)//90)%4]
                            target.append((*points[index],a/16,b/16))
                        for written,want in zip(quad,target,strict=True):
                            distance=math.dist(written,want)
                            self.assertLess(distance,.00001,(hand,key,texture,side))
                            largest=max(largest,distance)
                            total+=1
                        n,m=normal(quad),normal(target)
                        if math.hypot(*m)>1e-7:
                            self.assertGreater(dot(n,m),0,(hand,key,texture,side))
                            nonzero+=1
                self.assertTrue(all(next(v,None) is None for v in layers.values()))
            self.assertEqual(total,self.expected_count)
            print(f"{self.keys[0]} {hand} {len(bank)} poses, {total} vertices and UVs, {nonzero} nondegenerate faces, largest error {largest:.8g}")

    def test_left_profile(self):
        data=Bank((self.config/"held_offhand.bin").read_bytes())
        version,count=data.unpack("4sI")
        self.assertEqual(version,b"PHL1")
        found=[]
        for _ in range(count):
            key=data.text()
            values=data.unpack("10f")
            if key==self.keys[0]:found.append(values)
        self.assertEqual(len(found),1)
        p=self.profiles["left"]
        expected=[p["scale"]]+[p[name+c] for name in ("off","rot","pivot") for c in "XYZ"]
        self.assertLess(math.dist(found[0],expected),1e-6)


class BowBanks(GeometryChecks,unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not all(os.getenv(k) for k in ENV):raise unittest.SkipTest("local bow inputs not supplied")
        source,jar,cls.config=(Path(os.environ[k]) for k in ENV)
        with ZipFile(source) as z:
            cls.models=[json.loads(z.read("assets/minecraft/models/item/bow"+suffix+".json"))
                        for suffix in ("","_pulling_0","_pulling_1","_pulling_2")]
        with ZipFile(jar) as z:
            folder="resourcepacks/punchy/assets/minecraft/punchy/"
            cls.profiles=json.loads(z.read(folder+"compat/tuning_template.json"))["item"]["BOW"]["transforms"]
            cls.timeline=json.loads(z.read(folder+"animations/player.animation.json"))["animations"]["use_bow_right"]["timeline"]
        cls.banks={k:Bank((cls.config/name).read_bytes()).bow_entries() for k,name in
                   [("first","held.bin"),("left","held_third_left.bin"),("right","held_third_right.bin")]}

    def test_arrow_surfaces_and_cue(self):
        self.assertIn("left_switch_item_minecraft:arrow;",self.timeline["0.0"])
        self.assertIn("hide_left_switch_item_minecraft:arrow;",self.timeline["0.5"])
        self.assertIn("start_mesh_animation;",self.timeline["0.5"])
        thresholds=[v["predicate"].get("pull",0) for v in self.models[0]["overrides"]]
        self.assertEqual(thresholds,[0,.65,.9])
        for hand,bank in self.banks.items():
            self.assertNotIn("items/arrow",bank[NAMES[0]])
            for key in NAMES[1:]:
                data=bank[key]["items/arrow"]
                self.assertEqual(len(data),24)
                faces=[data[i:i+4] for i in range(0,24,4)]
                flat=[q for q in faces if math.hypot(*normal(q))>1e-6]
                self.assertEqual(len(flat),2,(hand,key))
                top,bottom=flat
                self.assertEqual({v[:3] for v in top},{v[:3] for v in bottom})
                self.assertEqual({v[:3]:v[3:] for v in top},{v[:3]:v[3:] for v in bottom})
                self.assertLess(dot(normal(top),normal(bottom)),0)
            # The supplied Java clock starts at the mesh cue. Check both
            # sides of every boundary against the actual packed stages.
            for tick,stage in [(0,0),(9,0),(10,1),(22,1),(23,2),(27,2),(28,3),(40,3)]:
                elapsed=tick-10
                reference=sum(elapsed/20>=t for t in thresholds)
                self.assertEqual(stage,reference)
                self.assertEqual(int(tick<10)+int("items/arrow" in bank[NAMES[stage]]),1)

def alpha_counts(raw):
    """Read all 32 rows, including PNG row predictors, without an imaging dependency."""
    if raw[:8]!=b"\x89PNG\r\n\x1a\n" or struct.unpack_from(">IIBBBBB",raw,16)!=(32,32,8,6,0,0,0):
        raise ValueError("expected 32 x 32 RGBA input")
    chunks=[]
    i=8
    while i<len(raw):
        length,kind=struct.unpack_from(">I4s",raw,i)
        if kind==b"IDAT":chunks.append(raw[i+8:i+8+length])
        i+=12+length
    scan=zlib.decompress(b"".join(chunks))
    if len(scan)!=129*32:raise ValueError("truncated 32 x 32 texture")
    pixels=[]
    above=bytes(128)
    for j in range(0,len(scan),129):
        mode=scan[j]
        row=bytearray(scan[j+1:j+129])
        for k in range(128):
            a,b,c=row[k-4] if k>=4 else 0,above[k],above[k-4] if k>=4 else 0
            p=a+b-c
            paeth=min((a,b,c),key=lambda x:abs(x-p))
            row[k]=(row[k]+(0,a,b,(a+b)//2,paeth)[mode])&255
        pixels.extend(row[3::4])
        above=row
    return pixels.count(255),pixels.count(0)


def unit(v):
    return tuple(c/math.hypot(*v) for c in v)


def center(vertices):
    return tuple(sum(v[k] for v in vertices)/len(vertices) for k in range(3))


def camera_axis(local):
    # inspection::socket(false) at rest. No translation acts on a vector.
    v=local
    for rotation in ((0,180,0),(-90,0,0),(-100.03983,0,0),(0,-6.46188,0),(0,0,-8.56324)):
        v=rotate(v,rotation)
    return v[0],-v[1],-v[2]


class CrossbowBanks(GeometryChecks,unittest.TestCase):
    keys=CROSS_NAMES
    expected_count=7872

    @classmethod
    def setUpClass(cls):
        if not all(os.getenv(k) for k in ENV[1:]+("PUNCHY_CROSSBOW_SOURCE",)):
            raise unittest.SkipTest("local crossbow inputs not supplied")
        cls.config=Path(os.environ[ENV[2]])
        with ZipFile(os.environ["PUNCHY_CROSSBOW_SOURCE"]) as z:
            cls.models=[json.loads(z.read("assets/minecraft/models/item/crossbow"+
                        ("_"+stage if stage else "")+".json")) for stage in CROSS_STATES]
            cls.sources={name:z.read("assets/minecraft/textures/"+name+".png")
                         for name in ("item/crossbow","item/3darrow","item/firework_rocket")}
        cls.textures={name:hashlib.sha256(data).hexdigest()[:24] for name,data in cls.sources.items()}
        with ZipFile(os.environ[ENV[1]]) as z:
            folder="resourcepacks/punchy/assets/minecraft/punchy/"
            cls.profiles=json.loads(z.read(folder+"compat/tuning_template.json"))["item"]["CROSSBOW"]["transforms"]
            cls.timeline=json.loads(z.read(folder+"animations/player.animation.json"))["animations"]["use_crossbow_right"]["timeline"]
        cls.banks={k:Bank((cls.config/name).read_bytes()).bow_entries(cls.keys) for k,name in
                   [("first","held.bin"),("left","held_third_left.bin"),("right","held_third_right.bin")]}

    def test_atlas_resolution_and_masks(self):
        directory=self.config.parent/"resource_packs/Punchy/textures/punchy/items"
        for name,count in (("item/crossbow",604),("item/3darrow",82),("item/firework_rocket",146)):
            data=(directory/(self.textures[name]+".png")).read_bytes()
            self.assertEqual(data,self.sources[name])
            self.assertEqual(alpha_counts(data),(count,1024-count))
        self.assertTrue(all(m["texture_size"]==[32,32] for m in self.models))
        print("3 byte-identical 32 x 32 RGBA textures, 604/82/146 opaque pixels")

    def test_projectiles_and_direction(self):
        self.assertIn("start_mesh_animation;",self.timeline["0.7917"])
        self.assertFalse(any("switch_item_minecraft:arrow" in v for v in self.timeline.values()))
        overrides=self.models[0]["overrides"]
        self.assertEqual([v["model"] for v in overrides],["item/crossbow_"+name for name in CROSS_STATES[1:]])
        self.assertEqual([v["predicate"].get("pull",0) for v in overrides[:3]],[0,.58,1])
        self.assertEqual(overrides[3]["predicate"],{"charged":1})
        self.assertEqual(overrides[4]["predicate"],{"charged":1,"firework":1})
        body,arrow,rocket=(self.textures[k] for k in ("item/crossbow","item/3darrow","item/firework_rocket"))
        for hand,bank in self.banks.items():
            grips=[]
            draw=[]
            for stage,(key,model) in enumerate(zip(self.keys,self.models,strict=True)):
                layers=bank[key]
                self.assertEqual(set(layers),{body} if not stage else {body,rocket if stage==5 else arrow})
                # Recover named reference parts from the emitted data, with
                # independent layer offsets for the packed projectile.
                streams={texture:iter(data) for texture,data in layers.items()}
                parts={}
                for part in model["elements"]:
                    entries=part["faces"].values()
                    tex={model["textures"][face["texture"][1:]] for face in entries}
                    self.assertEqual(len(tex),1)
                    stream=streams[self.textures[tex.pop()]]
                    location=tuple(part["from"])
                    parts[location]=center([next(stream) for _ in range(4*len(entries))])
                stock=parts[(7,0,0)]
                grip=parts[(7,-2.08319,4.43751)]
                front=parts[(7.00001,.00001,14.50001)]
                grips.append((stock,grip,front))
                direction=unit(add(front,stock,-1))
                expected=rotate((0,0,-1),(0,21 if hand=="first" else 0,0))
                self.assertLess(math.dist(direction,expected),.00001)
                if not stage:continue
                payload=layers[rocket if stage==5 else arrow]
                self.assertEqual(len(payload),24*(8 if stage==5 else 19))
                if stage==5:
                    tail=parts[(7.75,1.5,6.25)]
                    nose=parts[(7.5,1.25,16.5)]
                else:
                    z=(9.75,8.5,6.75,6.75)[stage-1]
                    tail=parts[(8,1.5,z)]
                    nose=parts[(8,1.5,z+7.5)]
                    draw.append(dot(add(tail,stock,-1),direction))
                self.assertLess(math.dist(unit(add(nose,tail,-1)),direction),.00001)
            self.assertTrue(all(p==grips[0] for p in grips))
            self.assertLess(math.dist(draw,[6.3,5.175,3.6,3.6]),.00001)
            if hand=="first":
                camera=camera_axis(direction)
                # The resting shoulder turns the muzzle in and up. Positive
                # Z is forward. A mirrored rail reverses the horizontal aim.
                self.assertGreater(camera[2],0)
                self.assertGreater(camera[0],0)
                self.assertLess(math.dist(camera,camera_axis(expected)),.00001)
                print("First-hand rest axis in camera space",tuple(round(c,5) for c in camera))
            print(hand,"trigger center",tuple(round(c,5) for c in grip),"model pixels, 6 stable grips, arrow and rocket aligned")


if __name__=="__main__":
    if len(sys.argv) in (4,5) and not sys.argv[1].startswith("-"):
        if len(sys.argv)==5:os.environ["PUNCHY_CROSSBOW_SOURCE"]=sys.argv[4]
        os.environ.update(dict(zip(ENV,sys.argv[1:4],strict=True)))
        del sys.argv[1:]
    unittest.main(verbosity=2)
