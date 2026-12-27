
'use strict';
class MenuPage {
    constructor(name, panel) {
        this.name = name;
        this.panel = panel;
    }
    setLines(headline, tagline) {
        this.headline = headline;
        this.tagline = tagline;
    }
}
class MenuManager {
    static onLoaded() {
        if (this.isLoaded)
            return;
        this.isLoaded = true;
        this.featuredOverlayImg.style.animation = 'FeaturedOverlayOut 0.01s linear 0s 1 normal forwards';
        this.currentLogo = '';
        if (!this.eventsRegistered) {
            UiToolkitAPI.GetGlobalObject()['FirstCampaignLoaded'] = false;
            $.RegisterForUnhandledEvent('MainMenuAddButton', (btn) => {
                if (btn.dev && !GameInterfaceAPI.GetSettingBool('developer')) {
                    return;
                }
                const b = constructMenuButton(btn);
                b.SetParent(this.menuNav);
                b.SetReadyForDisplay(true);
                this.updateFocus();
            });
            $.RegisterForUnhandledEvent('MainMenuFirstButtonFocus', () => {
                this.updateFocus();
            });
            $.RegisterForUnhandledEvent('MainMenuSetButtonProps', (btn, props) => {
                if (btn.length === 0)
                    return;
                const btnPanel = this.menuNav.FindChild(btn);
                if (!btnPanel) {
                    $.Warning(`Can't find ${btn}`);
                    return;
                }
                if (props.taglineText) {
                    const taglinePanel = btnPanel.FindChildTraverse(`${btn}_Tagline`);
                    if (taglinePanel) {
                        taglinePanel.text = props.taglineText;
                    }
                }
                if (props.enabled !== undefined) {
                    btnPanel.enabled = props.enabled;
                }
                if (props.visible !== undefined) {
                    btnPanel.visible = props.visible;
                }
            });
            $.RegisterForUnhandledEvent('MainMenuNotifFailLoad', () => {
                $.DispatchEvent('MainMenuSwitchReverse', true);
                $.DispatchEvent('MainMenuCloseAllPages');
                UiToolkitAPI.ShowGenericPopupOk($.Localize('#MainMenu_Campaigns_LoadFailed_Title'), $.Localize('#MainMenu_Campaigns_LoadFailed_Description'), 'generic-popup', () => { });
            });
            $.RegisterForUnhandledEvent('MainMenuAddBgPanel', (panel) => {
                panel.SetParent(this.menuBackground);
                panel.SetReadyForDisplay(true);
            });
            $.RegisterForUnhandledEvent('ShowMainMenu', () => {
                this.menuContent.AddClass('mainmenu__menu__t-prop');
                this.menuContent.RemoveClass('mainmenu__menu__anim');
                $.DispatchEvent('MainMenuSwitchFade', true, true);
                this.openMenuMode();
            });
            $.RegisterForUnhandledEvent('HideMainMenu', () => {
                $.DispatchEvent('MainMenuSwitchReverse', true);
                this.closePages();
                this.deleteMenus();
                this.menuContent.RemoveClass('mainmenu__menu__t-prop');
                this.menuContent.AddClass('mainmenu__menu__anim');
            });
            $.RegisterForUnhandledEvent('ShowPauseMenu', () => {
                this.menuContent.AddClass('mainmenu__menu__t-prop');
                this.menuContent.RemoveClass('mainmenu__menu__anim');
                this.openMenuMode();
            });
            $.RegisterForUnhandledEvent('HidePauseMenu', () => {
                this.closePages();
                this.deleteMenus();
                this.menuContent.RemoveClass('mainmenu__menu__t-prop');
                this.menuContent.AddClass('mainmenu__menu__anim');
            });
            $.RegisterForUnhandledEvent('MainMenuOpenNestedPage', this.navigateToPage.bind(this));
            $.RegisterForUnhandledEvent('MainMenuSetPageLines', this.onMenuSetPageLines.bind(this));
            $.RegisterForUnhandledEvent('MainMenuCloseAllPages', this.closePages.bind(this));
            $.RegisterEventHandler('Cancelled', $.GetContextPanel(), () => {
                if (GameInterfaceAPI.GetGameUIState() === GameUIState.PAUSEMENU) {
                    if (this.pages.length > 0)
                        this.navigateBack();
                    else
                        $.DispatchEvent('MainMenuResumeGame');
                }
                else {
                    this.navigateBack();
                }
            });
            $.RegisterForUnhandledEvent('MainMenuSetLogo', (logo) => {
                if (logo && logo.length > 0) {
                    if (logo === 'file://{images}/logo.svg') {
                        if (WorkshopAPI.IsWorkshopToolsMode()) {
                            logo = 'file://{images}/logo_sdk.svg';
                        }
                        else if (Math.random() < 0.001) {
                            logo = 'file://{images}/the_objectively_better_logo.png';
                        }
                    }
                    if (logo !== this.currentLogo) {
                        this.logo.style.animation = 'FadeIn 0.2s ease-out 0s 1 normal forwards';
                        const kfs = this.logo.CreateCopyOfCSSKeyframes('FadeIn');
                        this.logo.UpdateCurrentAnimationKeyframes(kfs);
                    }
                    this.logo.SetImage(logo);
                    this.currentLogo = logo;
                }
                else {
                    this.logo.style.animation = 'FadeOut 0.2s ease-out 0s 1 normal forwards';
                    const kfs = this.logo.CreateCopyOfCSSKeyframes('FadeOut');
                    this.logo.UpdateCurrentAnimationKeyframes(kfs);
                    this.currentLogo = '';
                }
            });
            $.RegisterForUnhandledEvent('MainMenuSetLogoSize', (size) => {
                switch (size) {
                    default:
                        $.Warning(`Cannot determine logo size! Was given: '${size}'`);
                    case CampaignLogoSizePreset.STANDARD:
                        this.logo.style.height = '130px';
                        break;
                    case CampaignLogoSizePreset.LARGE:
                        this.logo.style.height = '240px';
                        break;
                }
            });
            $.RegisterForUnhandledEvent('MainMenuShowFeaturedOverlay', (image) => {
                this.featuredOverlayImg.style.animation = 'FeaturedOverlayOut 0.01s linear 0s 1 normal forwards';
                this.featuredOverlayImg.SetImage(image);
                this.featuredOverlayImg.style.animation = 'FeaturedOverlayIn 0.25s ease-in-out 0s 1 normal forwards';
            });
            $.RegisterForUnhandledEvent('MainMenuHideFeaturedOverlay', () => {
                this.featuredOverlayImg.style.animation = 'FeaturedOverlayOut 0.25s ease-in-out 0s 1 normal forwards';
            });
            $.RegisterConVarChangeListener('cc_panorama_entry_margin', (value) => {
                $.DispatchEvent('ReloadCCSettings');
            });
            $.RegisterConVarChangeListener('cc_panorama_font_size', (value) => {
                $.DispatchEvent('ReloadCCSettings');
            });
            $.RegisterConVarChangeListener('cc_panorama_bg_opacity', (value) => {
                $.DispatchEvent('ReloadCCSettings');
            });
            $.RegisterForUnhandledEvent('MainMenuSetPauseBlur', (doBlur) => {
                if (doBlur) {
                    this.gradientBar.style.animation = 'FadeIn 0.1s linear 0s 1 normal forwards';
                    for (const grid of this.grids) {
                        grid.style.opacity = 0.25;
                    }
                    this.showPageBlur();
                }
                else {
                    this.gradientBar.style.animation = 'FadeOut 0.1s linear 0s 1 normal forwards';
                    for (const grid of this.grids) {
                        grid.style.opacity = 0;
                    }
                    this.hidePageBlur();
                }
            });
            $.RegisterForUnhandledEvent('MainMenuHideNav', (instant) => {
                if (instant) {
                    this.menuContent.visible = false;
                }
            });
            installImageFallbackHandler(this.logo);
            const registerCampaignSwitch = () => {
                $.RegisterForUnhandledEvent('PanoramaComponent_Campaign_OnActiveCampaignChanged', (campaign) => {
                    $.Msg(`MENU MANAGER: Campaign switch event recognized, changing to: ${campaign}`);
                    this.closePages();
                    if (campaign === null ||
                        !campaign.startsWith('auto_') ||
                        !campaign.startsWith('addon:p2ce_p2ws')) {
                        $.DispatchEvent('MainMenuSwitchFade', false, true);
                    }
                    this.deleteMenus();
                    this.openMenuMode();
                });
            };
            if (GameInterfaceAPI.GetSettingString('campaign_default').length === 0) {
                registerCampaignSwitch();
            }
            else {
                $.Schedule(0.1, () => {
                    registerCampaignSwitch();
                });
            }
            $.RegisterForUnhandledEvent('ChangeVersionInfoPosition', (position) => {
                switch (position) {
                    case 1:
                        this.versionInfo.style.align = 'left top';
                        break;
                    case 2:
                        this.versionInfo.style.align = 'right top';
                        break;
                    case 3:
                        this.versionInfo.style.align = 'left bottom';
                        break;
                    case 0:
                    default:
                        this.versionInfo.style.align = 'right bottom';
                        break;
                }
            });
            MenuAnimation.init();
            this.eventsRegistered = true;
        }
        this.loadingIndicator.visible = true;
        $.DispatchEvent('MainMenuSwitchFade', true, true);
        this.openMenuMode();
    }
    static updateFocus() {
        for (const child of this.menuNav.Children()) {
            if (child.enabled) {
                child.SetFocus();
                break;
            }
        }
    }
    static deleteMenus() {
        $.DispatchEvent('MainMenuModeRequestCleanup');
        this.menuNav.RemoveAndDeleteChildren();
        this.menuBackground.RemoveAndDeleteChildren();
        this.menuForeground.RemoveAndDeleteChildren();
    }
    static openMenuMode() {
        if (this.menuForeground.GetChildCount() > 0 || this.menuBackground.GetChildCount() > 0) {
            $.Warning('MENU MANAGER: Menus are still active. Deleting them.');
            this.deleteMenus();
        }
        this.menuContent.visible = true;
        $.GetContextPanel().RemoveClass('menutype__voting-portal2');
        $.GetContextPanel().RemoveClass('menutype__voting-p2ce');
        let p = undefined;
        switch (GameInterfaceAPI.GetGameUIState()) {
            case GameUIState.MAINMENU: {
                if (!CampaignAPI.IsCampaignActive()) {
                    p = $.CreatePanel('Panel', this.menuForeground, 'MenuMode_MainMenu');
                    p.LoadLayout('file://{resources}/layout/pages/main-menu/base-menu.xml', false, false);
                }
                else {
                    const p = $.CreatePanel('Panel', this.menuForeground, 'MenuMode_CampaignMenu');
                    p.LoadLayout('file://{resources}/layout/pages/main-menu/campaign-menu.xml', false, false);
                }
                break;
            }
            case GameUIState.PAUSEMENU: {
                let newApiPresent = false;
                try {
                    Portal2WorkshopAPI.GetNumMaps();
                    newApiPresent = true;
                }
                catch (error) { }
                if (newApiPresent && Portal2WorkshopAPI.IsRatingMap()) {
                    $.GetContextPanel().AddClass('menutype__voting-portal2');
                    p = $.CreatePanel('Panel', this.menuForeground, 'MenuMode_VotingMenuPortal2');
                    p.LoadLayout('file://{resources}/layout/pages/main-menu/voting-p2.xml', false, false);
                }
                else if (CampaignAPI.IsRatingCampaign()) {
                    $.GetContextPanel().AddClass('menutype__voting-p2ce');
                    p = $.CreatePanel('Panel', this.menuForeground, 'MenuMode_VotingMenuP2CE');
                    p.LoadLayout('file://{resources}/layout/pages/main-menu/voting-p2ce.xml', false, false);
                }
                else {
                    p = $.CreatePanel('Panel', this.menuForeground, 'MenuMode_PauseMenu');
                    p.LoadLayout('file://{resources}/layout/pages/main-menu/pause-menu.xml', false, false);
                }
                break;
            }
            default:
                $.Warning("MENU MANAGER: Don't know which menu to open for this UI state! Doing nothing!");
                break;
        }
        if (p) {
            p.SetReadyForDisplay(true);
        }
    }
    static onMenuSetPageLines(headline, tagline) {
        this.pageHeadline.text = headline;
        this.pageTagline.text = tagline;
        if (this.pages.length > 0) {
            this.pages[this.pages.length - 1].setLines(headline, tagline);
        }
    }
    static flashPageLines() {
        this.pageHeadline.RemoveClass('mainmenu__page-controls__t-prop');
        this.pageTagline.RemoveClass('mainmenu__page-controls__t-prop');
        this.pageHeadline.AddClass('mainmenu__page-controls__flash');
        this.pageTagline.AddClass('mainmenu__page-controls__flash');
        $.Schedule(0.001, () => {
            this.pageHeadline.AddClass('mainmenu__page-controls__t-prop');
            this.pageTagline.AddClass('mainmenu__page-controls__t-prop');
            this.pageHeadline.RemoveClass('mainmenu__page-controls__flash');
            this.pageTagline.RemoveClass('mainmenu__page-controls__flash');
        });
    }
    static navigateToPage(tab, xmlName, invokerPanel) {
        if (this.pages.find((v) => {
            return v.name === tab;
        })) {
            $.Warning(`MENU MANAGER: Page '${tab}' already exists, rejecting request to open the page.`);
            return;
        }
        if (this.pages.length > 0) {
            const priorPage = this.pages[this.pages.length - 1];
            if (priorPage.panel.IsValid()) {
                priorPage.panel.AddClass('mainmenu__page__back-anim');
            }
        }
        const newPanel = $.CreatePanel('Panel', this.pageInsert, tab);
        const newPage = new MenuPage(tab, newPanel);
        if (invokerPanel) {
            newPage.invokerPanel = invokerPanel;
        }
        else if (this.pages.length === 0) {
            for (const btn of this.menuNav.Children()) {
                if (btn.HasKeyFocus()) {
                    newPage.invokerPanel = btn;
                    break;
                }
            }
        }
        this.pages.push(newPage);
        newPanel.LoadLayout(`file://{resources}/layout/pages/${xmlName}.xml`, false, false);
        if (!newPanel.HasClass('mainmenu__page')) {
            newPanel.AddClass('mainmenu__page');
        }
        newPanel.RegisterForReadyEvents(true);
        newPanel.AddClass('mainmenu__page__anim');
        newPanel.SetFocus();
        stripDevTagsFromLabels(newPanel);
        setExperimentalFeatures(newPanel);
        if (this.pages.length === 1) {
            this.showPage();
        }
        else {
            this.flashPageLines();
        }
    }
    static showPageBlur() {
        this.pageBlur.AddClass('anim-menu-page-blur');
        this.pageBlur.RemoveClass('anim-menu-page-blur-reverse');
    }
    static hidePageBlur() {
        this.pageBlur.AddClass('anim-menu-page-blur-reverse');
        this.pageBlur.RemoveClass('anim-menu-page-blur');
    }
    static showPage() {
        this.controls.AddClass('mainmenu__nav__anim');
        this.page.hittest = true;
        this.page.hittestchildren = true;
        this.pageHeadline.AddClass('mainmenu__page-controls__anim');
        this.pageTagline.AddClass('mainmenu__page-controls__anim');
        this.pageActions.AddClass('mainmenu__page-controls__anim');
        this.gradientBar.AddClass('mainmenu__gradient-bar__anim');
        this.page.AddClass('mainmenu__normal-page-container');
        this.page.RemoveClass('mainmenu__wide-page-container');
        this.pageBg.style.animation = 'FadeOut 0.2s ease-out 0s 1 reverse forwards';
        this.menuForeground.style.animation = 'FadeOut 0.1s linear 0s 1 normal forwards';
        this.showPageBlur();
    }
    static hidePage() {
        this.controls.RemoveClass('mainmenu__nav__anim');
        this.pageHeadline.RemoveClass('mainmenu__page-controls__anim');
        this.pageTagline.RemoveClass('mainmenu__page-controls__anim');
        this.pageActions.RemoveClass('mainmenu__page-controls__anim');
        this.page.hittest = false;
        this.page.hittestchildren = false;
        this.gradientBar.RemoveClass('mainmenu__gradient-bar__anim');
        this.pageBg.style.animation = 'FadeOut 0.2s ease-out 0s 1 normal forwards';
        this.menuForeground.style.animation = 'FadeIn 0.25s linear 0s 1 normal forwards';
        this.hidePageBlur();
    }
    static reversePageAnim(panel) {
        $.RegisterEventHandler('PropertyTransitionEnd', panel, (panelName, propertyName) => {
            if (panel.id === panelName && propertyName === 'transform') {
                if (panel.IsTransparent()) {
                    panel.DeleteAsync(0);
                }
            }
        });
        panel.RemoveClass('mainmenu__page__anim');
    }
    static navigateBack() {
        if (this.pages.length === 0)
            return;
        const currentPage = this.pages.pop();
        let noResetFocus = false;
        if (currentPage) {
            $.DispatchEvent('MainMenuPagePreClose', currentPage.name);
            if (currentPage.name === 'Settings')
                $.DispatchEvent('SettingsSave');
            if (currentPage.panel.IsValid())
                this.reversePageAnim(currentPage.panel);
            if (currentPage.invokerPanel &&
                currentPage.invokerPanel.IsValid() &&
                currentPage.invokerPanel.visible &&
                currentPage.invokerPanel.enabled) {
                noResetFocus = true;
                currentPage.invokerPanel.SetFocus();
                $.Msg(`MENU MANAGER: Setting focus to ${currentPage.invokerPanel.id}`);
            }
        }
        if (this.pages.length > 0) {
            const nowPage = this.pages[this.pages.length - 1];
            if (!nowPage.panel.IsValid())
                return;
            if ((nowPage === null || nowPage === void 0 ? void 0 : nowPage.headline) && (nowPage === null || nowPage === void 0 ? void 0 : nowPage.tagline)) {
                this.pageHeadline.text = nowPage.headline;
                this.pageTagline.text = nowPage.tagline;
            }
            nowPage.panel.RemoveClass('mainmenu__page__back-anim');
            this.flashPageLines();
            if (!currentPage || !currentPage.invokerPanel)
                nowPage.panel.SetFocus();
            if (currentPage === null || currentPage === void 0 ? void 0 : currentPage.panel.IsValid()) {
                $.DispatchEvent('MainMenuPageClosed', currentPage ? currentPage.panel.id : undefined, nowPage.panel.id);
            }
        }
        else {
            this.hidePage();
            $.DispatchEvent('MainMenuFullBackNav');
            if (!noResetFocus)
                $.DispatchEvent('MainMenuSetFocus');
            if (currentPage === null || currentPage === void 0 ? void 0 : currentPage.panel.IsValid()) {
                $.DispatchEvent('MainMenuPageClosed', currentPage ? currentPage.panel.id : undefined, undefined);
            }
        }
    }
    static closePages() {
        while (this.pages.length > 0) {
            this.navigateBack();
        }
    }
    static onMenuFocused() {
        const c = this.menuNav.Children();
        if (c.length > 0) {
            c[0].SetFocus();
        }
    }
}
_a = MenuManager;
MenuManager.menuNav = $('#MenuNav');
MenuManager.menuBackground = $('#MenuModeBackgroundLayer');
MenuManager.menuForeground = $('#MenuModeForegroundLayer');
MenuManager.page = $('#PageWrap');
MenuManager.pageBg = $('#PageBg');
MenuManager.pageHeadline = $('#PageHeadline');
MenuManager.pageTagline = $('#PageTagline');
MenuManager.pageInsert = $('#PageInsert');
MenuManager.pageActions = $('#PageActions');
MenuManager.gradientBar = $('#GradientBar');
MenuManager.controls = $('#MenuRootControls');
MenuManager.logo = $('#GameFullLogo');
MenuManager.loadingIndicator = $('#LoadingIndicator');
MenuManager.menuContent = $('#MenuMainContent');
MenuManager.pageBlur = $('#PageBlur');
MenuManager.grids = [$('#GridTexture1'), $('#GridTexture2')];
MenuManager.featuredOverlayImg = $('#MainMenuFeaturedOverlay');
MenuManager.versionInfo = $('#VersionInfo');
MenuManager.pages = [];
MenuManager.isLoaded = false;
MenuManager.eventsRegistered = false;
MenuManager.currentLogo = 'file://{images}/logo.svg';
(() => {
    $.RegisterForUnhandledEvent('LayoutReloaded', () => {
        _a.closePages();
        _a.deleteMenus();
        _a.isLoaded = false;
        _a.onLoaded();
        $.Schedule(0.1, () => {
            $.DispatchEvent('MainMenuSwitchReverse', true);
        });
    });
})();
;
