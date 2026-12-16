import config from './playwright.config'
export default {...config,use:{...config.use,baseURL:'http://127.0.0.1:8766'},webServer:{command:'node node_modules/vite/bin/vite.js preview --host 127.0.0.1 --port 8766 --strictPort',url:'http://127.0.0.1:8766'}}
