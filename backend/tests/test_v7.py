import pytest
from app.robot_bridge import RobotBridge, summarize_status

@pytest.mark.asyncio
async def test_node_request_not_confirmation():
    bridge = RobotBridge(None, None)
    calls = []
    async def request(*args):
        calls.append(args)
        return 202, {"success": True, "transport": "node"}
    bridge._call = request
    result = await bridge.request_heating({"confirmed": True})
    assert not result["executed"] and result["status"] == "requested"
    assert len(calls) == 1

def test_stale_node_and_locked_alarm():
    msg = summarize_status({"alarm":{"locked":True, "ringing":True},
        "node":{"configured":True, "reachable":False, "radiator_c":29},
        "insight":{"heater_check":{"verdict":"confirmed"}}})
    assert "29" not in msg and "unknown" in msg and "Catch Me" in msg
