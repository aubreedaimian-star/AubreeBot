"""Only the V6 robot is a pairing target."""
import ipaddress
import httpx
from fastapi import HTTPException
from pydantic import BaseModel, SecretStr, ConfigDict

class Pair(BaseModel):
    model_config=ConfigDict(extra='forbid')
    robot:str
    password:SecretStr
    supervised:bool=False

def origin(value):
    try:
        ip=ipaddress.IPv4Address(value.strip())
        if any(ip in ipaddress.ip_network(c) for c in ('192.168.0.0/16','10.0.0.0/8','172.16.0.0/12')):
            return 'http://'+str(ip)
    except ValueError:
        pass
    raise HTTPException(422,'Enter the local IPv4 address printed by the device.')

def failure(err):
    if isinstance(err,httpx.HTTPStatusError):
        return 'Check credentials' if err.response.status_code in (401,403) else 'HTTP '+str(err.response.status_code)
    if isinstance(err,httpx.HTTPError):return 'Unreachable'
    return 'Unexpected response'

async def probe(client,body):
    robot=origin(body.robot)
    password=body.password.get_secret_value()
    if len(password)<8:raise HTTPException(422,'Check WEB_PASSWORD.')
    auth=httpx.BasicAuth('companion',password)
    try:
        res=await client.get(robot+'/api/status',auth=auth,timeout=4)
        res.raise_for_status()
        data=res.json()
        validate(data)
        return robot,auth,data
    except (httpx.HTTPError,ValueError,AttributeError,TypeError) as err:
        raise HTTPException(409,'Robot · '+failure(err)) from None

def validate(data):
    if not isinstance(data,dict) or not all(isinstance(data.get(k),dict) for k in ('environment','node','heating')):
        raise ValueError('Unexpected robot status')
