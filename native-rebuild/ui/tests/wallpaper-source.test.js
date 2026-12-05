import test from "node:test";
import assert from "node:assert/strict";
import {initialState, reduce} from "../state.js";
import {library} from "../pages.js";
import {wallpaperCollection, wallpaperSourceItems, wallpaperSourceDisplay, WALLPAPER_SOURCES} from "../wallpapers.js";
import {setLanguage} from "../localization.js";
import {validHostMessage} from "../bridge.js";

const hostMessage = (fields = {}) => ({
  version:1,type:"wallpaper-state",revision:0,status:"idle",error:"",loadStatus:"fresh",playerAvailable:true,
  catalogStatus:"ready",catalogError:"",catalog:[],library:[],
  displays:[{id:"18446744073709551615",name:"主显示器",width:1920,height:1080,primary:true,wallpaperId:"",
    state:"stopped",autoPaused:false,fit:"cover",volume:0,error:""}],
  download:{id:"",status:"idle",received:0,total:0,error:""},pauseFullscreen:false,...fields,
});

const weItem = (fields = {}) => ({
  id:"we-2105",title:"Pixel Town",kind:"scene",thumbnail:"",url:"",bytes:1024,playable:false,...fields,
});

test("the engine index is accepted only in the two known groups", () => {
  const ok = hostMessage({external:{weLocal:[weItem()],weWorkshop:[weItem({id:"we-2106",kind:"video",playable:true})]}});
  assert.equal(validHostMessage(ok),true);
  assert.equal(validHostMessage(hostMessage()),true, "absent external is valid");
  for (const fields of [
    {external:[]},
    {external:{steam:[weItem()]}},
    {external:{weLocal:{}}},
    {external:{weLocal:[weItem({kind:"svg"})]}},
    {external:{weLocal:[weItem({playable:"yes"})]}},
    {external:{weLocal:[weItem({bytes:-1})]}},
    {external:{weLocal:[weItem({id:"../escape"})]}},
    {external:{weLocal:[weItem({thumbnail:"https://evil.example/x.jpg"})]}},
    {external:{weLocal:[weItem({extra:true})]}},
    {external:{weLocal:[weItem(),weItem()]}},
  ]) assert.equal(validHostMessage(hostMessage(fields)),false,JSON.stringify(fields));
});

test("a state update without the index keeps the last scanned groups", () => {
  const first = reduce(initialState(),{type:"host",message:hostMessage({
    catalog:[],library:[],
    external:{weLocal:[],weWorkshop:[weItem(),weItem({id:"we-2106",kind:"video",playable:true})]},
  })});
  assert.equal(first.wallpaper.external.weWorkshop.length,2);
  const second = reduce(first,{type:"host",message:hostMessage({revision:1})});
  assert.equal(second.wallpaper.external.weWorkshop.length,2,"index survives a message that omits it");
  assert.equal(second.wallpaper.external.weLocal.length,0);
});

test("scene entries from the index reach the grid with their own label", () => {
  setLanguage("zh-CN");
  const state = reduce(initialState(),{type:"host",message:hostMessage({
    catalog:[],library:[],
    external:{weLocal:[],weWorkshop:[weItem({id:"we-2105",title:"Pixel Town",kind:"scene",playable:false})]},
  })});
  const viewing = reduce(state,{type:"navigate",view:"wallpaperLocal"});
  const grouped = reduce(viewing,{type:"wallpaper-source",source:"weWorkshop"});
  const html = library(grouped);
  assert.match(html,/data-wallpaper-id="we-2105"/);
  assert.match(html,/场景壁纸/);
  assert.match(html,/data-wallpaper-group="weWorkshop"/,"engine cards switch through the engine");
  assert.doesNotMatch(html,/data-wallpaper-action="import"/);
});

test("cards from the owned library stay on Lume's own apply path", () => {
  setLanguage("zh-CN");
  const html = library(browsing({}, [entry("custom-1", "Neon Rain")]));
  assert.match(html, /data-wallpaper-id="custom-1"/);
  assert.doesNotMatch(html, /data-wallpaper-group/, "lume cards never carry an engine marker");
});


