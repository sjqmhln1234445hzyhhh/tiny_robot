#pragma once
#include <Arduino.h>

// 手机端网页：聊天 / 音乐 / 设置
// 全部内联，手机连上机器人热点后无需外网也能打开。
static const char INDEX_HTML[] PROGMEM = R"PAGE(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0b1220">
<title>豆豆 · 纸壳小机器人</title>
<style>
:root{
  --bg:#0b1220; --card:#151f33; --card2:#1b2942; --line:#26364f;
  --mint:#7ef0c0; --mint2:#39c99a; --pink:#ff9ec7; --text:#eaf2ff; --dim:#93a4c3;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{height:100%}
body{
  margin:0;color:var(--text);
  font-family:system-ui,-apple-system,"PingFang SC","Microsoft YaHei",sans-serif;
  background:
    radial-gradient(900px 500px at 10% -10%, #173a4a 0%, transparent 55%),
    radial-gradient(700px 400px at 110% 10%, #3a1f3d 0%, transparent 50%),
    var(--bg);
}
.app{max-width:560px;margin:0 auto;min-height:100dvh;display:flex;flex-direction:column;padding-bottom:76px}
header{
  position:sticky;top:0;z-index:20;display:flex;align-items:center;justify-content:space-between;
  gap:10px;padding:14px 16px 12px;background:rgba(11,18,32,.82);backdrop-filter:blur(14px);
  border-bottom:1px solid rgba(126,240,192,.08)
}
.bot{display:flex;align-items:center;gap:11px;min-width:0}
.avatar{
  width:42px;height:42px;border-radius:14px;flex:none;
  background:linear-gradient(145deg,#203453,#111b2d);border:1px solid #2d4466;
  display:grid;place-items:center;font-size:22px;box-shadow:0 6px 18px rgba(0,0,0,.25)
}
h1{font-size:17px;margin:0;font-weight:700;letter-spacing:.5px}
#net{font-size:12px;color:var(--dim);margin:2px 0 0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.dot{width:8px;height:8px;border-radius:50%;background:#55637a;display:inline-block;margin-right:6px;vertical-align:1px}
.dot.on{background:var(--mint);box-shadow:0 0 10px var(--mint)}
.pat{
  flex:none;border:1px solid rgba(255,158,199,.35);background:rgba(255,158,199,.12);
  color:#ffd6e8;border-radius:999px;padding:8px 13px;font-size:13px;font-weight:600
}
.pat:active,.pat.pop{transform:scale(.94);background:rgba(255,158,199,.25)}
main{flex:1;display:flex;flex-direction:column}
.tab{display:none;flex:1;padding:14px 16px 0;flex-direction:column;min-height:0}
.tab.active{display:flex}
.chat{flex:1;overflow-y:auto;padding:2px 0 12px;scroll-behavior:smooth}
.msg{display:flex;margin:9px 0;animation:in .18s ease-out}
@keyframes in{from{opacity:0;transform:translateY(5px)}to{opacity:1;transform:none}}
.msg .bubble{
  max-width:84%;padding:10px 13px;border-radius:16px;font-size:14.5px;line-height:1.55;
  white-space:normal;word-break:break-word
}
.msg.bot .bubble{background:var(--card);border:1px solid var(--line);border-bottom-left-radius:6px}
.msg.me{justify-content:flex-end}
.msg.me .bubble{background:linear-gradient(145deg,#1d7a5f,#16624d);border-bottom-right-radius:6px}
.msg.err .bubble{background:rgba(255,110,110,.12);border:1px solid rgba(255,110,110,.3);color:#ffc9c9;font-size:13px}
.typing{display:inline-flex;gap:4px;align-items:center;padding:13px 14px!important}
.typing i{width:5px;height:5px;border-radius:50%;background:var(--mint);animation:b 1.2s infinite}
.typing i:nth-child(2){animation-delay:.15s}.typing i:nth-child(3){animation-delay:.3s}
@keyframes b{0%,60%,100%{opacity:.25;transform:translateY(0)}30%{opacity:1;transform:translateY(-3px)}}
.chips{display:flex;gap:8px;overflow-x:auto;padding:4px 0 10px;scrollbar-width:none}
.chips::-webkit-scrollbar{display:none}
.chips button{
  flex:none;border:1px solid var(--line);background:rgba(21,31,51,.7);color:#c9d8f2;
  border-radius:999px;padding:7px 12px;font-size:12.5px
}
.composer{
  position:fixed;left:50%;transform:translateX(-50%);bottom:66px;z-index:21;
  width:min(560px,100%);display:flex;gap:9px;padding:10px 16px 12px;
  background:linear-gradient(to top,rgba(11,18,32,.98) 65%,rgba(11,18,32,0))
}
.composer input{
  flex:1;min-width:0;border:1px solid var(--line);background:#101a2c;color:var(--text);
  border-radius:14px;padding:12px 14px;font-size:16px;outline:none
}
.composer input:focus{border-color:rgba(126,240,192,.55);box-shadow:0 0 0 3px rgba(126,240,192,.08)}
.composer button{
  border:0;border-radius:14px;padding:0 17px;font-size:14px;font-weight:700;color:#062117;
  background:linear-gradient(145deg,var(--mint),var(--mint2));box-shadow:0 6px 18px rgba(57,201,154,.25)
}
.composer button:disabled{opacity:.45;box-shadow:none}
nav{
  position:fixed;bottom:0;left:50%;transform:translateX(-50%);z-index:25;
  width:min(560px,100%);display:flex;background:rgba(13,21,36,.96);backdrop-filter:blur(16px);
  border-top:1px solid var(--line);padding-bottom:env(safe-area-inset-bottom)
}
.tabbtn{
  flex:1;border:0;background:transparent;color:#7f90ad;padding:11px 0 12px;font-size:12px;
  display:flex;flex-direction:column;gap:3px;align-items:center
}
.tabbtn b{font-size:18px;font-weight:400;line-height:1}
.tabbtn.active{color:var(--mint)}
.card{background:var(--card);border:1px solid var(--line);border-radius:18px;padding:15px;margin-bottom:13px}
.card h2{font-size:14px;margin:0 0 12px;color:#d8e6ff;display:flex;justify-content:space-between;align-items:baseline}
.card h2 small{font-size:11px;color:var(--dim);font-weight:400}
#now{font-size:15px;color:var(--mint);min-height:22px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.controls{display:flex;gap:9px;margin:14px 0 6px}
.controls button{
  flex:1;border:1px solid var(--line);background:var(--card2);color:var(--text);
  border-radius:12px;padding:10px;font-size:14px
}
.controls button:active{background:#223554}
.volrow{display:flex;align-items:center;gap:10px;margin-top:10px;color:var(--dim);font-size:12px}
input[type=range]{flex:1;accent-color:var(--mint)}
.row{display:flex;align-items:center;gap:10px;padding:10px 0;border-top:1px solid rgba(38,54,79,.7)}
.row:first-of-type{border-top:0}
.fname{flex:1;min-width:0;font-size:13.5px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.fsize{font-size:11px;color:var(--dim);flex:none}
.fbtns{display:flex;gap:6px;flex:none}
.fbtns button{border:1px solid var(--line);background:var(--card2);border-radius:9px;padding:6px 9px;font-size:13px}
.upload{
  display:block;margin-top:12px;text-align:center;border:1px dashed rgba(126,240,192,.35);
  border-radius:14px;padding:13px;color:var(--mint);font-size:13.5px;background:rgba(126,240,192,.05)
}
.upload input{display:none}
label{display:block;font-size:12.5px;color:var(--dim);margin:11px 0 6px}
label input{
  display:block;width:100%;margin-top:6px;border:1px solid var(--line);background:#101a2c;
  color:var(--text);border-radius:12px;padding:11px 12px;font-size:16px;outline:none
}
label input:focus{border-color:rgba(126,240,192,.5)}
.primary{
  width:100%;border:0;border-radius:14px;padding:13px;font-size:15px;font-weight:700;color:#062117;
  background:linear-gradient(145deg,var(--mint),var(--mint2));margin:2px 0 12px
}
.hint{font-size:11.5px;color:var(--dim);line-height:1.7;margin:8px 0 0}
.hint b{color:#c9d8f2;font-weight:600}
#toast{
  position:fixed;left:50%;bottom:140px;transform:translateX(-50%) translateY(10px);z-index:40;
  background:rgba(20,32,52,.96);border:1px solid var(--line);color:var(--text);
  padding:9px 14px;border-radius:999px;font-size:12.5px;opacity:0;pointer-events:none;
  transition:.2s;white-space:nowrap;max-width:90vw;overflow:hidden;text-overflow:ellipsis
}
#toast.show{opacity:1;transform:translateX(-50%) translateY(0)}
.empty{color:var(--dim);font-size:12.5px;text-align:center;padding:18px 0}
</style>
</head>
<body>
<div class="app">
  <header>
    <div class="bot">
      <div class="avatar">🤖</div>
      <div>
        <h1>豆豆</h1>
        <p id="net"><span class="dot" id="dot"></span><span id="netTxt">连接中…</span></p>
      </div>
    </div>
    <button class="pat" id="patBtn">摸摸头</button>
  </header>

  <main>
    <section id="tab-chat" class="tab active">
      <div id="chat" class="chat">
        <div class="msg bot"><div class="bubble">你好呀，我是豆豆，一个住在纸壳里的小机器人。<br>摸摸我的头，或者打字和我聊聊天吧。</div></div>
      </div>
      <div class="chips">
        <button data-q="你叫什么名字？">你叫什么名字？</button>
        <button data-q="给我讲个冷笑话">讲个冷笑话</button>
        <button data-q="夸夸我">夸夸我</button>
        <button data-q="你现在在做什么？">你在干嘛？</button>
      </div>
      <form class="composer" id="chatForm">
        <input id="chatInput" maxlength="120" autocomplete="off" placeholder="和豆豆说点什么…">
        <button id="sendBtn" type="submit">发送</button>
      </form>
    </section>

    <section id="tab-music" class="tab">
      <div class="card">
        <h2>正在播放</h2>
        <div id="now">没有在放歌</div>
        <div class="controls">
          <button id="pauseBtn">⏸ 暂停</button>
          <button id="stopBtn">⏹ 停止</button>
        </div>
        <div class="volrow"><span>音量</span><input id="vol" type="range" min="0" max="100" value="60"><span id="volTxt">60</span></div>
      </div>
      <div class="card">
        <h2>歌曲库 <small id="space"></small></h2>
        <div id="files"><div class="empty">还没有歌，上传一首吧</div></div>
        <label class="upload">＋ 上传 MP3 / WAV / FLAC
          <input id="file" type="file" accept="audio/*,.mp3,.wav,.flac,.m4a,.aac,.ogg">
        </label>
      </div>
    </section>

    <section id="tab-settings" class="tab">
      <div class="card">
        <h2>连接 Wi-Fi</h2>
        <label>Wi-Fi 名称（2.4G）<input id="ssid" autocomplete="off" placeholder="宿舍 Wi-Fi 名称"></label>
        <label>Wi-Fi 密码<input id="pass" type="password" autocomplete="new-password" placeholder="留空表示不修改"></label>
        <p class="hint">机器人只能连 2.4G Wi-Fi；5G 热点连不上。</p>
      </div>
      <div class="card">
        <h2>DeepSeek</h2>
        <label>API Key<input id="key" type="password" autocomplete="new-password" placeholder="sk-..."></label>
        <p class="hint" id="keyState">还没填</p>
        <p class="hint">到 platform.deepseek.com 充值并创建 Key，充 10 元能用很久。Key 只存在机器人里，不会上传到别处。</p>
      </div>
      <button class="primary" id="save">保存并连接</button>
      <p class="hint">
        机器人热点：<b id="apName">PaperBot</b><br>
        热点密码：<b>12345678</b><br>
        管理页：<b>http://192.168.4.1</b><br>
        连上宿舍 Wi-Fi 后也可以访问 <b>http://paperbot.local</b>
      </p>
    </section>
  </main>

  <nav>
    <button class="tabbtn active" data-tab="chat"><b>💬</b>聊天</button>
    <button class="tabbtn" data-tab="music"><b>🎵</b>音乐</button>
    <button class="tabbtn" data-tab="settings"><b>⚙️</b>设置</button>
  </nav>
</div>
<div id="toast"></div>

<script>
const $ = s => document.querySelector(s);
const chat = $('#chat'), input = $('#chatInput'), sendBtn = $('#sendBtn');
const state = { busy:false, files:[], playing:false, paused:false, volume:60 };

const esc = s => String(s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));

function addMsg(who, text){
  const row = document.createElement('div');
  row.className = 'msg ' + who;
  const b = document.createElement('div');
  b.className = 'bubble';
  b.innerHTML = esc(text).replace(/\n/g, '<br>');
  row.appendChild(b);
  chat.appendChild(row);
  while (chat.children.length > 80) chat.removeChild(chat.firstChild);
  chat.scrollTop = chat.scrollHeight;
}
let typingEl = null;
function setTyping(on){
  if(on && !typingEl){
    typingEl = document.createElement('div');
    typingEl.className = 'msg bot';
    typingEl.innerHTML = '<div class="bubble typing"><i></i><i></i><i></i></div>';
    chat.appendChild(typingEl);
    chat.scrollTop = chat.scrollHeight;
  }else if(!on && typingEl){
    typingEl.remove(); typingEl = null;
  }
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
  addMsg('me', text);
  input.value = '';
  setTyping(true);
  try{
    const r = await api('/api/chat', {text});
    setTyping(false);
    if(r.ok) addMsg('bot', r.reply);
    else addMsg('err', r.error || '机器人没听清，再试一次');
  }catch(e){
    setTyping(false);
    addMsg('err', '连不上机器人，检查一下 Wi-Fi 是否还连着 PaperBot');
  }finally{
    state.busy = false; sendBtn.disabled = false;
    input.focus();
  }
}
$('#chatForm').addEventListener('submit', e => {
  e.preventDefault();
  sendText(input.value);
});
document.querySelectorAll('.chips button').forEach(b => {
  b.addEventListener('click', () => sendText(b.dataset.q));
});
$('#patBtn').addEventListener('click', async () => {
  const b = $('#patBtn');
  b.classList.add('pop');
  setTimeout(() => b.classList.remove('pop'), 180);
  try{
    const r = await api('/api/pat');
    toast(r.touch ? '豆豆被你摸头啦～' : '摸到了');
  }catch(e){ toast('机器人没反应'); }
});

let toastTimer = null;
function toast(msg){
  const t = $('#toast');
  t.textContent = msg;
  t.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => t.classList.remove('show'), 1900);
}

function fmtSize(n){
  if(n > 1024*1024) return (n/1024/1024).toFixed(1) + ' MB';
  return Math.max(1, Math.round(n/1024)) + ' KB';
}
async function loadFiles(){
  try{
    const r = await fetch('/api/files').then(x => x.json());
    state.files = r.files || [];
    const box = $('#files');
    box.innerHTML = '';
    if(!state.files.length){
      box.innerHTML = '<div class="empty">还没有歌，上传一首吧</div>';
    }else{
      state.files.forEach(f => {
        const row = document.createElement('div');
        row.className = 'row';
        row.innerHTML = '<div class="fname">' + esc(f.name) + '</div>' +
          '<div class="fsize">' + fmtSize(f.size) + '</div>' +
          '<div class="fbtns"><button data-a="play">▶</button><button data-a="del">🗑</button></div>';
        row.querySelector('[data-a=play]').onclick = () => playFile(f.name);
        row.querySelector('[data-a=del]').onclick = () => delFile(f.name);
        box.appendChild(row);
      });
    }
    if(r.free !== undefined){
      $('#space').textContent = '剩余 ' + (r.free/1024/1024).toFixed(1) + ' MB';
    }
  }catch(e){}
}
async function playFile(name){
  try{
    const r = await api('/api/play', {name});
    toast(r.ok ? '开始播放：' + name : (r.error || '播放失败'));
    setTimeout(poll, 300);
  }catch(e){ toast('播放失败'); }
}
async function delFile(name){
  if(!confirm('删除 ' + name + '？')) return;
  try{
    const r = await api('/api/delete', {name});
    toast(r.ok ? '已删除' : (r.error || '删除失败'));
    loadFiles();
  }catch(e){ toast('删除失败'); }
}
$('#file').addEventListener('change', async e => {
  const f = e.target.files[0];
  if(!f) return;
  const fd = new FormData();
  fd.append('file', f, f.name);
  toast('上传中，别关页面…');
  try{
    const r = await fetch('/api/upload', {method:'POST', body:fd}).then(x => x.json());
    toast(r.ok ? '上传好了：' + f.name : (r.error || '上传失败'));
    loadFiles();
  }catch(err){ toast('上传失败，文件可能太大'); }
  e.target.value = '';
});
$('#pauseBtn').addEventListener('click', async () => {
  try{ await api('/api/pause'); setTimeout(poll, 200); }catch(e){}
});
$('#stopBtn').addEventListener('click', async () => {
  try{ await api('/api/stop'); setTimeout(poll, 200); }catch(e){}
});
const vol = $('#vol');
vol.addEventListener('input', () => { $('#volTxt').textContent = vol.value; });
vol.addEventListener('change', async () => {
  try{ await api('/api/volume', {v:+vol.value}); }catch(e){}
});

async function loadConfig(){
  try{
    const c = await fetch('/api/config').then(x => x.json());
    $('#ssid').value = c.ssid || '';
    $('#apName').textContent = c.apSsid || 'PaperBot';
    $('#keyState').textContent = c.hasKey ? ('已保存，尾号 ' + c.keyTail) : '还没填';
  }catch(e){}
}
$('#save').addEventListener('click', async () => {
  const data = {ssid: $('#ssid').value.trim()};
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
  try{
    const s = await fetch('/api/status').then(x => x.json());
    state.playing = !!s.playing;
    state.paused = !!s.paused;
    state.volume = s.volume;
    $('#dot').className = 'dot' + (s.wifi ? ' on' : '');
    $('#netTxt').textContent = s.wifi ? ('已联网 · ' + (s.staIp || '')) : '未联网 · 去设置里连 Wi-Fi';
    $('#now').textContent = s.playing ? ((s.paused ? '已暂停：' : '正在播放：') + (s.song || '')) : '没有在放歌';
    $('#pauseBtn').textContent = s.paused ? '▶ 继续' : '⏸ 暂停';
    if(document.activeElement !== vol){
      vol.value = s.volume; $('#volTxt').textContent = s.volume;
    }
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
    if(b.dataset.tab === 'music') loadFiles();
    if(b.dataset.tab === 'settings') loadConfig();
  });
});

loadConfig();
loadFiles();
poll();
setInterval(poll, 3000);
</script>
</body>
</html>)PAGE";
