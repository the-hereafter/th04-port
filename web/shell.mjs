import {initializeGame} from './startup.mjs';
import {createAudio} from './audio.mjs';
import {loadAssets,importAssets,clearAssets,REQUIRED,OPTIONAL} from './data.mjs';
import {bindReplays} from './replay.mjs';
import {startClock} from './clock.mjs';

const el=id=>document.getElementById(id),canvas=el('canvas');
const notify=text=>el('status').textContent=text;
const fail=e=>{console.error(e);notify(e.message||String(e));};
let assets,starting=false,importing=false;
const fonts=new Map();
function show(files){
    assets=files;
    el('assets').textContent=[...REQUIRED,...OPTIONAL.filter(n=>files.has(n))].map(n=>(files.has(n)?'✓ ':'○ ')+n).join('　');
    el('start').disabled=!REQUIRED.every(n=>files.has(n));
    el('reset').disabled=!files.size;
    notify(el('start').disabled?'请载入两个必需文件，或选择一份 ZIP / HDI':'资源已就绪，点击启动以启用声音');
}
async function receive(files){
    if(starting || importing)return;
    files=files.filter(file=>{
        const name=file.name.toLowerCase();
        if(name!=='msgothic.ttc'&&name!=='unifont.otf')return true;
        fonts.set('/'+name,file);
        return false;
    });
    if(!files.length)return;
    importing=true;
    el('start').disabled=el('reset').disabled=el('files').disabled=true;
    notify('正在读取并校验本地资源…');
    try {show(await importAssets(files));}
    catch(e){show(assets || new Map());fail(e);}
    finally {importing=false;el('files').disabled=false;}
}
el('files').onchange=e=>{receive([...e.target.files]);e.target.value='';};
window.ondragover=e=>{e.preventDefault();el('panel').classList.add('drag');};
window.ondragleave=()=>el('panel').classList.remove('drag');
window.ondrop=e=>{e.preventDefault();window.ondragleave();receive([...e.dataTransfer.files]);};
el('reset').onclick=async()=>{
    if(!starting && !importing && confirm('清除本机缓存的原版文件？配置、成绩和回放将保留。')){
        try {await clearAssets();show(new Map());}catch(e){fail(e);}
    }
};
el('start').onclick=async()=>{
    if(starting)return;
    starting=true;el('start').disabled=true;notify('正在初始化 OPNA 和 WebGL…');
    let audio;
    try {
        audio=await createAudio();
        const {m,store,save}=await initializeGame({canvas,audio,fonts,assets,fail});
        const refresh=bindReplays(m,store,notify);
        await save();
        el('save').onclick=async()=>{
            canvas.focus();
            try {await save();notify('配置和成绩已保存到本机');}catch(e){fail(e);}
        };
        el('full').onclick=()=>{canvas.focus();el('screen').requestFullscreen().catch(fail);};
        el('panel').hidden=true;el('controls').hidden=false;canvas.focus();
        if(new URLSearchParams(location.search).has('debug')) window.th04={m,store,audio};
        notify('游戏已启动');
        startClock(m,scene=>{
            if(scene!==4)refresh();
            store.sync().catch(fail);
        },fail,async()=>{
            await save();
            await audio.close();
            location.reload();
        });
    } catch(e) {
        await audio?.close();
        starting=false;el('start').disabled=false;fail(e);
    }
};
loadAssets().then(files=>{if(!importing && !assets)show(files);}).catch(fail);
