import pytest
from fastapi import HTTPException
from .usb import parse,Port
def test_serial():
    s='[STATUS] Companion companion-v6.0.0  state=IDLE face=idle\n[STATUS] OLED OK | audio OK | SHT3X OK 24.84 C 50.2 %RH (age 1s)\n[STATUS] Wi-Fi connected 172.20.10.3 | time synced\n[NODE] reachable=0 age=never pending=0 lastPressHttp=0 detail=cannot resolve NODE_HOST'
    assert parse(s)==dict(state='IDLE',face='idle',temperature=24.84,humidity=50.2,robot='172.20.10.3',node='Cannot resolve NODE_HOST')
    assert parse(s.replace('age 1s','age 150s'))['temperature'] is None
    with pytest.raises(HTTPException):parse('no board')
    with pytest.raises(ValueError):Port(port='COM6;exit')

