"""Compile the bundled Inter outlines into a small, target-independent edge table."""
from pathlib import Path
from math import ceil, sqrt, hypot
from fontTools.ttLib import TTFont
from fontTools.pens.basePen import BasePen

edges = []
faces = []
class Outline(BasePen):
    def _moveTo(self, point):
        self.start = self.last = point

    def _lineTo(self, point):
        a,b = self.last
        x,y = point
        if b != y:
            edges.append((a,-b,x,-y))
        self.last = point

    def _closePath(self):
        self._lineTo(self.start)

    def _qCurveToOne(self, control, end):
        a,b = self.last
        x,y = control
        u,v = end
        # Max quadratic deviation per segment is |P0 - 2*P1 + P2| / (4*n*n).
        n = max(1, ceil(sqrt(hypot(a-2*x+u,b-2*y+v)/4)))
        for i in range(1,n+1):
            t = i/n
            s = 1-t
            self._lineTo((s*s*a+2*s*t*x+t*t*u,s*s*b+2*s*t*y+t*t*v))

for name in ['Inter_400Regular.ttf','Inter_700Bold.ttf']:
    font = TTFont('fonts/'+name)
    glyphs = font.getGlyphSet()
    cmap = font.getBestCmap()
    face = []
    for code in range(32,127):
        glyph = glyphs[cmap[code]]
        start = len(edges)
        glyph.draw(Outline(glyphs))
        face.append((start,len(edges)-start,glyph.width,font['head'].unitsPerEm))
    faces.append(face)
path=Path('build/type.h')
path.parent.mkdir(exist_ok=True)
with path.with_suffix('.tmp').open('w') as f:
    print('#define NB_MAX_EDGES',max(g[1] for face in faces for g in face),file=f)
    print('static const struct Outline { int first,count,advance,em; } outlines[2][95]={',file=f)
    for face in faces:
        print('{',file=f)
        for g in face:
            print('{%d,%d,%d,%d},'%g,file=f)
        print('},',file=f)
    print('};\nstatic const struct Edge { float x,y,u,v; } edges[]={',file=f)
    for e in edges:
        print('{%.3f,%.3f,%.3f,%.3f},'%e,file=f)
    print('};',file=f)
path.with_suffix('.tmp').replace(path)
