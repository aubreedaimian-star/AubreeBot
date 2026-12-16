import {defineConfig} from '@playwright/test';
export default defineConfig({testDir:'./e2e',timeout:40000,workers:1,use:{baseURL:'http://127.0.0.1:8765',headless:true,viewport:{width:1280,height:800}},reporter:[['list']],outputDir:'test-results'});
