// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// SourceUI's Panorama environment. The build concatenates the XML templates,
// localization and the original script includes into this private JS context.
const panels = Object.create(null), listeners = Object.create(null), actions = [];
let context, currentLayout, focused, requested = '';
const noop = () => {};
class SourcePanel {
    children = [];
    events = Object.create(null);
    style = {};
    vars = {};
    visible = true;
    enabled = true;
    text = '';
    min = 0;
    max = 30;
    constructor(public paneltype, parent, public id, public attrs = {}) {
        if (id) panels[id] = this;
        this.text = attrs.text || '';
        this.visible = attrs.visible !== 'false';
        this.enabled = attrs.enabled !== 'false' && attrs.disabled !== 'true';
        if (attrs.onactivate && clickHandlers[attrs.onactivate])
            this.SetPanelEvent('onactivate',clickHandlers[attrs.onactivate]);
        this.SetParent(parent);
    }
    SetParent(parent) {
        if (this.parent) this.parent.children.splice(this.parent.children.indexOf(this),1);
        this.parent = parent;
        if (parent) parent.children.push(this);
    }
    SetReadyForDisplay(on) { this.ready = on; }
    Children() { return this.children.slice(); }
    GetChildCount() { return this.children.length; }
    HasKeyFocus() { return focused===this; }
    IsValid() { return !!this.parent || this===context; }
    RegisterForReadyEvents() {}
    FindChild(id) { return this.children.find(child=>child.id === id); }
    FindChildTraverse(id) {
        for (const child of this.children) {
            const found = child.id === id ? child : child.FindChildTraverse(id);
            if (found) return found;
        }
    }
    RemoveAndDeleteChildren() {
        for (const child of this.Children()) {
            child.RemoveAndDeleteChildren();
            delete panels[child.id];
            child.SetParent(null);
        }
    }
    SetPanelEvent(name,fn) { this.events[name] = fn; }
    SetFocus() { focused = this; if (this.events.onfocus) this.events.onfocus(); }
    HasClass(name) { return (this.attrs.class || '').split(' ').indexOf(name) >= 0; }
    AddClass(name) { if (!this.HasClass(name)) this.attrs.class = ((this.attrs.class || '')+' '+name).trim(); }
    RemoveClass(name) { this.attrs.class = (this.attrs.class || '').split(' ').filter(c=>c!==name).join(' '); }
    SetImage(src) { this.attrs.src = src; }
    SetDialogVariable(key,value) { this.vars[key] = value; }
    LoadLayout(url) { loadPanel(url.replace('file://{resources}/',''),this); }
    LoadLayoutSnippet(name) {
        for (const tree of currentLayout.snippets[name]) inflate(tree,this);
    }
    SetMovie(src) { this.movie = src; }
    Stop() {}
    Play() {}
    CreateCopyOfCSSKeyframes(name) { return name; }
    UpdateCurrentAnimationKeyframes() {}
}
function inflate(tree,parent) {
    const [tag,attrs,children] = tree;
    const panel = new SourcePanel(tag,parent,attrs.id || '',Object.assign({},attrs));
    for (const child of children) inflate(child,panel);
    return panel;
}
function loadPanel(name,parent) {
    const old = context, oldLayout = currentLayout;
    currentLayout = layouts[name];
    const root = context = currentLayout.prepared || inflate(currentLayout.root,null);
    currentLayout.prepared = null;
    root.SetParent(parent);
    try {
        if (!hostPage(name,root) && root.attrs.onload) initHandlers[root.attrs.onload]();
    } finally { context = old; currentLayout = oldLayout; }
    return root;
}
function $(query) {
    const id = query.slice(1);
    // Class statics are initialized before the corresponding layout's onload.
    if (!panels[id]) {
        for (const name in layouts) if (!layouts[name].prepared && !context) {
            layouts[name].prepared = inflate(layouts[name].root,null);
            if (panels[id]) break;
        }
    }
    return panels[id];
}
$.GetContextPanel = () => context;
$.CreatePanel = (tag,parent,id,attrs) => new SourcePanel(tag,parent,id,attrs);
$.Localize = key => strings[key] || key;
$.RegisterForUnhandledEvent = (event,fn) => (listeners[event] || (listeners[event]=[])).push(fn);
$.RegisterEventHandler = (name,panel,fn) => panel.SetPanelEvent(name,fn);
$.DispatchEvent = (event,...args) => {
    if (event === 'MainMenuResumeGame') { requested='resume'; return; }
    if (event === 'MainMenuOpenNestedPage' && !layouts['layout/pages/'+args[1]+'.xml']) {
        requested = 'page:'+args[1]; return;
    }
    for (const fn of listeners[event] || []) fn(...args);
};
const MiscStorageKeys = {EXPERIMENTS:'experiments'};
const stored = Object.create(null);
$.persistentStorage = {getItem:key=>stored[key]===undefined ? null : stored[key],setItem:(key,value)=>stored[key]=value};
$.Schedule = $.CancelScheduled = $.RegisterConVarChangeListener = $.PlaySoundEvent =
    $.StopSoundEvent = $.Warning = $.Msg = noop;
