"""Local, read-only V6 monitor. Never sends a command to a device."""
import getpass
import ipaddress
import os
import socket
import threading
import webbrowser
import uvicorn
from fastapi.responses import JSONResponse
from server.app import create_app

def target(value):
    addr = ipaddress.IPv4Address(value)
    if not any(addr in ipaddress.ip_network(block) for block in ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16')):
        raise ValueError('Use the local IPv4 Dashboard IP shown by the robot.')
    return 'http://' + str(addr)

def monitor(origin, db=None, transport=None):
    os.environ['APP_ORIGINS']='http://127.0.0.1:8767'
    app=create_app(db_path=db or 'data/live-monitor.sqlite',robot_url=origin,allow_heating=False,transport=transport)
    @app.middleware('http')
    async def readonly(request,call_next):
        if request.method not in ('GET','HEAD'):
            return JSONResponse({'detail':'Read-only monitor. Device commands are disabled.'},status_code=403)
        return await call_next(request)
    return app

if __name__=='__main__':
    try:
        guess=socket.gethostbyname('companion-robot.local')
        print('Possible robot address:',guess,'- verify against Dashboard IP.')
    except OSError:
        print('Automatic discovery unavailable. Use Dashboard IP from the robot serial monitor.')
    origin=target(input('Robot Dashboard IP (IPv4 only): ').strip())
    os.environ['ROBOT_WEB_PASSWORD']=getpass.getpass('Robot WEB_PASSWORD (hidden, Enter if read-only firmware): ')
    app=monitor(origin)
    print('Read-only live monitor: http://127.0.0.1:8767/   Stop with Ctrl+C.')
    threading.Timer(1,webbrowser.open,args=['http://127.0.0.1:8767/']).start()
    uvicorn.run(app,host='127.0.0.1',port=8767,access_log=False)

