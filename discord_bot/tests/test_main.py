import asyncio
import gc
import weakref
from unittest.mock import Mock

import httpx
import pytest
from discord import voice_client
from elevenlabs.client import ElevenLabs

import main


def test_status_task_survives_garbage_collection(monkeypatch):
    async def scenario():
        pending = []

        async def wait_forever(text):
            future = asyncio.Future()
            pending.append(weakref.ref(future))
            await future

        monkeypatch.setattr(main, "publish_status", wait_forever)
        main.handle_incoming({"type": "party_status", "text": "3/5"})
        await asyncio.sleep(0)
        gc.collect()
        assert pending[0]() is not None

    asyncio.run(scenario())


def test_generate_audio_requests_the_current_voice(monkeypatch):
    requested_paths = []

    def respond(request):
        requested_paths.append(request.url.path)
        return httpx.Response(200, content=b"mp3 data")

    http_client = httpx.Client(transport=httpx.MockTransport(respond))
    monkeypatch.setattr(main, "client", ElevenLabs(api_key="test", httpx_client=http_client))

    assert main.generate_audio("kick DoT soon") == b"mp3 data"
    assert main.VOICES[main.current_voice] in requested_paths[0]


def test_playback_continues_after_a_failed_callout(monkeypatch):
    async def scenario():
        spoken = asyncio.Event()

        async def fail_then_speak(text):
            if text == "fails":
                raise RuntimeError("TTS unavailable")
            spoken.set()

        monkeypatch.setattr(main, "play_tts", fail_then_speak)
        monkeypatch.setattr(main, "tts_queue", asyncio.Queue())
        main.tts_queue.put_nowait({"text": "fails"})
        main.tts_queue.put_nowait({"text": "speaks"})
        consumer = asyncio.create_task(main.playback_consumer())
        await asyncio.wait_for(spoken.wait(), timeout=1)
        consumer.cancel()

    asyncio.run(scenario())


def test_voice_dependencies_are_installed():
    assert voice_client.has_nacl
    assert voice_client.has_dave


def test_receive_messages_joins_split_characters_and_drops_stale_calls(monkeypatch):
    async def scenario():
        received = []
        monkeypatch.setattr(main, "handle_incoming", received.append)
        reader = asyncio.StreamReader()
        connection = asyncio.create_task(main.receive_messages(reader, Mock()))
        frame = '{"type":"party_status","text":"Orçaos"}\n'.encode()
        middle_of_character = frame.index("ç".encode()) + 1

        reader.feed_data(b'{"type":"shotcall","text":"stale","due_ms":0}\n')
        reader.feed_data(frame[:middle_of_character])
        await asyncio.sleep(0)
        reader.feed_data(frame[middle_of_character:])
        reader.feed_eof()
        await connection
        assert [message["text"] for message in received] == ["Orçaos"]

    asyncio.run(scenario())


def test_listener_survives_an_oversized_message(monkeypatch):
    async def scenario():
        received = asyncio.Queue()
        monkeypatch.setattr(main, "handle_incoming", received.put_nowait)
        server = await asyncio.start_server(main.receive_messages, "127.0.0.1", 0)
        address = server.sockets[0].getsockname()

        for frame in (b"x" * 200_000, b'{"type":"party_status","text":"3/5"}\n'):
            _, writer = await asyncio.open_connection(*address)
            writer.write(frame)
            writer.write_eof()

        message = await asyncio.wait_for(received.get(), timeout=1)
        assert message["text"] == "3/5"

    asyncio.run(scenario())


def test_int_env_rejects_text(monkeypatch):
    monkeypatch.setenv("SHOTCALL_PORT", "abc")
    with pytest.raises(SystemExit, match="SHOTCALL_PORT must be a whole number"):
        main.int_env("SHOTCALL_PORT", 9999)
