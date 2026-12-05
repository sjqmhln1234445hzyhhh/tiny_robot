#pragma once
#include <Arduino.h>

// 手机端网页：聊天 / 设置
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
#chatLog{flex:1;overflow-y:auto;padding:2px 0 10px;display:flex;flex-direction:column;gap:8px}
.msg.user{
  align-self:flex-end;max-width:84%;border:1px solid var(--line);background:#fff;
  padding:9px 11px;font-size:15px;line-height:1.55;white-space:pre-wrap;overflow-wrap:anywhere
}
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
      <div id="chatLog"></div>
      <form class="composer" id="chatForm">
        <input id="chatInput" maxlength="120" autocomplete="off" placeholder="和小眠说点什么…">
        <button id="sendBtn" type="submit">发送</button>
      </form>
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
    <button class="tabbtn" data-tab="settings">设置</button>
  </nav>
</div>
<div id="toast"></div>

<script>
const $ = s => document.querySelector(s);
const input = $('#chatInput'), sendBtn = $('#sendBtn'), chatLog = $('#chatLog');
const state = { busy:false };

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

async function sendText(text){
  text = (text || '').trim();
  if(!text || state.busy) return;
  state.busy = true; sendBtn.disabled = true;
  addUserMsg(text);
  input.value = '';
  try{
    const r = await api('/api/chat', {text});
    if(!r.ok) toast(r.error || '发送失败');
  }catch(e){
    toast('连不上机器人');
  }finally{
    state.busy = false; sendBtn.disabled = false;
    input.focus();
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
    const c = await fetch('/api/config').then(x => x.json());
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
    const s = await fetch('/api/status').then(x => x.json());
    $('#dot').className = 'dot' + (s.wifi ? ' on' : '');
    $('#netTxt').textContent = s.wifi ? ('已联网 · ' + (s.staIp || '')) : '未联网';
  }catch(e){
    $('#dot').className = 'dot';
    $('#netTxt').textContent = '连接中…';
  }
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
setInterval(poll, 3000);
</script>
</body>
</html>)PAGE";
