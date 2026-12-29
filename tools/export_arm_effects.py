"""Build an optional private first-person arm-effects bank from Punchy 3.2d."""
import argparse
from hashlib import sha256
from pathlib import Path
from struct import pack
from zipfile import ZipFile


def pixels(raw):
    import struct, zlib
    if raw[:8] != b'\x89PNG\r\n\x1a\n' or raw[12:16] != b'IHDR':
        raise ValueError("Expected a PNG")
    w,h,depth,kind,compression,filt,interlace = struct.unpack('>IIBBBBB',raw[16:29])
    if (w,depth,kind,compression,filt,interlace)!=(64,8,6,0,0,0) or h not in (32,64):
        raise ValueError("Expected a 64x32 or 64x64 RGBA8 overlay")
    chunks = []
    i=8
    while i<len(raw):
        length = struct.unpack('>I', raw[i:i+4])[0]
        chunk = raw[i+4:i+8+length]
        if zlib.crc32(chunk)!=struct.unpack('>I',raw[i+8+length:i+12+length])[0]:
            raise ValueError("Invalid PNG checksum")
        if chunk[:4]==b'IDAT':
            chunks.append(chunk[4:])
        i+=length+12
    size=h*(4*w+1)
    buf=zlib.decompressobj()
    body=buf.decompress(b''.join(chunks),size+1)
    if len(body)!=size or not buf.eof:
        raise ValueError("Invalid RGBA data")
    prev=bytearray(w*4)
    rows=[]
    for y in range(h):
        offset=y*(w*4+1)
        mode=body[offset]
        row=bytearray(body[offset+1:offset+1+4*w])
        for j,b in enumerate(row):
            a=row[j-4] if j>=4 else 0
            up=prev[j]
            c=prev[j-4] if j>=4 else 0
            if mode==4:
                p=a+up-c
                inc=min((a,up,c),key=lambda t:abs(t-p))
            elif mode<4:
                inc=(0,a,up,(a+up)//2)[mode]
            else:
                raise ValueError("Unknown PNG filter")
            row[j]=(b+inc)%256
        rows.append(row[3::4])
        prev=row
    return rows


def faces(bounds, uvs):
    x0,x1,y0,y1,z0,z1 = bounds
    if not x0<x1 or not y0<y1 or not z0<z1:
        raise ValueError("Degenerate arm surface")
    points = [(x,y,z) for z in (z0,z1) for y in (y0,y1) for x in (x0,x1)]
    sides = ((0,4,6,2),(5,1,3,7),(4,0,1,5),(2,6,7,3),(1,0,2,3),(4,5,7,6))
    for side,(u0,v0,u1,v1) in zip(sides,uvs,strict=True):
        for i,uv in zip(side,((u0,v0),(u1,v0),(u1,v1),(u0,v1)),strict=True):
            yield pack('<5f',*points[i],*uv)


def mask(rows, left, slim, sweat):
    # PunchyArmRenderer.getFreezeMask and getSweatMask use a four-pixel
    # strip per face, even when it wraps a three-pixel slim arm.
    u,v = (32,60) if left and not sweat else (40,28)
    width = 3 if slim else 4
    lo = -1 if left else 1-width
    hi = lo+width
    depth,w,h = (.09,.65,.15) if sweat else (.45,1,1)
    for j in range(16 if sweat else 4):
        for i in range(16):
            if not rows[v+j][u+i]:
                continue
            side,k = divmod(i,4)
            y0,y1 = 6+j+(1-h)/2,7+j-(1-h)/2
            a = (1-w)/2 - (depth if k==0 else 0)
            b = (1-w)/2 - (depth if k==3 else 0)
            if side in (0,2):
                x0,x1 = (hi,hi+depth) if side==0 else (lo-depth,lo)
                z0,z1 = k-2+a,k-1-b
            else:
                x0,x1 = lo+k*width/4+a,lo+(k+1)*width/4-b
                z0,z1 = (-2-depth,-2) if side==1 else (2,2+depth)
            uv = ((u+i)/64,(v+j)/64,(u+i+1)/64,(v+j+1)/64)
            yield from faces((x0,x1,y0,y1,z0,z1),[uv]*6)


def burn(rows, left, slim):
    # The original arm atlas is unmodified. A small offset prevents
    # coplanar triangles fighting the local player's original skin.
    width = 3 if slim else 4
    lo = -1 if left else 1-width
    legacy = len(rows)==32
    x,y = (32,48) if left and not legacy else (40,16)
    def uv(u,v,w,h):
        return ((x+u)/64,(y+v)/len(rows),(x+u+w)/64,(y+v+h)/len(rows))
    sides = [uv(0,4,4,12),uv(4+width,4,4,12),uv(4,0,width,4),
             uv(4+width,0,width,4),uv(4,4,width,12),uv(8+width,4,width,12)]
    if left and legacy:
        sides[0],sides[1] = sides[1],sides[0]
        sides = [(u1,v0,u0,v1) for u0,v0,u1,v1 in sides]
    yield from faces((lo-.01,lo+width+.01,-2.01,10.01,-2.01,2.01),sides)


def string(value):
    data=value.encode('ascii')
    return pack('<H',len(data))+data


def export(jar, output):
    names={'burn':'burn_hand_overlay','legacy':'burn_hand_overlay_legacy'}
    for name, count in [('freeze',3),('mud',3),('sweat',4)]:
        for i in range(1,count+1):
            names[name+str(i)]=f'{name}_tip_{i}'
    textures={}
    records=[]
    with ZipFile(jar) as source:
        for effect,stem in names.items():
            info=source.getinfo(f'assets/punchy/textures/misc/arm_{stem}.png')
            if info.file_size>65536:
                raise ValueError("Oversized arm texture")
            raw=source.read(info)
            rows=pixels(raw)
            if len(rows)!=(32 if effect=='legacy' else 64):
                raise ValueError("Unexpected arm texture height")
            digest=sha256(raw).hexdigest()[:24]
            textures[digest]=raw
            for slim in (False,True):
                for left in (False,True):
                    code=('s' if slim else 'w')+('l' if left else 'r')+effect
                    if effect in ('burn','legacy'):
                        data=b''.join(burn(rows,left,slim))
                    else:
                        data=b''.join(mask(rows,left,slim,effect.startswith('sweat')))
                    if not data or len(data)%80 or len(data)>80*1536:
                        raise ValueError("Invalid arm mesh "+code)
                    blend=int(effect.startswith(('burn','legacy','sweat')))
                    records.append(string(code)+pack('<H',1)+string(digest)+
                                   pack('<HBI',0,blend,len(data)//80)+data)
    config=output/'config'
    art=output/'resource_packs/Punchy/textures/punchy/items'
    for d in (config,art):
        d.mkdir(parents=True,exist_ok=True)
    for digest,raw in textures.items():
        (art/(digest+'.png')).write_bytes(raw)
    target=config/'arm_effects.bin'
    target.write_bytes(pack('<4sI',b'PHM3',len(records))+b''.join(records))
    return target


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('jar',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    print(export(args.jar,args.output))
