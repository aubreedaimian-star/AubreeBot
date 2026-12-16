import {readdir,readFile,writeFile} from 'node:fs/promises';
import {join,relative} from 'node:path';
import {createHash} from 'node:crypto';
import {fileURLToPath} from 'node:url';
const root=fileURLToPath(new URL('../dist/',import.meta.url));
async function files(dir){const out=[];for(const entry of await readdir(dir,{withFileTypes:true})){const path=join(dir,entry.name);if(entry.isDirectory())out.push(...await files(path));else if(entry.name!=='sw.js')out.push(path);}return out;}
const paths=(await files(root)).sort(),hash=createHash('sha256');
for(const path of paths)hash.update(await readFile(path));
const urls=paths.map(p=>'/'+relative(root,p).replaceAll('\\','/'));urls.push('/');
const template=await readFile(new URL('../public/sw.js',import.meta.url),'utf8');
await writeFile(join(root,'sw.js'),template.replace("const CACHE='aubreebot-static-v1';",`const CACHE='aubreebot-static-${hash.digest('hex').slice(0,12)}';`).replace('const PRECACHE=[];',`const PRECACHE=${JSON.stringify(urls)};`));
console.log(`Precached ${urls.length} shell, bundle and art URLs.`);
