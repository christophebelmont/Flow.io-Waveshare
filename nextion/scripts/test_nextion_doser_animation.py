#!/usr/bin/env python3
"""Real injector-bit driven mini-pump animation, RGB565 atlas and touch safety."""
from pathlib import Path
import re
import tomllib
# This check must work before the isolated nxwright Pillow venv exists.
# Real pixels and all ten distinct frames are verified by
# test_nextion_turbine_3d.py after rendering.
import ast
def static_constant(source, name):
    tree=ast.parse(source)
    for node in tree.body:
        if isinstance(node,ast.Assign) and len(node.targets)==1 and isinstance(node.targets[0],ast.Name) and node.targets[0].id==name:
            return ast.literal_eval(node.value)
    raise AssertionError(name)
drawing=(Path(__file__).resolve().parent/'render_nx_dosers.py').read_text(encoding='utf-8')
DOSER_X_LEFT=static_constant(drawing,'DOSER_X_LEFT')
DOSER_X_RIGHT=static_constant(drawing,'DOSER_X_RIGHT')
DOSER_Y=static_constant(drawing,'DOSER_Y')
DOSER_W=static_constant(drawing,'DOSER_W')
DOSER_H=static_constant(drawing,'DOSER_H')
DOSER_FRAMES=static_constant(drawing,'DOSER_FRAMES')
DOSER_ATLAS_Y=static_constant(drawing,'DOSER_ATLAS_Y')
DOSER_ATLAS_H=DOSER_H
DOSER_ATLAS_W=DOSER_W*DOSER_FRAMES*2
assert 'def doser_frame(' in drawing and 'def atlas_x(' in drawing
assert 'Image.Resampling.LANCZOS' in drawing
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'nextion/tests/NX4832K035_011/7.0.0/source'
page=tomllib.loads((SRC/'pages/pageHome.page.toml').read_text(encoding='utf-8'))
source=(SRC/'pages/pageHome.nx').read_text(encoding='utf-8')
obj={i['name']:i for i in page['component']}
assert (DOSER_X_LEFT,DOSER_X_RIGHT,DOSER_Y,DOSER_W,DOSER_H)==(0,420,238,60,58)
assert (DOSER_ATLAS_Y,DOSER_ATLAS_H,DOSER_ATLAS_W,DOSER_FRAMES)==(618,58,600,5)
assert [c['name'] for c in page['component'][-2:]]==['tAirTemp','vaDoseFrame']
assert obj['vaDoseFrame']['val']==0 and obj['tmBlink']['tim']==300
assert (obj['m1']['x'],obj['m1']['y'],obj['m1']['w'],obj['m1']['h'])==(205,122,70,70)
assert (obj['b0']['x'],obj['b0']['y'])==(82,249)
assert (obj['m0']['x'],obj['m0']['y'])==(302,249)
for doser_x in (DOSER_X_LEFT,DOSER_X_RIGHT):
    assert (doser_x+DOSER_W<=obj['b0']['x'] or doser_x>=obj['m0']['x']+obj['m0']['w'])
    assert DOSER_Y>=237 and DOSER_Y+DOSER_H<=320
    # The mini-pumps are now 22px from the unchanged 96x53 buttons.
    assert (obj['b0']['x']-(DOSER_X_LEFT+DOSER_W))>=22
    assert (DOSER_X_RIGHT-(obj['m0']['x']+obj['m0']['w']))>=22

def event(name):
    m=re.search(r'(?ms)^on '+re.escape(name)+r':\n(.*?)(?=^on |\Z)',source)
    assert m, name
    return m.group(1)
load=event('pageHome.load')
post=event('pageHome.loadend')
inject=event('bInjectUpdt.down')
blink=event('tmBlink.timer')
assert 'vis tpHInject,0' in load and 'vis tChlInject,0' in load
assert 'vis tpHInject,0' in inject and 'vis tChlInject,0' in inject
assert 'ref tpHInject' not in post and 'ref tChlInject' not in post
assert 'vaDoseFrame.val=0' in post and 'click bInjectUpdt,1' in post
assert 'vaDoseFrame.val+=1' in blink and 'vaDoseFrame.val%=4' in blink
assert 'click bInjectUpdt,1' in blink
assert 'globals.vaStates.val>>1' in inject and 'globals.vaStates.val>>2' in inject
assert inject.count('sys1=sys1&1')==4
assert 'xpic 0,238,60,58,sys0,618,HomeGaugepic' in inject
assert 'xpic 420,238,60,58,sys0,618,HomeGaugepic' in inject
assert 'sys0+=300' in inject and 'sys0*=60' in inject
assert 'tpHInject.pco=' not in inject and 'tChlInject.pco=' not in inject
assert 'tSWGRunning.pco=Green_Color' in inject and 'ErrorToggle==1' in inject
assert 'printh 23 03 60 09 01' in event('m1.down')