const GameUIState = {MAINMENU:1, PAUSEMENU:2};
const GameInterfaceAPI = {
    GetGameUIState:()=>sourcePause ? GameUIState.PAUSEMENU : GameUIState.MAINMENU,
    GetSettingBool:()=>false, GetSettingString:()=>'',
    ConsoleCommand:cmd=>{
        if (cmd === 'quit') requested='confirm:quit';
        if (cmd === 'disconnect') requested='confirm:return';
    }
};
const globalData = {};
const UiToolkitAPI = {
    GetGlobalObject:()=>globalData, ShowCustomLayoutPopupParameters:noop,
    ShowGenericPopupThreeOptionsBgStyle:showChoices,
    ShowGenericPopupTwoOptionsBgStyle:(title,body,style,ok,accept)=>{
        // Only produce a request for the host's confirmation dialog.
        if (style==='warning-popup') accept();
    }
};
const CampaignLogoSizePreset = {STANDARD:0,LARGE:1};
const CampaignAPI = {IsCampaignActive:()=>false,GetActiveCampaign:()=>null,IsRatingCampaign:()=>false};
const GameSavesAPI = {GetGameSaves:()=>[]};
const WorkshopAPI = {IsWorkshopToolsMode:()=>false};
const GameStateAPI = {IsPlaytest:()=>false};

function escapeXML(value) {
    return String(value).replace(/&/g,'&amp;').replace(/"/g,'&quot;').replace(/</g,'&lt;').replace(/>/g,'&gt;');
}
function serialize(panel) {
    if (!panel.visible || panel.ready===false) return '';
    if (panel.id==='PageWrap' && !MenuManager.pages.length) return '';
    if (panel.id==='MenuRootControls' && MenuManager.pages.length) return '';
    if (panel.parent===MenuManager.pageInsert && panel!==MenuManager.pages[MenuManager.pages.length-1]?.panel) return '';
    if (panel.id==='MenuModeForegroundLayer' || panel.id==='MenuModeBackgroundLayer') return '';
    let a = '';
    for (const key of ['id','class','hittest','hittestchildren','style','group']) {
        const value = key==='id' ? panel.id : typeof panel[key]==='boolean' ? String(panel[key]) : panel.attrs[key];
        if (value) a += ' '+key+'="'+escapeXML(value)+'"';
    }
    if (panel.text) a += ' text="'+escapeXML($.Localize(panel.text))+'"';
    if (!panel.enabled) a += ' enabled="false"';
    if (panel.events.onactivate && panel.enabled) {
        if (!panel.id) a+=' id="SourceAction'+actions.length+'"';
        a += ' sourceui-callback="'+(actions.push(panel)-1)+'"';
    }
    if (panel.paneltype==='Image' && panel.attrs.src)
        a += ' src="'+escapeXML(panel.attrs.src.replace('file://{images}/','images/'))+'"';
    return '<'+panel.paneltype+a+'>'+panel.children.map(serialize).join('')+'</'+panel.paneltype+'>';
}
function sourceActivate(index) {
    requested = '';
    const oldPage = MenuManager.pages[MenuManager.pages.length-1], oldPopup = modal;
    const p = actions[index];
    if (p && p.enabled && p.visible) p.events.onactivate();
    const page = MenuManager.pages[MenuManager.pages.length-1];
    if (oldPage!==page || oldPopup!==modal) {
        if (oldPage && MenuManager.pages.indexOf(oldPage)<0) {
            oldPage.panel.RemoveAndDeleteChildren();
            oldPage.panel.SetParent(null);
        }
        if (requested) {
            // A host confirmation can be cancelled; keep the choices usable.
            modal=oldPopup;
            return requested;
        }
        return renderPage();
    }
    return requested;
}
function renderPage() {
    actions.length=0;
    return '<root>'+serialize(modal || context)+'</root>';
}
function startMenu(name) {
    const root = loadPanel(name,null);
    context = root;
    root.AddClass('InputKeyboard');
    if(sourcePause) root.AddClass('PauseMenuMode');
    return renderPage();
}
// ---> Chest-Software
