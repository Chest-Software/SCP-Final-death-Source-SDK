// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
const assert = require('node:assert/strict');
const vm = require('node:vm');
const {build,read,base} = require('./compile.cjs');

// Run only trusted project sources, exactly as used in the SDK build.
function run(get,sourcePause=false) {
    const {js, css} = build(get);
    const context = vm.createContext({sourcePause,sourceModeCount:3}, {codeGeneration:{strings:false,wasm:false}});
    const xml = vm.runInContext(js,context,{timeout:2500});
    let page=xml;
    const buttons=()=>Object.fromEntries(Array.from(page.matchAll(/<(?:Radio)?Button [^>]*?id="([^"]+)"[^>]*sourceui-callback="(\d+)"/g),
        ([,id,index])=>[id,Number(index)]));
    return {xml,css,hasPanel:id=>!!context.$('#'+id),get buttons(){return buttons();},click(id){
        const n=buttons()[id];
        assert.notEqual(n,undefined,`Missing button ${id} in ${Object.keys(buttons())}`);
        const result=context.sourceActivate(n);
        if(result.startsWith('<root>')) page=result;
        return result;
    }};
}
const normal = run(read);
assert.match(normal.xml,/id="PlayBtn_Headline"[^>]*text="Play"/);
assert.match(normal.css,/\.mainmenu__nav__btn\{flow-children:right/);
assert.equal(normal.buttons.DevBtn,undefined);
assert.equal(normal.buttons.CampaignContinueBtn,undefined);
for(let round=0;round<3;round++) {
    assert.match(normal.click('PlayBtn'),/Singleplayer/);
    assert.equal(normal.click('SourceAction0'),'page:main-menu/play/singleplayer/content-selector-sp');
    assert.match(normal.click('SourceAction1'),/PlayBtn/);
    assert.match(normal.click('AddonsBtn'),/AddonContainer/);
    assert.equal(normal.click('Mode2'),'mode:2');
    normal.click('SourceAction3');
    assert.match(normal.click('SettingsKeyboardBtn'),/SettingsNavInner/);
    for (const key of ['Input','Audio','Video'])
        assert.equal(normal.click(key+'SettingsRadio'),'settings:'+key+'Settings');
    normal.click('SourceAction3');
}
assert.equal(normal.click('QuitBtn'),'confirm:quit');
const paused=run(read,true);
assert.equal(paused.click('ResumeBtn'),'resume');
assert.match(paused.click('LoadGameBtn'),/Create New Save/);
assert.equal(paused.click('CreateSaveBtn'),'save');
assert.equal(paused.click('LoadSavedGame'),'load');
paused.click('SourceAction2');
assert.match(paused.click('QuitBtn'),/Exit to Menu/);
assert.equal(paused.click('Button0'),'confirm:return');
assert.equal(paused.click('Button1'),'confirm:quit');
assert.match(paused.click('Button2'),/ResumeBtn/);
// The source XML and TS, not a separate host-side button list, must drive output.
const changed = run(name=>{
    const text=read(name);
    if(name===base) return text.replace('id="FeaturedBtn"', 'id="ChangedFeature"');
    if(name.endsWith('/base-menu.ts')) return text.replace("'PlayBtn'","'NewBtn'").replace("'main-menu/play/play-menu'","'test/destination'");
    if(name.endsWith('/main-menu.xml')) return text.replace('InitialDisplay','InjectedClass');
    return text;
});
assert.match(changed.xml,/InjectedClass/);
assert.ok(changed.hasPanel('ChangedFeature'));
assert.equal(changed.buttons.PlayBtn,undefined);
assert.equal(changed.click('NewBtn'),'page:test/destination');
console.log('SourceUI: Play, Addons, Settings, Pause, saves, exit, Back, repeat navigation and changed inputs passed.');
// ---> Chest-Software
