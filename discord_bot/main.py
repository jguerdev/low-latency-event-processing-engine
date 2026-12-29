"""Discord bot that receives engine messages over TCP and plays shotcalls as
TTS audio in a voice channel using Piper.

Required environment variable:
    DISCORD_BOT_TOKEN

Optional environment variables:
    SHOTCALL_HOST (default 127.0.0.1)
    SHOTCALL_PORT (default 9999)
    SHOTCALL_STALE_GRACE_MS (default 2000)
    SHOTCALL_STATUS_CHANNEL_ID
    SHOTCALL_STATUS_TTS (set to 1 to also speak status updates)

FFmpeg must be installed and on PATH for voice playback.
"""

from __future__ import annotations

import asyncio
import contextlib
import functools
import io
import os
import sys
import wave
from collections.abc import Coroutine
from pathlib import Path

import discord
from discord.ext import commands
from piper_tts import PiperVoice
from piper_tts.download_voices import download_voice

import protocol


def require_env(name: str) -> str:
    """Returns an environment variable or exits with an actionable message."""
    value = os.environ.get(name, "").strip()
    if not value:
        sys.exit(f"Error: {name} is not set. Export it before starting the bot.")
    return value


def int_env(name: str, default: int) -> int:
    """Returns a whole-number environment variable or exits with an actionable message."""
    try:
        return int(os.environ.get(name, "").strip() or default)
    except ValueError:
        sys.exit(f"Error: {name} must be a whole number.")


DISCORD_BOT_TOKEN = require_env("DISCORD_BOT_TOKEN")
HOST = os.environ.get("SHOTCALL_HOST", "127.0.0.1")
PORT = int_env("SHOTCALL_PORT", 9999)
STALE_GRACE_MS = int_env("SHOTCALL_STALE_GRACE_MS", protocol.DEFAULT_GRACE_MS)
STATUS_CHANNEL_ID = int_env("SHOTCALL_STATUS_CHANNEL_ID", 0)
STATUS_TTS = os.environ.get("SHOTCALL_STATUS_TTS", "0") == "1"

intents = discord.Intents.default()
intents.message_content = True
intents.voice_states = True
bot = commands.Bot(command_prefix="!", intents=intents)

VOICES_DIRECTORY = Path(__file__).with_name("voices")
current_voice = "en_US-ljspeech-medium"
tts_queue: asyncio.Queue = asyncio.Queue()
background_tasks: set[asyncio.Task] = set()
last_joined_channel_id = 0


@functools.lru_cache(maxsize=1)
def load_voice(name: str) -> PiperVoice:
    """Loads a voice, downloading it first if it isn't installed."""
    VOICES_DIRECTORY.mkdir(exist_ok=True)
    download_voice(name, VOICES_DIRECTORY)
    return PiperVoice.load(VOICES_DIRECTORY / f"{name}.onnx")


def installed_voices() -> list[str]:
    """Returns the names of the downloaded voices."""
    return sorted(path.stem for path in VOICES_DIRECTORY.glob("*.onnx"))


def generate_audio(text: str) -> bytes:
    """Generates WAV audio for text; runs in a worker thread."""
    audio = io.BytesIO()
    with wave.open(audio, "wb") as wav_file:
        load_voice(current_voice).synthesize_wav(text, wav_file)
    return audio.getvalue()


def active_voice_client() -> discord.VoiceClient | None:
    """Returns the first connected voice client, if any."""
    for voice_client in bot.voice_clients:
        if voice_client.is_connected():
            return voice_client
    return None


async def play_tts(text: str) -> None:
    """Generates and plays one line, waiting for playback to finish."""
    voice_client = active_voice_client()
    if voice_client is None:
        print("Warning: bot is not connected to a voice channel; dropping callout")
        return

    audio = io.BytesIO(await asyncio.to_thread(generate_audio, text))
    finished = asyncio.Event()

    def after_playback(error: Exception | None) -> None:
        bot.loop.call_soon_threadsafe(finished.set)

    voice_client.play(discord.FFmpegPCMAudio(audio, pipe=True), after=after_playback)
    await finished.wait()


async def playback_consumer() -> None:
    """Plays queued shotcalls one at a time."""
    while True:
        message = await tts_queue.get()
        try:
            await play_tts(message["text"])
        except Exception as error:
            print(f"Error: could not speak a callout: {error!r}", file=sys.stderr)