const entry = (id, title, kind = "video") => ({
  id, title, kind, thumbnail: "", url: `https://lume-wallpaper.local/${id}.mp4`,
  bytes: 1024, missing: false, width: 1920, height: 1080,
});

const browsing = (patch = {}, libraryItems = []) => {
  const base = initialState();
  const seeded = {
    ...base, view: "wallpaperLocal",
    wallpaper: {...base.wallpaper, library: libraryItems, ...patch},
  };
  return reduce(seeded, {type: "navigate", view: "wallpaperLocal"});
};

test("the local view starts on the library Lume renders itself", () => {
  setLanguage("zh-CN");
  const state = browsing();
  assert.equal(state.wallpaperSource, "lume");
  assert.deepEqual(WALLPAPER_SOURCES, ["lume", "weLocal", "weWorkshop"]);
  assert.equal(wallpaperSourceDisplay("lume"), "我的壁纸库");
  assert.equal(wallpaperSourceDisplay("weWorkshop"), "WE · 创意工坊");
});

test("the toolbar offers all three sources and keeps the type filter beside it", () => {
  setLanguage("zh-CN");
  const html = library(browsing());
  assert.match(html, /data-wallpaper-select="wallpaper-source"/);
  assert.match(html, /data-wallpaper-option="wallpaper-source" data-value="lume"/);
  assert.match(html, /data-wallpaper-option="wallpaper-source" data-value="weLocal"/);
  assert.match(html, /data-wallpaper-option="wallpaper-source" data-value="weWorkshop"/);
  assert.match(html, /data-wallpaper-select="wallpaper-kind"/);
});

test("switching the source keeps the type filter but resets pagination", () => {
  let state = browsing();
  state = reduce(state, {type: "wallpaper-page", page: 3});
  state = reduce(state, {type: "wallpaper-filter", kind: "image"});
  const next = reduce(state, {type: "wallpaper-source", source: "weWorkshop"});
  assert.equal(next.wallpaperSource, "weWorkshop");
  assert.equal(next.wallpaperBrowse.local.kind, "image");
  assert.equal(next.wallpaperBrowse.local.page, 1);
});

test("an unknown source is ignored instead of pointing the page at nothing", () => {
  const state = browsing();
  assert.equal(reduce(state, {type: "wallpaper-source", source: "steam"}).wallpaperSource, "lume");
  assert.equal(reduce(state, {type: "wallpaper-source"}).wallpaperSource, "lume");
});

test("a Wallpaper Engine group reads its own collection and never offers import", () => {
  setLanguage("zh-CN");
  const state = reduce(browsing(), {type: "wallpaper-source", source: "weLocal"});
  assert.deepEqual(wallpaperSourceItems(state), []);
  assert.equal(wallpaperCollection(state).group, "weLocal");
  const html = library(state);
  assert.match(html, /该来源暂无壁纸/);
  assert.doesNotMatch(html, /data-wallpaper-action="import"/);
  assert.doesNotMatch(html, /data-wallpaper-drop-zone/);
  assert.doesNotMatch(html, /尚未添加壁纸/);
});

test("scanned Wallpaper Engine entries render as local cards of that group", () => {
  setLanguage("zh-CN");
  const we = [entry("we-2105", "Pixel Town", "scene"), entry("we-2106", "Lofi Desk")];
  const base = browsing({external: {weLocal: we, weWorkshop: []}});
  const state = reduce(base, {type: "wallpaper-source", source: "weLocal"});
  const collection = wallpaperCollection(state);
  assert.equal(collection.total, 2);
  const html = library(state);
  assert.match(html, /data-wallpaper-id="we-2105" data-wallpaper-source="local"/);
  assert.match(html, /Pixel Town/);
  assert.match(html, /场景/);
});

test("the owned library still behaves exactly as before on the lume group", () => {
  setLanguage("zh-CN");
  const html = library(browsing({}, [entry("custom-1", "Neon Rain")]));
  assert.match(html, /data-wallpaper-action="import"/);
  assert.match(html, /data-wallpaper-drop-zone="local"/);
  assert.match(html, /data-wallpaper-id="custom-1" data-wallpaper-source="local"/);
});
