"""Retain the tested Day pitch, oriented plane intersections and contact perimeter logic."""
from pathlib import Path
import sys
sys.dont_write_bytecode=True
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'docs/pre_editor/static_lighting_visibility'))
import common
out=Path(sys.argv[sys.argv.index('--')+1])
common.L=root/'logs/pre_editor/cinematic-day'
assert out.parent==common.L and (common.L/'dgeo/admitted.json').is_file()
import mesh,facets
scene='Sponza Day Cinematic'
mesh.process(scene,'panels','d','perimeter',6.,.08)
facets.build(scene,'facets','d',6.,.08)
