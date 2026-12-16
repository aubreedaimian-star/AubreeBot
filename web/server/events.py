import hashlib
import json

def normalize_events(events,boot_id,received_at):
    result=[]
    for e in events if isinstance(events,list) else []:
        tag=e.get('tag','')
        if tag not in ('TOUCH','ALARM','HEAT','BOT','VOICE','INSIGHT'):continue
        uptime=e.get('t')
        if not isinstance(uptime,(int,float)) or uptime<0:continue
        message=str(e.get('msg',''))[:250]
        fingerprint=json.dumps([boot_id,uptime,tag,message],ensure_ascii=True)
        result.append({'id':'device:'+hashlib.sha256(fingerprint.encode()).hexdigest(),'at':received_at,'kind':'touch' if tag=='TOUCH' else 'device','text':tag+': '+message,'device_uptime_s':uptime,'time_basis':'first received; device uptime retained'})
    return result