# Bitmap phase distinctness, alpha and geometry are verified on the
# compiled 812x676 atlas by test_nextion_turbine_3d.py (Pillow available).
assert 'for phase in range(DOSER_FRAMES):' in (ROOT/'nextion/scripts/render_nx_home.py').read_text()
assert 'for blade in range(3):' in drawing
assert 'angle=rotor_angle(kind,phase)' in drawing
assert "rotation_sign = -1 if kind=='pH' else 1" in drawing
assert 'def rotor_angle(kind, phase):' in drawing
assert 'angle=0 if phase==0 else (phase-1)*math.pi/6' not in drawing
assert 'def draw_hose(d, path, kind, bright=False):' in drawing
assert 'def hose_curve(kind):' in drawing
assert 'def hose_tile_path(kind, screen_x, screen_y):' in drawing
assert 'draw_hose(d,hose_tile_path(side,screen_x,DOSER_Y),side,bright=bright)' in drawing
assert 'if 1<=phase<=2:' in drawing
assert 'if phase:' not in drawing
# The four phases must travel strictly UPWARD from a mini-pump to its gauge.
pulses=static_constant(drawing,'HOSE_PULSES')
assert len(pulses)==4
assert [p[1] for p in pulses]==[286,250,231,222]
assert [p[0] for p in pulses]==[8,8,18,26]
assert all(pulses[i][1]>pulses[i+1][1] for i in range(3))
assert all(0<=x<60 for x,y in pulses)
assert 'xpic 12,211,32,26,12,164,HomeGaugepic' in inject
assert 'xpic 436,211,32,26,336,164,HomeGaugepic' in inject
assert 'if(vaDoseFrame.val==2)' in inject and 'if(vaDoseFrame.val==3)' in inject
# Phase 1/2 is on the lower sprite, phase 3/4 on the upper native gauge.
for line in ('cirs 18,231,3,65504','cirs 26,222,3,65504',
             'cirs 462,231,3,65136','cirs 454,222,3,65136'):
    assert line in inject,line
assert 'if(vaDoseFrame.val==0)' not in inject
assert 'if(vaDoseFrame.val==1)' not in inject
assert "(*c['flash'],130)" not in drawing
assert '_line(d,path, (151,166,168),5.5)' not in drawing
print('PASS: four 300ms product pulses ascend the new mirrored tube, pump -> gauge')
print('PASS: sprite rectangles fit outside all three footer touch targets')

# Static discharge hoses begin beneath both pump feet and reach the last
# display row; each is same colour as its matching curved injection hose.
home=(ROOT/'nextion/scripts/render_nx_home.py').read_text(encoding='utf-8')
assert "('pH', DOSER_X_LEFT+48),('ORP',DOSER_X_RIGHT+12)" in home
assert 'draw_hose(d,[(x,292),(x,325)],kind)' in home
nodes=static_constant(drawing,'HOSE_NODES')
assert nodes[0:2]==((30,295),(30,299))  # outlet points DOWN
assert nodes[3]==(23,307) and nodes[6]==(8,300)  # one broad rounded U
assert max(y for x,y in nodes)==307
assert all(nodes[i][1]>=nodes[i+1][1] for i in range(4,len(nodes)-1)), "multiple zigzags"
assert nodes[0][0]==30 and nodes[-1]==(35,213), 'hose endpoints changed'
assert sum(1 for x,y in nodes if y==307)==2, 'U bottom must be broad and smooth'
assert all(pulses[i][1]>pulses[i+1][1] for i in range(3)), 'injection running backwards'
# Tube rises along the side without lateral S-bends after the U.
assert all(7<=x<=35 for x,y in nodes)
assert [(x,y) for x,y in nodes[6:10]]==[(8,300),(8,287),(8,263),(8,251)]
assert nodes[-1]==(35,213)
assert 'edge_x=(cx-18)' not in drawing  # remove the old lateral 3rd fitting
assert 'for offset in (-9,9):' in drawing  # exactly 2 underside fittings
assert 'for kind in (\'pH\',\'ORP\'):' in home
print('PASS: smooth U-shaped injection + separate vertical suction (pH x30/48, ORP x450/432)')
print('PASS: only pH rotor direction reversed; ORP original direction retained')
