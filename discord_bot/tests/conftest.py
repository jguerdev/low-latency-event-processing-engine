import os
import sys
from pathlib import Path

os.environ.setdefault("DISCORD_BOT_TOKEN", "test")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
