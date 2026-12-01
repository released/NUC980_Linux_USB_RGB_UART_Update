"""Generate the original red/white numeral icon used by the Windows resource."""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont


def generate(font_path, output):
    scale=1024
    image=Image.new('RGBA',(scale,scale),(0,0,0,0))
    draw=ImageDraw.Draw(image)
    draw.rounded_rectangle((0,0,scale-1,scale-1),radius=scale*0.16,fill='#D71920')
    font=ImageFont.truetype(str(font_path),int(scale*0.86))
    left,top,right,bottom=draw.textbbox((0,0),'9',font=font)
    x=(scale-(right-left))/2-left
    y=(scale-(bottom-top))/2-top
    draw.text((x,y),'9',font=font,fill='white')
    output.parent.mkdir(parents=True,exist_ok=True)
    image.resize((256,256),Image.Resampling.LANCZOS).save(
        output,format='ICO',sizes=[(n,n) for n in (16,20,24,32,48,64,128,256)])


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--font',type=Path,default=Path('C:/Windows/Fonts/segoeuib.ttf'))
    parser.add_argument('--output',type=Path,default=Path(__file__).resolve().parents[1]/'assets/app.ico')
    args=parser.parse_args()
    generate(args.font,args.output)
