from datetime import date
from .app import day

# Same footprint contract as src/catalog.ts; independently validate untrusted writes.
ITEMS={'bed-oak':(3,4,1,0),'bed-moss':(3,4,2,1),'desk':(3,2,1,0),'bookshelf':(3,2,1,0),'plant-fern':(2,2,1,0),'plant-flower':(2,2,2,1),'plant-vine':(2,2,3,3),'lamp-amber':(1,2,1,0),'lamp-sage':(1,2,2,1),'rug-rust':(4,3,1,0),'rug-blue':(4,3,2,1),'diary':(1,1,1,0),'thermometer':(1,1,1,0)}
def validate(layout,profile):
    occupied=set();ids=set()
    together=(date.fromisoformat(day())-date.fromisoformat(profile['adopted'])).days+1
    for p in layout:
        if set(p)!= {'id','x','y'} or p['id'] not in ITEMS or p['id'] in ids:return 'Invalid or duplicate furniture'
        ids.add(p['id']);w,h,level,days=ITEMS[p['id']];x,y=p['x'],p['y']
        if type(x)!=int or type(y)!=int or x<2 or y<3 or x+w>18 or y+h>14:return 'Furniture is outside the room'
        if profile['xp']//40+1<level or together<days:return 'Furniture not unlocked yet'
        if p['id'].startswith('rug') or p['id']=='diary':continue
        tiles={(a,b) for a in range(x,x+w) for b in range(y,y+h)}
        if tiles&occupied:return 'Solid furniture overlaps'
        occupied|=tiles
    if (9,12) in occupied:return 'Keep the doorway landing clear'
    seen={(9,12)};queue=[(9,12)]
    for x,y in queue:
        for a,b in [(x+1,y),(x-1,y),(x,y+1),(x,y-1)]:
            if 2<=a<=17 and 3<=b<=13 and (a,b) not in occupied|seen:seen.add((a,b));queue.append((a,b))
    if len(seen)+len(occupied)!=176:return 'Keep walking routes connected'
    return None
