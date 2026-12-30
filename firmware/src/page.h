#pragma once
const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Spa restart</title>
<style>
:root{color-scheme:light dark}
body{font:16px/1.5 system-ui,sans-serif;max-width:36rem;margin:2rem auto;padding:0 1rem}
h1{font-size:1.4rem;margin:0}#detail{margin:.2rem 0 1rem}
dl{display:grid;grid-template-columns:auto 1fr;gap:.3rem 1.2rem}dt{opacity:.7}dd{margin:0}
button{font:inherit;padding:.6rem 1rem;margin:0 .5rem .5rem 0;min-height:44px}
#msg{min-height:1.5em;font-weight:600}ol{padding-left:0;list-style:none}li span{opacity:.7}
</style>
<h1 id="mode">Loading</h1><p id="detail"></p>
<p><button id="enable"></button><button id="clear">Clear lockout</button><button id="test">Test a restart now</button></p>
<p id="msg" role="status"></p><dl id="facts"></dl><h2>Recent events</h2><ol id="log"></ol>
<script>
const $=i=>document.getElementById(i);let s={};
const ago=t=>t<90?t+' s ago':t<5400?Math.round(t/60)+' min ago':Math.round(t/3600)+' h ago';
const tf=c=>c==null?'none yet':Math.round(c*9/5+32)+' °F ('+Math.round(c)+' °C)';
async function load(){try{
 s=await(await fetch('/api/status',{headers:{'X-Spa':'1'}})).json();
 $('mode').textContent=s.mode;$('detail').textContent=s.detail+(s.restartIn!=null?', in '+Math.ceil(s.restartIn/60)+' min':'');
 $('enable').textContent=s.enabled?'Switch automatic restart off':'Switch automatic restart on';
 $('clear').hidden=!s.locked;$('test').hidden=!s.canTest;
 const f=[['Automatic restart',s.enabled?(s.verified?'On':'On, but paused until panel presses are checked'):'Off'],
 ['Panel presses checked',s.presses+' of '+s.pressesNeeded],
 ['Restarts in 24 hours',s.restarts+' of '+s.maxRestarts],
 ['Power light',s.fresh?(s.power?'On':'Off'):'No reading'],['Heater light',s.fresh?(s.heater?'On':'Off'):'No reading'],
 ['Panel display',s.unreadable?'Unreadable':(s.display.trim()||'Blank')],['Last temperature',tf(s.temp)],
 ['Controller started',ago(s.uptime)+' ('+s.reset+')'],['Wi-Fi signal',s.rssi+' dBm'],
 ['Bus words / bad / dropped',s.words+' / '+s.bad+' / '+s.dropped],['Clock edges',s.clocks]];
 $('facts').replaceChildren(...f.flatMap(([a,b])=>{const t=document.createElement('dt'),d=document.createElement('dd');t.textContent=a;d.textContent=b;return[t,d]}));
 $('log').replaceChildren(...s.log.map(e=>{const l=document.createElement('li'),a=document.createElement('span');a.textContent=ago(e[0])+': ';l.append(a,e[1]);return l}));
}catch(e){$('mode').textContent='No connection';$('detail').textContent='The controller is not answering.'}}
async function act(a){try{const r=await fetch('/api/'+a,{method:'POST',headers:{'X-Spa':'1'}});$('msg').textContent=await r.text()}
 catch(e){$('msg').textContent='The controller did not answer'}load()}
$('enable').onclick=()=>act(s.enabled?'disable':'enable');
$('clear').onclick=()=>confirm('Has the cause been found and fixed?')&&act('clear');
$('test').onclick=()=>confirm('This turns on the spa and its heater now. Is the tub empty of people, and filled with water?')&&act('test');
load();setInterval(load,3000);
</script></html>)HTML";