def resolve_status_channel() -> discord.abc.Messageable | None:
    """Returns the configured status channel, or the last joined text channel."""
    return bot.get_channel(STATUS_CHANNEL_ID) or bot.get_channel(last_joined_channel_id)


async def publish_status(text: str) -> None:
    """Sends a status update to the channel, or prints it when unset."""
    channel = resolve_status_channel()
    if channel is None:
        print(f"STATUS {text}")
        return
    await channel.send(text)


def start_task(coroutine: Coroutine) -> None:
    """Runs a coroutine, keeping the reference asyncio needs to not discard it."""
    task = asyncio.create_task(coroutine)
    background_tasks.add(task)
    task.add_done_callback(background_tasks.discard)


def handle_incoming(message: dict) -> None:
    """Queues one fresh message; runs on the bot event loop."""
    if protocol.route(message) == "tts":
        tts_queue.put_nowait(message)
        return
    start_task(publish_status(message["text"]))
    if STATUS_TTS:
        tts_queue.put_nowait(message)


async def receive_messages(reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
    """Handles the newline-framed messages of one engine connection."""
    with contextlib.closing(writer):
        async for line in reader:
            message = protocol.parse_message(line.decode("utf-8", errors="replace"))
            if message and not protocol.is_stale(message, protocol.now_ms(), STALE_GRACE_MS):
                handle_incoming(message)


@bot.event
async def setup_hook() -> None:
    """Loads the voice and starts playback and the engine listener before connecting to Discord."""
    await asyncio.to_thread(load_voice, current_voice)
    start_task(playback_consumer())
    await asyncio.start_server(receive_messages, HOST, PORT)
    print(f"Listening for engine messages on {HOST}:{PORT}")


@bot.event
async def on_ready() -> None:
    print(f"{bot.user} is now running!")
    print(f"Current voice: {current_voice}")
    print(f"Available voices: {', '.join(installed_voices())}")


@bot.command()
async def join(ctx) -> None:
    """Join the voice channel you're in"""
    global last_joined_channel_id
    if ctx.author.voice:
        channel = ctx.author.voice.channel
        await channel.connect()
        last_joined_channel_id = ctx.channel.id
        await ctx.send(f"Joined {channel.name}!")
    else:
        await ctx.send("You need to be in a voice channel!")


@bot.command()
async def leave(ctx) -> None:
    """Leave the voice channel"""
    if ctx.voice_client:
        await ctx.voice_client.disconnect()
        await ctx.send("Left the voice channel!")
    else:
        await ctx.send("I'm not in a voice channel!")


@bot.command()
async def say(ctx, *, text: str) -> None:
    """Make the bot speak text in voice channel"""
    if not ctx.voice_client:
        await ctx.send("I'm not in a voice channel! Use !join first.")
        return

    if len(text) > 500:
        await ctx.send("Text too long! Max 500 characters.")
        return

    await ctx.send(f"Speaking: *{text[:50]}{'...' if len(text) > 50 else ''}*")
    tts_queue.put_nowait({"type": "shotcall", "text": text})


@bot.command()
async def identify(ctx) -> None:
    """List the spells that identify each class"""
    lines = [
        f"**{class_name}**: {', '.join(spells)}"
        for class_name, spells in protocol.IDENTIFY_SPELLS.items()
    ]
    await ctx.send(
        "Class-identifying spells:\n"
        + "\n".join(lines)
        + "\nEnable advanced combat logging (`ADVANCED_LOG_ENABLED,1`) for automatic detection."
    )


@bot.command()
async def voice(ctx, voice_name: str | None = None) -> None:
    """Change the voice. Usage: !voice [voice_name] or !voice to list"""
    global current_voice

    if voice_name is None:
        voices = "\n".join(installed_voices())
        await ctx.send(f"**Current voice:** {current_voice}\n\n**Available voices:**\n{voices}")
    elif voice_name in installed_voices():
        current_voice = voice_name
        await ctx.send(f"Voice changed to: **{current_voice}**")
    else:
        await ctx.send("Invalid voice! Use `!voice` to see available voices.")


if __name__ == "__main__":
    bot.run(DISCORD_BOT_TOKEN)
