#!/usr/bin/env python3
"""GrainBox — writes the four presets (guide §5 "Presets") into presets/, as sessions of the app without samples.

Usage: scripts/make-presets.py        The values are the parameters' own (seconds, Hz, rate...): the script turns them into
box positions with the same ranges as kParamSpecs in plugin/Source/dsp/GrainEngine.h. The plugin tests check that GrainBox
writes each file back unchanged and that its output stays under 0 dBFS.
SPDX-License-Identifier: GPL-3.0-or-later
"""
import json, math, pathlib
OUT = pathlib.Path(__file__).resolve().parent.parent / "presets"
S={'Dur':(.01,1.5,1),'TrigRate':(1,60,1),'Rate':(-2,2,0),'Centre':(0,1,0),'Pan':(.01,1,0),'Amp':(0,.9,0),'CRW':(0,.4,0),'CRF':(0,10,0),'DRW':(0,.4,0),'DRF':(0,10,0),'RRW':(0,.3,0),'RRF':(0,10,0),'Rev':(0,.3,0),'CD':(.01,6,0),'CDec':(.01,10,0),'AD':(.01,10,0),'ADec':(.01,20,0)}
def n(p,v):
    a,b,e=S[p]; return round(math.log(v/a)/math.log(b/a) if e else (v-a)/(b-a),4)
B=[("Orange",'Dur','TrigRate'),("Pale orange",'DRW','DRF'),("Red",None,'Rate'),("Pale red",'RRW','RRF'),("Blue",'Centre',None),("Pale blue",'CRW','CRF'),("Yellow",'Pan','Amp'),("Green",None,'Rev'),("Violet",'CD','CDec'),("Teal",'AD','ADec')]
FREE={"Red":(.33,.40),"Blue":(.2,.2),"Green":(.5,.5)}
def space(i,on=True,clip=(0,1),grid='off',scale='minpenta',**k):
    bx=[]
    for name,x,y in B:
        f=FREE.get(name,(0,0))[i]
        bx.append({"name":name,"x":n(x,k[x]) if x else f,"y":n(y,k[y]) if y else f})
    return {"name":"AB"[i],"on":on,"clip":{"start":float(clip[0]),"end":float(clip[1])},"boxes":bx,"backgroundColor":["#ffffff","#e2e8f0"][i],"pitchGrid":grid,"scale":scale}
def preset(name,a,b,active="A"):
    d={"app":"GrainBox","version":1,"savedAt":"2026-12-25T21:00:00.000Z","spaces":[space(0,**a),space(1,**b)],"activeSpace":active,"guides":True,"grainMarks":True,"masterVol":0.0,"limiter":True}
    (OUT / f"{name}.json").write_text (json.dumps (d, indent=2) + "\n")
preset("1 Calm",
 dict(Dur=1.2,TrigRate=2.5,Rate=0.5,Centre=.35,Pan=.6,Amp=.30,CRW=.25,CRF=.3,DRW=.2,DRF=.5,RRW=0,RRF=1,Rev=.10,CD=1.5,CDec=4,AD=1.5,ADec=3,grid='scale'),
 dict(Dur=.9,TrigRate=1.2,Rate=1,Centre=.65,Pan=.8,Amp=.20,CRW=.3,CRF=.2,DRW=.2,DRF=.3,RRW=.25,RRF=.4,Rev=.14,CD=2,CDec=5,AD=2,ADec=4,grid='scale'))
preset("2 Rhythm",
 dict(Dur=.07,TrigRate=8,Rate=1,Centre=.15,Pan=.25,Amp=.47,CRW=.12,CRF=2,DRW=0,DRF=3.5,RRW=0,RRF=1.8,Rev=.01,CD=.5,CDec=.3,AD=.5,ADec=.3),
 dict(Dur=.16,TrigRate=3,Rate=.5,Centre=.05,Pan=.05,Amp=.60,CRW=0,CRF=5,DRW=0,DRF=3.5,RRW=0,RRF=1.8,Rev=.015,CD=.5,CDec=.4,AD=.5,ADec=.4))
preset("3 Melody",
 dict(Dur=.38,TrigRate=4,Rate=1.1,Centre=.2,Pan=.4,Amp=.42,CRW=0,CRF=3.2,DRW=0,DRF=5.2,RRW=.3,RRF=4,Rev=.03,CD=1,CDec=2,AD=1,ADec=1.5,grid='scale'),
 dict(Dur=1.0,TrigRate=1,Rate=.5,Centre=.2,Pan=.15,Amp=.40,CRW=0,CRF=3.2,DRW=0,DRF=5.2,RRW=.2,RRF=1,Rev=.03,CD=1,CDec=2,AD=1,ADec=1.5,grid='scale'))
preset("4 Extreme",
 dict(Dur=.05,TrigRate=60,Rate=1.7,Centre=.5,Pan=1,Amp=.155,CRW=.4,CRF=9.6,DRW=.35,DRF=8.8,RRW=.27,RRF=7.9,Rev=.022,CD=.05,CDec=8,AD=.03,ADec=12,grid='harmonic'),
 dict(Dur=.35,TrigRate=45,Rate=-.4,Centre=.5,Pan=1,Amp=.065,CRW=.4,CRF=7,DRW=.3,DRF=9,RRW=.3,RRF=8,Rev=.03,CD=5.5,CDec=9,AD=9,ADec=15,grid='harmonic'))
