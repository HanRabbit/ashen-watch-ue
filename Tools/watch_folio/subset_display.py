"""Build the small live display face from the pinned SIL-licensed upstream OTF.
Usage: python subset_display.py /path/to/NotoSerifCJKsc-Regular.otf  (fontTools)
Upstream: notofonts/noto-cjk f8d157532fbfaeda587e826d4cd5b21a49186f7c
"""
import hashlib,sys
from pathlib import Path
from fontTools import subset
from fontTools.ttLib import TTFont
r=Path(__file__).resolve().parents[2]; src=Path(sys.argv[1]); assert hashlib.sha256(src.read_bytes()).hexdigest()=='2a2eae2628df83556c54018c41e20fa532c1b862c5256ae8b3f23feb918d12ca'
font=TTFont(src,recalcTimestamp=False)
text=''.join(f.read_text() for folder in ('AshenWatch','AshenSim') for f in (r/'Source'/folder/'Private').glob('*.cpp'))
opt=subset.Options(); opt.name_IDs=['*']; opt.name_languages=['*']; opt.layout_features=['kern','liga']; sub=subset.Subsetter(options=opt)
sub.populate(unicodes={ord(c) for c in text if ord(c)>=32}|set(range(32,127))); sub.subset(font)
for n in font['name'].names:
    v={1:'Watch Register',2:'Regular',3:'WatchRegister-Regular-1',4:'Watch Register Regular',6:'WatchRegister-Regular',16:'Watch Register',17:'Regular'}.get(n.nameID)
    if v: n.string=v.encode(n.getEncoding())
cff=font['CFF '].cff; cff.fontNames=['WatchRegister-Regular']; top=cff.topDictIndex[0]; top.FullName='Watch Register Regular'; top.FamilyName='Watch Register'
font.save(r/'SourceArt/watch_folio/Serif/WatchRegister.otf')
