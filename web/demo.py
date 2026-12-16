"""Standalone exhibition server. No device clients, credentials or command routes."""
from http.server import SimpleHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from functools import partial
import webbrowser,threading
if __name__=='__main__':
    root=Path(__file__).resolve().parent/'dist'
    assert (root/'index.html').is_file()
    url='http://127.0.0.1:8765/?demo'
    print(url,flush=True)
    try:
        with ThreadingHTTPServer(('127.0.0.1',8765),partial(SimpleHTTPRequestHandler,directory=str(root))) as server:
            threading.Timer(.5,webbrowser.open,args=[url]).start()
            server.serve_forever()
    except OSError as err:
        print('Port unavailable. Check the existing server.',err)
        if getattr(err,'winerror',0)==10048:webbrowser.open(url)

