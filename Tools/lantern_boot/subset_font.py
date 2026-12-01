"""Rebuild the early Slate font from the project's OFL-licensed Watch Register (fontTools)."""
from pathlib import Path
from fontTools import subset
from fontTools.ttLib import TTFont

root = Path(__file__).resolve().parents[2]
font = TTFont(root / 'SourceArt/watch_folio/Serif/WatchRegister.otf', recalcTimestamp=False)
copy = '灰烬守夜ASHEN WATCH正在点亮提灯… 0123456789%'
assert set(map(ord, copy)) <= font.getBestCmap().keys()
sub = subset.Subsetter()
sub.populate(text=copy)
sub.subset(font)
font.save(root / 'Content/Slate/AshBoot/LanternRegister.otf')
