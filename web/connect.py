"""Start the private local pairing service. No devices are contacted until the operator connects."""
import os,sys,threading,webbrowser,urllib.request,json
from pathlib import Path
import uvicorn
from server.app import create_app
URL='http://127.0.0.1:8770'
if __name__=='__main__':
    os.chdir(Path(__file__).resolve().parent)
    os.environ['APP_ORIGINS']=URL
    os.environ.pop('ROBOT_URL',None)
    try:
        with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(URL+'/api/v1/robot/status',timeout=1) as r:
            if json.load(r).get('gateway'):
                if '--no-browser' not in sys.argv:webbrowser.open(URL)
                sys.exit(0)
    except (OSError,ValueError):pass
    app=create_app('data/paired.sqlite',pairing=True)
    print('Open '+URL+' · Stop this service with Ctrl+C to forget the connection.',flush=True)
    if '--no-browser' not in sys.argv:threading.Timer(1,webbrowser.open,args=[URL]).start()
    uvicorn.run(app,host='127.0.0.1',port=8770,access_log=False)

