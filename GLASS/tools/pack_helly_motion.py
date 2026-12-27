"""Pack the exact 30fps transparent coral renders into small native sprite atlases.
Requires Pillow 11.3.0 and imagequant 1.1.6 (offline asset build only). The full frames are in the private mascot release archive.
python pack_helly_motion.py <Mascot directory> <output directory>
"""
from PIL import Image, ImageChops, ImageStat
import imagequant
from pathlib import Path
import argparse, json, hashlib, math
parser=argparse.ArgumentParser()
parser.add_argument("mascot",type=Path);parser.add_argument("output",type=Path)
a=parser.parse_args()
root=a.mascot; out=a.output
dirs={
    "idle":root/"01 Saturated"/"Transparent"/"Animation frames",
    "thinking":root/"Emotions"/"01 Thought"/"01 Saturated"/"Transparent frames",
    "navigate":root/"Emotions"/"05 Interest nod"/"01 Saturated"/"Transparent frames",
    "success":root/"Emotions"/"03 Admiration"/"01 Saturated"/"Transparent frames",
    "error":root/"Emotions"/"04 Boredom"/"01 Saturated"/"Transparent frames",
}
SIZE=96; COLS=12; ROWS=15; COUNT=180; FPS=30
union=(512,512,0,0)
alpha_table=[0]*9+[255]*247
for state,folder in dirs.items():
    bounds=(512,512,0,0)
    for i in range(1,COUNT+1):
        with Image.open(folder/f"frame{i:04d}.png") as im:
            assert im.size==(512,512) and im.mode=="RGBA",str(folder)
            b=im.getchannel("A").point(alpha_table).getbbox()
            assert b is not None
            bounds=(min(bounds[0],b[0]),min(bounds[1],b[1]),max(bounds[2],b[2]),max(bounds[3],b[3]))
    union=(min(union[0],bounds[0]),min(union[1],bounds[1]),max(union[2],bounds[2]),max(union[3],bounds[3]))
    print(state,"bounds",bounds,flush=True)
# Fixed crop across *every* frame and state, to preserve native camera and motion.
# Retain 8px margin for edge antialiasing, and square to match button geometry.
cx=(union[0]+union[2])/2;cy=(union[1]+union[3])/2
span=max(union[2]-union[0],union[3]-union[1])+16
left=math.floor(cx-span/2);top=math.floor(cy-span/2)
crop=(left,top,left+span,top+span)
out.mkdir(parents=True,exist_ok=True)
manifest={"description":"Original coral Saturated 6-second renders; original 30fps, no frame interpolation/generation; uniform crop and premultiplied Lanczos resize, 12 columns, 15 rows.","fps":FPS,"frames":COUNT,"frame_size":SIZE,"columns":COLS,"rows":ROWS,"source_crop":list(crop),"states":[]}
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def premult(im):return im.convert("RGBa")
for idx,(state,folder) in enumerate(dirs.items()):
    atlas=Image.new("RGBA",(COLS*SIZE,ROWS*SIZE))
    sources=hashlib.sha256()
    for i in range(COUNT):
        file=folder/f"frame{i+1:04d}.png"
        sources.update(bytes.fromhex(sha(file)))
        with Image.open(file) as im:
            # Work in explicitly premultiplied alpha so transparent edges remain correct.
            tile=premult(im.crop(crop)).resize((SIZE,SIZE),Image.Resampling.LANCZOS).convert("RGBA")
            atlas.paste(tile,((i%COLS)*SIZE,(i//COLS)*SIZE))
    p=out/f"{state}.png"
    # One consistent global RGBA palette per state; no dithering (avoids flicker).
    optimized=imagequant.quantize_pil_image(atlas,dithering_level=0.0,max_colors=256,min_quality=90,max_quality=100)
    # Evaluate quantization in premultiplied RGBA, then use lossless PNG if too lossy.
    diff=ImageChops.difference(premult(atlas),premult(optimized.convert("RGBA")))
    rms=ImageStat.Stat(diff).rms
    # Visible error must remain small, with particular care around alpha edges.
    chosen=optimized if max(rms)<2.5 else atlas
    chosen.save(p,optimize=True)
    reopened=Image.open(p).convert("RGBA")
    assert reopened.size==(COLS*SIZE,ROWS*SIZE)
    assert reopened.getpixel((0,0))[3]==0
    print(state,p.stat().st_size,"indexed",chosen.mode=="P","rms",rms,flush=True)
    manifest["states"].append({"name":state,"resource":340+idx,"source_path":folder.relative_to(root).as_posix(),"source_sha256_sequence":sources.hexdigest(),"sha256":sha(p),"bytes":p.stat().st_size,"indexed":chosen.mode=="P","quantizer":"libimagequant 1.1.6, no dithering","quantization_rms":rms})
(out/"manifest.json").write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
print("TOTAL",sum(s["bytes"] for s in manifest["states"]),"CROP",crop,flush=True)
