"""Rebuild the bike. The disc and suits come from the host's tools/ion.py."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from parts import Library
from ion import equipment

lib=Library()
equipment(Path(sys.argv[1])/'Assets/MiniGames/Ultimatron/Resources','Bike',lib)
lib.save(Path(__file__).parent/'assets/ion.glb')
