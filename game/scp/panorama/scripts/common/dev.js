
'use strict';
function stripDevTagsFromLabels(panel) {
    var _d;
    if (GameInterfaceAPI.GetSettingBool('developer'))
        return;
    if (panel.paneltype === 'Label') {
        const label = panel;
        if (label.text.startsWith('[HC] ') || label.text.startsWith('[PH] ')) {
            label.text = label.text.substring(5);
        }
    }
    for (const child of (_d = panel === null || panel === void 0 ? void 0 : panel.Children()) !== null && _d !== void 0 ? _d : []) {
        stripDevTagsFromLabels(child);
    }
}
function tagDevString(str) {
    if (GameInterfaceAPI.GetSettingBool('developer'))
        return `[HC] ${str}`;
    return str;
}
function getRandomFallbackImage() {
    const imagePaths = [
        'file://{images}/menu/p2ce-generic.png',
        'file://{images}/menu/fallback/dead_atlas.png',
        'file://{images}/menu/fallback/asset_missing_bright.png',
        'file://{images}/menu/fallback/programmer_art_logo.png',
        'file://{images}/menu/fallback/programmer_art_text.png'
    ];
    return imagePaths[Math.floor(Math.random() * imagePaths.length)];
}
function convertTime(date, split = true) {
    const currentDate = new Date();
    return `${date.toLocaleDateString(undefined, {
        weekday: 'long',
        month: 'long',
        day: '2-digit',
        year: currentDate.getFullYear() !== date.getFullYear() ? 'numeric' : undefined
    })}${split ? '\n' : ' '}${date.toLocaleTimeString(undefined, {
        hour: 'numeric',
        minute: 'numeric',
        second: undefined
    })}`;
}
function constructMenuButton(btn) {
    const b = $.CreatePanel('Button', $.GetContextPanel(), btn.id, {
        class: `mainmenu__nav__btn${btn.additionalClasses ? ` ${btn.additionalClasses}` : ''}`,
        tabindex: 'auto',
        selectionpos: 'auto'
    });
    b.SetReadyForDisplay(false);
    const bp = $.CreatePanel('Panel', b, `${btn.id}_Panel`, {
        class: 'vertical-align-center flow-down'
    });
    $.CreatePanel('Label', bp, `${btn.id}_Headline`, {
        class: 'mainmenu__nav__btn__text',
        text: $.Localize(btn.headline)
    });
    $.CreatePanel('Label', bp, `${btn.id}_Tagline`, {
        class: 'mainmenu__nav__btn__small-text',
        text: $.Localize(btn.tagline)
    });
    if (btn.activated)
        b.SetPanelEvent('onactivate', btn.activated);
    if (btn.hovered)
        b.SetPanelEvent('onmouseover', btn.hovered);
    if (btn.unhovered)
        b.SetPanelEvent('onmouseout', btn.unhovered);
    if (btn.focusIsHover && btn.hovered)
        b.SetPanelEvent('onfocus', btn.hovered);
    else if (btn.focused)
        b.SetPanelEvent('onfocus', btn.focused);
    $.CreatePanel('SteamInputAction', b, `${btn.id}_Action`, {
        actionset: 'MenuControls',
        action: 'menu_select',
        separatortext: '/',
        controllernumber: '1',
        glyphsize: 'large'
    });
    return b;
}
function getCampaignAssetPath(pair) {
    const path = WorkshopAPI.GetAddonNamedPath(pair.bucket.addon_id);
    if (path.length > 0) {
        return `file://${path}/.assets/`;
    }
    else {
        return 'file://';
    }
}
function isSpecialSingleWsCampaign(c) {
    return `${c.bucket.id}/${c.campaign.id}` === SpecialString.P2CE_SP_WS_CAMPAIGN;
}
function isSingleWsCampaign(c) {
    return c.bucket.id.startsWith(SpecialString.AUTO_WS);
}
function isBucketSingleWsCampaign(b) {
    return b.id.startsWith(SpecialString.AUTO_WS);
}
function isP2WS(c) {
    return c.bucket.id.startsWith('addon:p2ce_p2ws');
}
function getChapterThumbnail(p, ch) {
    const thumb = ch.meta.get(CampaignMeta.CHAPTER_THUMBNAIL);
    if (thumb) {
        if (thumb.startsWith('http') || ch.type === CampaignDataType.P2CE_SINGLE_WS_SPECIAL) {
            return thumb;
        }
        else {
            const basePath = getCampaignAssetPath(p);
            return `${basePath}${thumb}`;
        }
    }
    else {
        return getRandomFallbackImage();
    }
}
function installImageFallbackHandler(imagePanel) {
    $.RegisterEventHandler('ImageFailedLoad', imagePanel, () => {
        imagePanel.SetImage(getRandomFallbackImage());
    });
}
function setExperimentalFeatures(panel) {
    var _d;
    const psAllowExperiments = $.persistentStorage.getItem(MiscStorageKeys.EXPERIMENTS);
    let allowExperiments = 0;
    if (psAllowExperiments === null) {
        $.persistentStorage.setItem(MiscStorageKeys.EXPERIMENTS, 0);
    }
    else {
        allowExperiments = Number(psAllowExperiments);
    }
    if (panel.HasClass('ExperimentalOnly')) {
        if (allowExperiments === 0) {
            panel.DeleteAsync(0);
            return;
        }
    }
    for (const child of (_d = panel === null || panel === void 0 ? void 0 : panel.Children()) !== null && _d !== void 0 ? _d : []) {
        setExperimentalFeatures(child);
    }
}
class VirtualMap {
    constructor(name) {
        this.name = name;
        this.meta = new Map();
    }
}
class VirtualChapter {
    constructor(id, title, maps, thumb) {
        this.id = id;
        this.title = title;
        this.maps = maps;
        this.meta = new Map();
        this.meta.set(CampaignMeta.CHAPTER_THUMBNAIL, thumb);
        this.type = CampaignDataType.P2CE_SINGLE_WS_SPECIAL;
    }
}
class VirtualCampaign {
    constructor(id, title, chapters) {
        this.id = id;
        this.title = title;
        this.chapters = chapters;
        this.meta = new Map();
    }
}
function SetSourceIndicatorFromData(indicator, campaignPair) {
    indicator.visible = GameInterfaceAPI.GetSettingInt('developer') > 0;
    if (!indicator.visible)
        return;
    const tp = indicator.FindChild('TooltipPanel');
    const img = indicator.FindChildTraverse('ImagePanel');
    const meta = WorkshopAPI.GetAddonMeta(campaignPair.bucket.addon_id);
    if (meta.workshopid !== BigInt(0)) {
        if (tp)
            tp.AddClass('fancy-blue');
        if (img)
            img.SetImage('file://{images}/icons/steam.svg');
    }
    else {
        if (tp)
            tp.AddClass('fancy-purple');
        if (img)
            img.SetImage('file://{images}/social/home.svg');
    }
}
function OpenWorkshopPageFromID(id) {
    SteamOverlayAPI.OpenURLModal(`https://steamcommunity.com/sharedfiles/filedetails/?id=${id}`);
}
;
