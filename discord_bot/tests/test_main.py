import asyncio
import gc
import weakref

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
