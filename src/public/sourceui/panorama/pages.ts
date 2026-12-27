// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// XML-only adapters for services that are provided by SCP instead of Workshop.
let modal = null;
function pageTitle(title,subtitle) {
    $.DispatchEvent('MainMenuSetPageLines',$.Localize(title),$.Localize(subtitle));
}
function hostPage(name,root) {
    switch (name) {
    case 'layout/pages/main-menu/settings/settings.xml': {
        pageTitle('#MainMenu_Navigation_Options','#MainMenu_Navigation_Options_Tagline');
        const nav = root.FindChildTraverse('SettingsNavInner');
        for (const btn of nav.Children()) {
            const match = /^MainMenuSettings\.navigateToTab\('(\w+)'\)$/.exec(btn.attrs.onactivate || '');
            if (!match || ['InputSettings','AudioSettings','VideoSettings'].indexOf(match[1])<0) {
                btn.visible=false;
                continue;
            }
            btn.SetPanelEvent('onactivate',()=>{requested='settings:'+match[1];});
        }
        // Search, console variables and Apply are handled by the SCP tab itself.
        nav.SetParent(root);
        for (const child of root.Children()) if (child!==nav) child.visible=false;
        return true;
    }
    case 'layout/pages/main-menu/addons.xml': {
        pageTitle('#MainMenu_Navigation_Addons','SCP: Final Death');
        const list = root.FindChildTraverse('AddonContainer');
        list.SetParent(root);
        for (const child of root.Children()) if (child!==list) child.visible=false;
        for (let i=0;i<sourceModeCount;i++) {
            const item=inflate(currentLayout.snippets.AddonEntrySnippet[0],list);
            item.id='Mode'+i;
            item.SetPanelEvent('onactivate',()=>{requested='mode:'+i;});
            for (const id of ['AddonTitle','AddonDesc','AddonSource']) item.FindChildTraverse(id).id=id+i;
            item.FindChildTraverse('AddonEnable').visible=false;
            item.FindChildTraverse('AddonCover').visible=false;
        }
        return true;
    }
    case 'layout/pages/main-menu/play/singleplayer/saves-list.xml': {
        pageTitle('#MainMenu_SaveRestore_Main','#MainMenu_SaveRestore_Main_Tagline');
        const save=root.FindChildTraverse('CreateSaveBtn');
        save.SetPanelEvent('onactivate',()=>{requested='save';});
        const load=$.CreatePanel('Button',root.FindChildTraverse('CampaignSaves'),'LoadSavedGame',{class:'button'});
        $.CreatePanel('Label',load,'LoadSavedGameText',{text:'#MainMenu_SaveRestore_Load'});
        load.SetPanelEvent('onactivate',()=>{requested='load';});
        return true;
    }
    default: return false;
    }
}
function showChoices(title,message,style,label1,fn1,label2,fn2,label3,fn3) {
    modal = new SourcePanel('Panel',null,'SourceModal');
    const popup=loadPanel('layout/modals/popups/generic.xml',modal);
    popup.RemoveClass('Hidden');
    popup.FindChildTraverse('TitleLabel').text=title;
    popup.FindChildTraverse('MessageLabel').text=message.replace(/\\n/g,' ');
    const row=popup.FindChildTraverse('ButtonContainer');
    [label1,label2,label3].forEach((text,i)=>{
        const button=$.CreatePanel('Button',row,'Button'+i,{class:'PopupButton'});
        $.CreatePanel('Label',button,'Choice'+i,{text});
        button.SetPanelEvent('onactivate',()=>{
            modal=null;
            [fn1,fn2,fn3][i]();
        });
    });
}
// ---> Chest-Software
