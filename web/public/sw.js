const CACHE='aubreebot-static-v1';
const PRECACHE=[];
self.addEventListener('install',event=>event.waitUntil(caches.open(CACHE).then(cache=>cache.addAll(PRECACHE)).then(()=>self.skipWaiting())));
self.addEventListener('activate',event=>event.waitUntil(caches.keys().then(keys=>Promise.all(keys.filter(k=>k.startsWith('aubreebot-static-')&&k!==CACHE).map(k=>caches.delete(k)))).then(()=>self.clients.claim())));
self.addEventListener('fetch',event=>{
 const url=new URL(event.request.url);
 if(event.request.method!=='GET'||url.origin!==self.location.origin||url.pathname.startsWith('/api')||url.pathname.startsWith('/ws'))return;
 if(event.request.mode==='navigate'){event.respondWith(fetch(event.request).catch(()=>caches.match('/',{cacheName:CACHE,ignoreVary:true})));return;}
 if(PRECACHE.includes(url.pathname)||url.pathname.startsWith('/art/')||url.pathname.startsWith('/oled/')||url.pathname.startsWith('/assets/')||url.pathname==='/manifest.webmanifest')event.respondWith(caches.match(event.request,{cacheName:CACHE,ignoreVary:true}).then(cached=>cached||fetch(event.request).then(response=>{if(response.ok){const copy=response.clone();caches.open(CACHE).then(cache=>cache.put(event.request,copy));}return response;})));
});

