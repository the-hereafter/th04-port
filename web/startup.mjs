import factory from './th04.mjs';
import {createStore} from './storage.mjs';
import {installAssets} from './data.mjs';
import {bindInput,configurePractice} from './input.mjs';
import {fontCells} from './font-cells.mjs';

export async function initializeGame({canvas,audio,fonts,assets,fail}) {
    const m=await factory({canvas,eaglerAudio:audio,eaglerError:fail,printErr:console.error});
    m.eaglerFontCells=await fontCells(fonts);
    const store=createStore(m);
    await store.initialize();
    installAssets(m,assets);
    configurePractice(m);
    if(!m._th05_initialize())throw Error('TH04 initialization failed');
    bindInput(m,canvas);
    canvas.focus();
    async function save(){
        if(!m._th05_save())throw Error('保存失败');
        await store.sync();
    }
    document.addEventListener('visibilitychange',()=>{if(document.hidden)save().catch(fail);});
    window.addEventListener('pagehide',()=>save().catch(fail));
    return {m,store,save};
}
