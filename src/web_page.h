#pragma once
#include <Arduino.h>

// 手机端网页：聊天 / 学习（背单词） / 设置
// 全部内联，手机连上机器人热点后无需外网也能打开。
static const char INDEX_HTML[] PROGMEM = R"PAGE(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#ffffff">
<title>小眠</title>
<style>
:root{
  --bg:#ffffff; --text:#111111; --dim:#777777; --line:#dddddd;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
[hidden]{display:none!important}
html,body{height:100%}
body{
  margin:0;color:var(--text);background:var(--bg);
  font-family:"汉仪空山楷","HYQingKai","Source Han Serif SC","Noto Serif CJK SC","Noto Serif SC","Songti SC","STSong","SimSun",serif;
  -webkit-font-smoothing:antialiased;
}
.app{max-width:560px;margin:0 auto;min-height:100dvh;display:flex;flex-direction:column;padding-bottom:calc(70px + env(safe-area-inset-bottom))}
header{
  position:sticky;top:0;z-index:20;display:flex;align-items:center;justify-content:space-between;
  gap:10px;padding:16px 18px 12px;background:#fff;border-bottom:1px solid var(--line)
}
.bot{display:flex;align-items:baseline;gap:10px;min-width:0}
h1{font-size:18px;margin:0;font-weight:600;letter-spacing:.08em}
#net{font-size:12px;color:var(--dim);margin:0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.dot{width:7px;height:7px;border-radius:50%;background:#bbbbbb;display:inline-block;margin-right:6px;vertical-align:1px}
.dot.on{background:#111111}
main{flex:1;display:flex;flex-direction:column}
.tab{display:none;flex:1;padding:14px 18px 0;flex-direction:column;min-height:0}
.tab.active{display:flex}
#tab-chat{justify-content:flex-start}
.chat-locked{
  font-size:12.5px;color:#666;line-height:1.75;padding:0 0 12px;margin:0 0 8px;
  border-bottom:1px solid var(--line)
}
#chatLog{flex:1;overflow-y:auto;padding:2px 0 10px;display:flex;flex-direction:column;gap:8px}
.msg.user{
  align-self:flex-end;max-width:84%;border:1px solid var(--line);background:#fff;
  padding:9px 11px;font-size:15px;line-height:1.55;white-space:pre-wrap;overflow-wrap:anywhere
}
#tab-study{overflow-y:auto;padding-bottom:28px}
#tab-settings{overflow-y:auto;padding-bottom:24px}
.composer{
  position:sticky;bottom:0;z-index:21;width:100%;display:flex;gap:8px;
  padding:10px 0 12px;background:#fff;border-top:1px solid var(--line)
}
.composer input{
  flex:1;min-width:0;border:1px solid #111111;background:#fff;color:#111111;
  border-radius:0;padding:11px 12px;font-size:16px;outline:none;font-family:inherit
}
.composer input:focus{border-color:#111111}
.composer input:disabled{color:#999;border-color:var(--line)}
.composer button{
  border:1px solid #111111;border-radius:0;padding:0 17px;font-size:14px;font-weight:600;
  color:#111111;background:#fff;font-family:inherit
}
.composer button:active{background:#111111;color:#fff}
.composer button:disabled{opacity:.35}
nav{
  position:fixed;bottom:0;left:50%;transform:translateX(-50%);z-index:25;
  width:min(560px,100%);display:flex;background:#fff;border-top:1px solid var(--line);
  padding-bottom:env(safe-area-inset-bottom)
}
.tabbtn{
  flex:1;border:0;background:transparent;color:#888888;padding:15px 0 14px;font-size:14px;
  font-family:inherit;letter-spacing:.08em;position:relative
}
.tabbtn.active{color:#111111;font-weight:600}
.tabbtn.active::after{
  content:"";position:absolute;left:50%;bottom:8px;width:18px;height:1px;
  background:#111111;transform:translateX(-50%)
}
.card{background:#fff;border:1px solid var(--line);border-radius:0;padding:15px;margin-bottom:13px}
.card h2{font-size:14px;margin:0 0 12px;color:#111111;font-weight:600;display:flex;justify-content:space-between;align-items:baseline}
label{display:block;font-size:12.5px;color:#555555;margin:11px 0 6px}
label input{
  display:block;width:100%;margin-top:6px;border:1px solid var(--line);background:#fff;
  color:#111111;border-radius:0;padding:11px 12px;font-size:16px;outline:none;font-family:inherit
}
label input:focus{border-color:#111111}
label select{
  display:block;width:100%;margin-top:6px;border:1px solid var(--line);background:#fff;
  color:#111111;border-radius:0;padding:11px 12px;font-size:16px;outline:none;font-family:inherit
}
label select:focus{border-color:#111111}
.primary{
  width:100%;border:1px solid #111111;border-radius:0;padding:13px;font-size:15px;font-weight:600;
  color:#111111;background:#fff;margin:2px 0 12px;font-family:inherit
}
.primary:active{background:#111111;color:#fff}
.hint{font-size:11.5px;color:#777777;line-height:1.7;margin:8px 0 0}
.hint b{color:#111111;font-weight:600}
.wordlist-item{
  width:100%;display:flex;flex-direction:column;align-items:flex-start;gap:7px;
  border:1px solid #111111;border-radius:0;background:#fff;color:#111111;
  padding:16px 15px;margin:0;font-family:inherit;text-align:left
}
.wordlist-item .wl-name{font-size:16px;font-weight:600;line-height:1.45;letter-spacing:.01em}
.wordlist-item .wl-sub{font-size:12px;color:var(--dim);line-height:1.4}
.wordlist-item:active{background:#111111;color:#fff}
.wordlist-item:active .wl-sub{color:#dddddd}
.wordlist-item.locked{border-color:var(--line)}
.wordlist-item.locked .wl-name{color:#777777;font-weight:500}
.wordlist-item.locked:active{background:#fff;color:#777777}
.wordlist-item.locked:active .wl-sub{color:var(--dim)}
.pick-row{display:flex;align-items:center;gap:10px;margin:0 0 12px}
.pick-row label{display:flex;align-items:center;gap:10px;width:100%;margin:0;font-size:12.5px;color:#555555;white-space:nowrap}
.pick-row select{
  flex:1;min-width:0;margin-top:0;padding:10px 10px;font-size:14px;
  border:1px solid var(--line);border-radius:0;background:#fff;color:#111111;outline:none;font-family:inherit
}
.pick-row select:focus{border-color:#111111}
.plain-input{
  border:1px solid var(--line);border-radius:0;background:#fff;color:#111111;
  padding:10px 11px;font-size:15px;outline:none;font-family:inherit;min-width:0
}
.plain-input:focus{border-color:#111111}
.num-input{width:78px;flex:none;text-align:center;padding:9px 6px}
.num-row{display:flex;align-items:center;gap:8px;margin:0 0 12px;font-size:12.5px;color:#555555;flex-wrap:wrap}
.tool-row{display:flex;align-items:center;gap:8px;margin:10px 0 0}
.tool-row .plain-input{flex:1;width:auto}
.tool-row .num-input{flex:none;width:78px}
.tool-prefix,.tool-suffix{font-size:12.5px;color:#555555;white-space:nowrap}
.tool-btn{
  border:1px solid var(--line);border-radius:0;background:#fff;color:#111111;
  padding:10px 12px;font-size:13px;font-family:inherit;white-space:nowrap
}
.tool-btn:active{background:#111111;color:#fff;border-color:#111111}
.tool-btn:disabled{opacity:.35}
.search-results{display:flex;flex-direction:column;margin-top:10px;border-top:1px solid var(--line)}
.search-item{
  display:flex;justify-content:space-between;align-items:baseline;gap:10px;
  border:0;border-bottom:1px solid var(--line);background:#fff;color:#111111;
  padding:11px 2px;font-family:inherit;font-size:14px;text-align:left
}
.search-item:active{background:#fafafa}
.search-item .si-word{font-weight:600;overflow-wrap:anywhere}
.search-item .si-num{font-size:11.5px;color:var(--dim);white-space:nowrap}
.search-empty{font-size:12px;color:var(--dim);margin:10px 0 0}
.study-meta{
  display:flex;justify-content:space-between;align-items:baseline;gap:12px;
  padding:2px 0 12px;border-bottom:1px solid var(--line);margin-bottom:16px;
  font-size:12.5px;color:#555555
}
.study-meta span:last-child{font-size:11.5px;color:var(--dim);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.example-box{border-top:1px solid var(--line);padding-top:14px;margin:0 0 20px}
.example-label{font-size:11.5px;color:var(--dim);letter-spacing:.12em;line-height:1;margin-bottom:9px}
.example-en{font-size:16px;line-height:1.7;color:#111111;margin:0 0 9px;overflow-wrap:anywhere}
.example-zh{font-size:14px;line-height:1.75;color:#555555;margin:0;overflow-wrap:anywhere}
.study-actions{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-top:6px}
.study-actions.single{grid-template-columns:1fr}
.study-btn{
  border:1px solid #111111;border-radius:0;background:#fff;color:#111111;
  padding:13px 12px;font-size:15px;font-weight:600;font-family:inherit
}
.study-btn.solid{background:#111111;color:#fff}
.study-btn:active{opacity:.75}
.study-btn:disabled{opacity:.35}
.study-tools{margin-top:22px;padding-top:14px;border-top:1px solid var(--line)}
.link-btn{
  border:0;background:transparent;color:var(--dim);padding:6px 0 0;
  font-family:inherit;font-size:12px;text-decoration:underline;text-underline-offset:3px
}
.link-btn:disabled{opacity:.35}
#toast{
  position:fixed;left:50%;bottom:140px;transform:translateX(-50%) translateY(10px);z-index:40;
  background:#fff;border:1px solid #111111;color:#111111;padding:9px 14px;border-radius:0;
  font-size:12.5px;opacity:0;pointer-events:none;transition:.2s;white-space:nowrap;
  max-width:90vw;overflow:hidden;text-overflow:ellipsis
}
#toast.show{opacity:1;transform:translateX(-50%) translateY(0)}
</style>
</head>
<body>
<div class="app">
  <header>
    <div class="bot">
      <div>
        <h1>小眠</h1>
        <p id="net"><span class="dot" id="dot"></span><span id="netTxt">连接中…</span></p>
      </div>
    </div>
  </header>

  <main>
    <section id="tab-chat" class="tab active">
      <div id="chatLocked" class="chat-locked" hidden>小眠正在背单词，暂不能聊天。长按小眠约 1.2 秒退出后，就可以继续聊天啦。</div>
      <div id="chatLog"></div>
      <form class="composer" id="chatForm">
        <input id="chatInput" maxlength="120" autocomplete="off" placeholder="和小眠说点什么…">
        <button id="sendBtn" type="submit">发送</button>
      </form>
    </section>

    <section id="tab-study" class="tab">
      <div id="studyWait">
        <div class="pick-row">
          <label>词书
            <select id="listSelect" aria-label="选择词书"></select>
          </label>
        </div>
        <div class="num-row">
          <span class="tool-prefix">从第</span>
          <input id="startNum" class="plain-input num-input" type="number" min="1" step="1" inputmode="numeric" value="1" aria-label="起始词序号">
          <span class="tool-suffix" id="startMax">/ 3051 个</span>
        </div>
        <button class="wordlist-item locked" id="startBtn" type="button">
          <span class="wl-name" id="listName">考研英语真题核心·乱序（3051词）</span>
          <span class="wl-sub" id="listCount">等待进入背单词模式</span>
        </button>
        <div class="tool-row">
          <input id="waitSearchInput" class="plain-input" type="text" autocomplete="off" autocapitalize="off" spellcheck="false" placeholder="查找单词，如 abandon">
          <button class="tool-btn" id="waitSearchBtn" type="button">查找</button>
        </div>
        <div id="waitSearchResults" class="search-results" hidden></div>
        <p class="hint" id="studyWaitHint">正在读取小眠的状态…</p>
      </div>

      <div id="studyActive" hidden>
        <div class="study-meta">
          <span id="studyProgress">第 1 / 3051 个</span>
          <span id="studyBookName">考研英语真题核心·乱序</span>
        </div>
        <div id="exampleBox" class="example-box">
          <div class="example-label">例句</div>
          <p class="example-en" id="exampleEn"></p>
          <p class="example-zh" id="exampleZh"></p>
        </div>
        <div class="study-actions" id="studyActions">
          <button class="study-btn" id="speakBtn" type="button">发音</button>
          <button class="study-btn solid" id="nextBtn" type="button">下一个</button>
        </div>
        <div class="study-tools">
          <div class="tool-row">
            <span class="tool-prefix">跳到第</span>
            <input id="jumpNum" class="plain-input num-input" type="number" min="1" step="1" inputmode="numeric" aria-label="跳转到的词序号">
            <span class="tool-suffix" id="jumpMax">/ 3051 个</span>
            <button class="tool-btn" id="jumpBtn" type="button">跳转</button>
          </div>
          <div class="tool-row">
            <input id="activeSearchInput" class="plain-input" type="text" autocomplete="off" autocapitalize="off" spellcheck="false" placeholder="查找单词，如 abandon">
            <button class="tool-btn" id="activeSearchBtn" type="button">查找</button>
          </div>
          <div id="activeSearchResults" class="search-results" hidden></div>
          <button class="link-btn" id="backToLists" type="button">换词书</button>
        </div>
      </div>
    </section>

    <section id="tab-settings" class="tab">
      <div class="card">
        <h2>连接 Wi-Fi</h2>
        <label>Wi-Fi 名称<input id="ssid" autocomplete="off" placeholder="路由器或手机热点"></label>
        <label>Wi-Fi 密码<input id="pass" type="password" autocomplete="new-password" placeholder="留空不修改"></label>
      </div>
      <div class="card">
        <h2>DeepSeek</h2>
        <label>模型
          <select id="model">
            <option value="deepseek-flash">DeepSeek V4.1 Flash（快）</option>
            <option value="deepseek-v4-pro">DeepSeek V4 Pro（更强）</option>
          </select>
        </label>
        <label>API Key<input id="key" type="password" autocomplete="new-password" placeholder="sk-..."></label>
      </div>
      <button class="primary" id="save">保存并连接</button>
    </section>
  </main>

  <nav>
    <button class="tabbtn active" data-tab="chat">聊天</button>
    <button class="tabbtn" data-tab="study">学习</button>
    <button class="tabbtn" data-tab="settings">设置</button>
  </nav>
</div>
<div id="toast"></div>

<script>
const $ = s => document.querySelector(s);
const input = $('#chatInput'), sendBtn = $('#sendBtn'), chatLog = $('#chatLog');
const state = { busy:false };
const study = {
  data:null,
  uiKey:'',
  listsKey:'',
  activeIdxKey:'',
  busy:false,
  fetching:false,
  selectedListId:null
};

function addUserMsg(text){
  const el = document.createElement('div');
  el.className = 'msg user';
  el.textContent = text;
  chatLog.appendChild(el);
  chatLog.scrollTop = chatLog.scrollHeight;
}

async function api(path, data){
  const r = await fetch(path, {
    method:'POST',
    headers:{'Content-Type':'application/json'},
    body: JSON.stringify(data || {})
  });
  return r.json();
}

function updateComposer(){
  const locked = !!(study.data && study.data.studyMode);
  input.disabled = locked;
  sendBtn.disabled = locked || state.busy;
  input.placeholder = locked ? '正在背单词，暂不能聊天' : '和小眠说点什么…';
  $('#chatLocked').hidden = !locked;
}

async function sendText(text){
  text = (text || '').trim();
  if(!text || state.busy) return;
  if(study.data && study.data.studyMode){
    toast('正在背单词，先长按小眠退出');
    return;
  }
  state.busy = true; updateComposer();
  addUserMsg(text);
  input.value = '';
  try{
    const r = await api('/api/chat', {text});
    if(!r.ok) toast(r.error || '发送失败');
  }catch(e){
    toast('连不上机器人');
  }finally{
    state.busy = false; updateComposer();
    if(!input.disabled) input.focus();
  }
}

$('#chatForm').addEventListener('submit', e => {
  e.preventDefault();
  sendText(input.value);
});

let toastTimer = null;
function toast(msg){
  const t = $('#toast');
  t.textContent = msg;
  t.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => t.classList.remove('show'), 1900);
}

async function loadConfig(){
  try{
    const c = await fetch('/api/config', {cache:'no-store'}).then(x => x.json());
    $('#ssid').value = c.ssid || '';
    $('#model').value = c.model || 'deepseek-flash';
  }catch(e){}
}

$('#save').addEventListener('click', async () => {
  const data = {ssid: $('#ssid').value.trim(), model: $('#model').value};
  const p = $('#pass').value, k = $('#key').value.trim();
  if(p) data.pass = p;
  if(k) data.apiKey = k;
  try{
    const r = await api('/api/config', data);
    toast(r.ok ? '保存好了，正在连接…' : (r.error || '保存失败'));
    $('#pass').value = ''; $('#key').value = '';
    setTimeout(loadConfig, 1200);
    setTimeout(poll, 1500);
  }catch(e){ toast('保存失败'); }
});

async function poll(){
  if(state.busy) return;
  try{
    const s = await fetch('/api/status', {cache:'no-store'}).then(x => x.json());
    $('#dot').className = 'dot' + (s.wifi ? ' on' : '');
    $('#netTxt').textContent = s.wifi ? ('已联网 · ' + (s.staIp || '')) : '未联网';
  }catch(e){
    $('#dot').className = 'dot';
    $('#netTxt').textContent = '连接中…';
  }
}

/* ---------- 学习模式（背单词） ---------- */

function studyLists(){
  return (study.data && Array.isArray(study.data.lists)) ? study.data.lists : [];
}

function selectedList(){
  const lists = studyLists();
  return lists.find(x => x.id === study.selectedListId) || lists[0] || null;
}

function findList(id){
  return studyLists().find(x => x.id === id) || null;
}

function syncListSelect(s){
  const lists = Array.isArray(s.lists) ? s.lists : [];
  const listsKey = JSON.stringify(lists.map(x => [x.id, x.name, x.count]));
  if(listsKey !== study.listsKey){
    study.listsKey = listsKey;
    const sel = $('#listSelect');
    sel.innerHTML = '';
    lists.forEach(l => {
      const opt = document.createElement('option');
      opt.value = l.id;
      opt.textContent = l.name + '（' + l.count + '词）';
      sel.appendChild(opt);
    });
  }
  const ids = lists.map(x => x.id);
  if(s.active && s.listId && ids.includes(s.listId)) study.selectedListId = s.listId;
  if(!study.selectedListId || !ids.includes(study.selectedListId)){
    study.selectedListId = (s.listId && ids.includes(s.listId)) ? s.listId : (ids[0] || null);
  }
  const sel = $('#listSelect');
  if(sel.value !== (study.selectedListId || '')) sel.value = study.selectedListId || '';
}

function updateWaitCard(){
  const s = study.data;
  if(!s) return;
  const list = selectedList();
  const count = list ? Number(list.count) || 0 : 0;
  const inMode = !!s.studyMode;
  const ready = !!s.ready && !!list;

  $('#startMax').textContent = '/ ' + count + ' 个';
  const startNum = $('#startNum');
  startNum.max = String(count || 1);
  let n = parseInt(startNum.value, 10);
  if(!Number.isFinite(n) || n < 1) n = 1;
  if(count > 0 && n > count) n = count;
  startNum.value = String(n);

  $('#listName').textContent = list ? (list.name + '（' + list.count + '词）') : '暂无可用词书';
  let sub = '等待进入背单词模式';
  if(!ready) sub = '词库未上传';
  else if(!inMode) sub = '等待进入背单词模式';
  else if(s.completed) sub = '再背一轮';
  else sub = '点击开始';
  $('#listCount').textContent = sub;
  $('#startBtn').classList.toggle('locked', !inMode || !ready);

  const hint = $('#studyWaitHint');
  if(!ready){
    hint.textContent = '词库还没有上传。请先用 PlatformIO 烧录 LittleFS 数据后再试。';
  }else if(!inMode){
    hint.textContent = '先在机器人上长按触摸约 1.2 秒，屏幕出现「开始背单词啦~」后，再点上面的词表开始。';
  }else if(s.completed){
    hint.textContent = '这一轮背完啦~ 点词表可以再背一轮。';
  }else{
    hint.textContent = '小眠已经进入背单词模式，点一下上面的词表开始。';
  }
}

function clearSearchResults(selector){
  const box = $(selector);
  if(!box) return;
  box.innerHTML = '';
  box.hidden = true;
}

function renderStudyBody(s){
  const active = !!(s.studyMode && s.active);
  $('#studyWait').hidden = active;
  $('#studyActive').hidden = !active;
  if(active){
    const list = findList(s.listId) || selectedList();
    const count = Number(s.count) || (list ? Number(list.count) || 0 : 0);
    $('#studyProgress').textContent = '第 ' + (Number(s.number) || 0) + ' / ' + count + ' 个';
    $('#studyBookName').textContent = s.listName || (list ? list.name : '');
    $('#jumpMax').textContent = '/ ' + count + ' 个';
    $('#jumpNum').max = String(count || 1);
    $('#exampleEn').textContent = s.example || '';
    $('#exampleZh').textContent = s.exampleZh || '';
    return;
  }
  updateWaitCard();
}

function updateStudyActions(){
  const s = study.data;
  const active = !!(s && s.studyMode && s.active);
  const busy = study.busy;
  const list = selectedList();
  $('#speakBtn').disabled = busy || !active || !(s && s.word);
  $('#nextBtn').disabled = busy || !active;
  $('#jumpBtn').disabled = busy || !active;
  $('#activeSearchBtn').disabled = busy || !active;
  $('#backToLists').disabled = busy || !active;
  $('#waitSearchBtn').disabled = busy || !(s && s.ready) || !list;
  $('#listSelect').disabled = busy || !list;
}

function renderStudy(s){
  if(!s) return;
  study.data = s;
  syncListSelect(s);
  updateComposer();
  const listsKey = (s.lists || []).map(x => [x.id, x.name, x.count]);
  const key = JSON.stringify([
    s.studyMode, s.active, s.completed, s.index, s.listId, s.count, s.ready,
    s.word, s.example, s.exampleZh, listsKey
  ]);
  if(key !== study.uiKey){
    const idxKey = [s.studyMode, s.active, s.listId, s.index].join('|');
    if(idxKey !== study.activeIdxKey){
      study.activeIdxKey = idxKey;
      clearSearchResults('#activeSearchResults');
    }
    study.uiKey = key;
    renderStudyBody(s);
  }
  updateStudyActions();
}

async function pollStudy(){
  if(!study.fetching){
    study.fetching = true;
    try{
      const r = await fetch('/api/study/state', {cache:'no-store'});
      if(r.ok){
        const s = await r.json();
        if(s && s.ok) renderStudy(s);
      }
    }catch(e){}
    finally{ study.fetching = false; }
  }
  setTimeout(pollStudy, 800);
}

async function studyAction(path, payload, errMsg, onSuccess){
  if(study.busy) return;
  study.busy = true; updateStudyActions();
  try{
    const r = await api(path, payload || {});
    if(r && r.ok){
      if(onSuccess) onSuccess(r);
      else renderStudy(r);
    }else{
      toast((r && r.error) || errMsg);
    }
  }catch(e){
    toast('连不上机器人');
  }finally{
    study.busy = false; updateStudyActions();
  }
}

function startStudyRequest(listId, startNumber){
  studyAction('/api/study/start', {list:listId, start:startNumber}, '开始失败', r => {
    clearSearchResults('#waitSearchResults');
    clearSearchResults('#activeSearchResults');
    $('#waitSearchInput').value = '';
    $('#activeSearchInput').value = '';
    renderStudy(r);
  });
}

function jumpToNumber(number){
  const s = study.data;
  if(!s || !s.active){ toast('还没有开始背单词'); return; }
  const count = Number(s.count) || 0;
  if(!Number.isFinite(number) || number < 1 || number > count){
    toast('请输入 1 到 ' + count + ' 之间的序号');
    return;
  }
  studyAction('/api/study/jump', {number}, '跳转失败', r => {
    clearSearchResults('#activeSearchResults');
    $('#jumpNum').value = '';
    renderStudy(r);
  });
}

async function lookupWord(listId, word){
  const url = '/api/study/lookup?list=' + encodeURIComponent(listId || '') +
              '&word=' + encodeURIComponent(word);
  const r = await fetch(url, {cache:'no-store'});
  return r.json();
}

function renderSearchResults(selector, data, onPick){
  const box = $(selector);
  box.innerHTML = '';
  const matches = data && Array.isArray(data.matches) ? data.matches : [];
  if(!matches.length){
    const empty = document.createElement('div');
    empty.className = 'search-empty';
    empty.textContent = '没有找到匹配的单词';
    box.appendChild(empty);
    box.hidden = false;
    return;
  }
  matches.forEach(m => {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'search-item';
    const wordEl = document.createElement('span');
    wordEl.className = 'si-word';
    wordEl.textContent = m.word;
    const numEl = document.createElement('span');
    numEl.className = 'si-num';
    numEl.textContent = '第 ' + m.number + ' 个';
    b.appendChild(wordEl);
    b.appendChild(numEl);
    b.addEventListener('click', () => onPick(m));
    box.appendChild(b);
  });
  box.hidden = false;
}

async function runLookup(scope){
  if(study.busy) return;
  const s = study.data;
  let listId = null, inputEl = null, container = null;
  if(scope === 'wait'){
    const list = selectedList();
    if(!list){ toast('没有可用词书'); return; }
    listId = list.id;
    inputEl = $('#waitSearchInput');
    container = '#waitSearchResults';
  }else{
    if(!s || !s.active){ toast('还没有开始背单词'); return; }
    listId = s.listId;
    inputEl = $('#activeSearchInput');
    container = '#activeSearchResults';
  }
  const word = inputEl.value.trim();
  if(!word){ toast('请输入要查找的单词'); return; }

  study.busy = true; updateStudyActions();
  try{
    const data = await lookupWord(listId, word);
    if(!data || !data.ok){ toast('查找失败'); return; }
    if(scope === 'wait'){
      renderSearchResults(container, data, m => {
        $('#startNum').value = String(m.number);
        updateWaitCard();
        const cur = study.data;
        if(!cur || !cur.studyMode){
          toast('已定位到第 ' + m.number + ' 个词；请先长按小眠进入背单词模式');
          return;
        }
        if(!cur.ready){ toast('词库还没有上传'); return; }
        startStudyRequest(listId, m.number);
      });
    }else{
      renderSearchResults(container, data, m => jumpToNumber(m.number));
    }
  }catch(e){
    toast('连不上机器人');
  }finally{
    study.busy = false; updateStudyActions();
  }
}

$('#startBtn').addEventListener('click', () => {
  const s = study.data;
  if(!s){ toast('正在读取状态，请稍等'); return; }
  const list = selectedList();
  if(!s.ready || !list){ toast('词库还没有上传'); return; }
  if(!s.studyMode){ toast('请先长按小眠，屏幕出现「开始背单词啦~」后再开始'); return; }
  let n = parseInt($('#startNum').value, 10);
  if(!Number.isFinite(n) || n < 1) n = 1;
  if(n > list.count) n = list.count;
  $('#startNum').value = String(n);
  startStudyRequest(list.id, n);
});

$('#nextBtn').addEventListener('click', () => {
  studyAction('/api/study/next', {}, '切换失败', r => {
    clearSearchResults('#activeSearchResults');
    renderStudy(r);
  });
});

$('#jumpBtn').addEventListener('click', () => {
  const n = parseInt($('#jumpNum').value, 10);
  if(!Number.isFinite(n)){ toast('请输入要跳转的序号'); return; }
  jumpToNumber(n);
});

$('#backToLists').addEventListener('click', () => {
  studyAction('/api/study/stop', {}, '操作失败', r => {
    clearSearchResults('#activeSearchResults');
    renderStudy(r);
  });
});

$('#waitSearchBtn').addEventListener('click', () => runLookup('wait'));
$('#activeSearchBtn').addEventListener('click', () => runLookup('active'));

$('#waitSearchInput').addEventListener('keydown', e => {
  if(e.key === 'Enter'){ e.preventDefault(); runLookup('wait'); }
});
$('#activeSearchInput').addEventListener('keydown', e => {
  if(e.key === 'Enter'){ e.preventDefault(); runLookup('active'); }
});
$('#jumpNum').addEventListener('keydown', e => {
  if(e.key === 'Enter'){ e.preventDefault(); $('#jumpBtn').click(); }
});

$('#listSelect').addEventListener('change', e => {
  study.selectedListId = e.target.value;
  clearSearchResults('#waitSearchResults');
  updateWaitCard();
  updateStudyActions();
});

$('#startNum').addEventListener('change', e => {
  const list = selectedList();
  if(!list){ e.target.value = '1'; return; }
  let n = parseInt(e.target.value, 10);
  if(!Number.isFinite(n) || n < 1) n = 1;
  if(n > list.count) n = list.count;
  e.target.value = String(n);
});

function speakCurrentWord(){
  const word = study.data && study.data.word;
  if(!word) return;
  if(!('speechSynthesis' in window) || typeof SpeechSynthesisUtterance === 'undefined'){
    toast('这个浏览器不支持语音朗读');
    return;
  }
  try{
    window.speechSynthesis.cancel();
    const u = new SpeechSynthesisUtterance(word);
    u.lang = 'en-GB';
    u.rate = 0.9;
    const voices = window.speechSynthesis.getVoices ? window.speechSynthesis.getVoices() : [];
    const voice = voices.find(v => /^en[-_]GB/i.test(v.lang)) ||
                  voices.find(v => /^en[-_]US/i.test(v.lang)) ||
                  voices.find(v => /^en/i.test(v.lang));
    if(voice) u.voice = voice;
    window.speechSynthesis.speak(u);
  }catch(e){
    toast('语音朗读不可用');
  }
}

$('#speakBtn').addEventListener('click', speakCurrentWord);

if(!('speechSynthesis' in window) || typeof SpeechSynthesisUtterance === 'undefined'){
  $('#speakBtn').hidden = true;
  $('#studyActions').classList.add('single');
}

document.querySelectorAll('.tabbtn').forEach(b => {
  b.addEventListener('click', () => {
    document.querySelectorAll('.tabbtn').forEach(x => x.classList.remove('active'));
    document.querySelectorAll('.tab').forEach(x => x.classList.remove('active'));
    b.classList.add('active');
    $('#tab-' + b.dataset.tab).classList.add('active');
    if(b.dataset.tab === 'settings') loadConfig();
  });
});

loadConfig();
poll();
pollStudy();
setInterval(poll, 3000);
</script>
</body>
</html>)PAGE";
