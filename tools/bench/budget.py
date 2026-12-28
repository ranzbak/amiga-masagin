#!/usr/bin/env python3
"""budget.py DAT: the clocks that a picture takes, worked out from what build/host counts in it, against what bench.sh measured. tools/counts.py
   makes pictures a second of it for each scene; docs/bench.md says where the costs come from"""
import csv, os, subprocess, sys
import numpy as np
HZ, SCENE, COPY = 113.44e6, 64 * 60 / 130, 1.8e6       # COPY: a picture of 640x360 to the card
NAMES = 'flutepart bellydub mysticdub stallingangle sidrevival betterland sugarfairy itsallright eternalhappiness turbulences aurevoir readysteadygo evolution alienvisit showdown credits'.split()
COST = {}
MEASURED = {}

def count(dat, *how):
    """what the pictures of the demo ask of the renderer, one each 0.5 s"""
    out = subprocess.run([os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../build/host'), *how, dat, 'count'], check=True, capture_output=True, text=True).stdout
    return [{k: float(v) for k, v in r.items()} for r in csv.DictReader(out.splitlines())]
def clocks(r, size=1.):
    return sum(c * r[k] for k, c in COST.items() if k != 'clear') + COST['clear'] * size
