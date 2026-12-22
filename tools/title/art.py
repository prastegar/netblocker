"""Generate new, original vector artwork with the netBlocker mark.
Maintainer tool only. Needs Inkscape, ImageMagick, Inter, a C compiler."""
from pathlib import Path
import subprocess as sp
from math import sin,pi
out=Path('build/art')
out.mkdir(parents=True,exist_ok=True)
sys=Path("native/sce_sys")
defs="""<defs>
<linearGradient id="glass" x2=".28" y2="1">
 <stop stop-color="#bfffee"/><stop offset=".18" stop-color="#5af7d4"/>
 <stop offset=".64" stop-color="#28cbd9"/><stop offset="1" stop-color="#4577fc"/>
</linearGradient>
<linearGradient id="deep" x2=".8" y2="1">
 <stop stop-color="#184d67"/><stop offset=".6" stop-color="#092547"/><stop offset="1" stop-color="#0b1831"/>
</linearGradient>
<linearGradient id="wave"><stop stop-color="#336eff"/><stop offset=".59" stop-color="#37e3d8"/><stop offset="1" stop-color="#94f0ff"/></linearGradient>
<radialGradient id="space" cx=".62" cy=".46" r=".7">
 <stop stop-color="#096478"/><stop offset=".48" stop-color="#0e2d50"/><stop offset="1" stop-color="#060e21"/>
</radialGradient>
<path id="shield" d="M256 52 Q266 52 280 59 L403 111 Q425 120 424 147 C421 291 379 385 271 451 Q256 460 241 451 C133 385 91 291 88 147 Q87 120 109 111 L232 59 Q246 52 256 52Z"/>
<g id="mark">
 <use href="#shield" fill="url(#glass)" stroke="#bfeeff" stroke-width="1.5"/>
 <use href="#shield" fill="url(#deep)" transform="translate(256 251) scale(.864) translate(-256 -251)" stroke="#69ffff" stroke-width="2"/>
 <path d="M112 149 Q116 274 159 330 L353 136 L256 94Z" fill="#befeff" opacity=".06"/>
 <g stroke-linecap="round" fill="none" stroke-width="30">
 <path d="M173 286L208 198 M232 301L281 179" stroke="#77ffe1"/>
 <path d="M305 282L340 194" stroke="#80c4ff"/></g>
</g></defs>""".replace(' href=', ' xlink:href=')
def render(label,w,h,body):
    source=out/(label+'.svg')
    png=source.with_suffix('.png')
    source.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{w}" height="{h}" viewBox="0 0 {w} {h}">'+defs+f'<rect width="{w}" height="{h}" fill="url(#space)"/>'+body+'</svg>')
    sp.run(['inkscape',str(source),'--export-filename='+str(png)],check=True)
    return png
def ribbons(w,h,ratio):
    body=''
    for i in range(32):
        points=[]
        for x in range(0,w+10,8):
            t=x/w
            y=h*(.55+(.03*i-.45)*.5+(.21-.011*i)*sin(t*pi*3+.4)+.09*sin(t*pi*4.2+i*.05))
            points.append(f'{x},{y:.2f}')
        body+=f'<polyline points="{" ".join(points)}" fill="none" stroke="url(#wave)" stroke-width="{ratio}" opacity="{(.17 if i%7 else .55):.2f}"/>'
    return body
def mark(x,y,s):
    return f'<use xlink:href="#mark" transform="translate({x} {y}) scale({s}) translate(-256 -256)"/>'
def text(x,y,size,txt,color,weight=400):
    return f'<text x="{x}" y="{y}" text-anchor="middle" fill="{color}" font-family="Inter" font-size="{size}" font-weight="{weight}">{txt}</text>'
icon=render('icon',512,512,ribbons(512,512,1)+mark(256,256,1))
sp.run(['convert',str(icon),'-strip','PNG32:'+str(sys/'icon0.png')],check=True)
pic=render('background',3840,2160,ribbons(3840,2160,3)+mark(2620,929,2.1)+text(2620,1580,175,'netBlocker','#f5fbff',700))
sp.run(['cc','-std=c11','-O2','tools/title/encode.c','-o',out/'encode'],check=True)
raw=sp.check_output(['convert',str(pic),'-depth','8','rgb:-'])
(sys/'pic0.dds').write_bytes(sp.check_output([out/'encode','dds'],input=raw))
