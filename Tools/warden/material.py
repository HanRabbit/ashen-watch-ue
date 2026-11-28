"""Entrypoint retained for the wardrobe rebuild documented in VEILED-WARDEN.md."""
from pathlib import Path
import runpy
runpy.run_path(str(Path(__file__).resolve().parents[1]/'textile_finish/material.py'),run_name='__main__')
