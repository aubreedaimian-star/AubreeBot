"""One operator-triggered V6 diagnostic. No control channel."""
import asyncio
import re
import subprocess
from fastapi import HTTPException
from pydantic import BaseModel, ConfigDict, Field

class Port(BaseModel):
    model_config=ConfigDict(extra='forbid')
    port:str=Field(pattern=r'^COM[1-9][0-9]{0,2}$')

SCRIPT=r"""
$ErrorActionPreference='Stop'
$p=[System.IO.Ports.SerialPort]::new('PORT_NAME',115200,'None',8,'One')
$p.DtrEnable=$false
$p.RtsEnable=$false
$p.WriteTimeout=800
try {
 $p.Open()
 Start-Sleep -Milliseconds 350
 $p.WriteLine('status')
 Start-Sleep -Milliseconds 850
 $v=$p.ReadExisting()
 if($v -match '\[STATUS\] Companion companion-v6'){
   $p.WriteLine('node')
   Start-Sleep -Milliseconds 550
   $v+=$p.ReadExisting()
 }
 $v -split "`n" | Where-Object {$_ -match '^\[STATUS\] (Companion|OLED|Wi-Fi)|^\[NODE\] reachable='}
} finally {$p.Dispose()}
"""

def parse(text):
    board=re.search(r'\[STATUS\] Companion companion-v6[\d.]*\s+state=(\w+) face=(\w+)',text)
    if not board:raise HTTPException(409,'No V6 robot reply. Check the selected COM port.')
    env=re.search(r'SHT3X OK (-?[\d.]+) C ([\d.]+) %RH \(age (\d+)s\)',text)
    node=re.search(r'\[NODE\] reachable=(\d) age=(never|\d+)',text)
    ip=re.search(r'Wi-Fi connected ([\d.]+)',text)
    fresh=env and int(env[3])<=120
    return dict(state=board[1],face=board[2],robot=ip[1] if ip else None,
        temperature=float(env[1]) if fresh else None,humidity=float(env[2]) if fresh else None,
        node='Online' if node and node[1]=='1' and node[2].isdigit() and int(node[2])<=20
        else 'Cannot resolve NODE_HOST' if 'cannot resolve NODE_HOST' in text else 'Unknown')

async def read(port:Port):
    try:
        result=await asyncio.to_thread(subprocess.run,
            ['powershell.exe','-NoProfile','-NonInteractive','-Command',SCRIPT.replace('PORT_NAME',port.port)],
            capture_output=True,timeout=7,creationflags=subprocess.CREATE_NO_WINDOW)
    except (OSError,subprocess.TimeoutExpired,AttributeError):
        raise HTTPException(409,'Windows USB reading unavailable.')
    if result.returncode:raise HTTPException(409,'Check the port and close its serial monitor.')
    return parse(result.stdout.decode('ascii',errors='replace'))

