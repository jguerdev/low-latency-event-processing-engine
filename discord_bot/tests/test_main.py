import asyncio
import gc
import weakref

import httpx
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
