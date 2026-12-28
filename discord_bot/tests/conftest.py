"""Lets tests import the bot modules without real credentials."""

import os
import sys
from pathlib import Path

os.environ.setdefault("DISCORD_BOT_TOKEN", "test")
os.environ.setdefault("ELEVENLABS_API_KEY", "test")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
