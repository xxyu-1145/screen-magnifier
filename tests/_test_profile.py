"""Give every standalone app harness its own persistent diagnostic profile.

Import before resolving CONFIG or launching the app. Native crashes cannot
restore a file in finally, so never touch the user's real profile at all.
"""
import os
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROFILE_ROOT = ROOT / "build" / "test-profiles"
PROFILE_ROOT.mkdir(parents=True, exist_ok=True)
APPDATA = Path(tempfile.mkdtemp(prefix="run-", dir=PROFILE_ROOT))
os.environ["APPDATA"] = str(APPDATA)
print(f"Test APPDATA: {APPDATA}", flush=True)
