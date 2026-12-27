
'use strict';
class BaseMenu {
    static onLoad() {
        for (const btn of this.buttons) {
            $.DispatchEvent('MainMenuAddButton', btn);
        }
        $.RegisterForUnhandledEvent('MainBackgroundLoaded', () => {
            this.showPrereleaseWarning();
            if (GameStateAPI.IsPlaytest())
                this.showPlaytestConsentPopup();
        });
        $.RegisterForUnhandledEvent('MapUnloaded', () => {
            this.stopMusic();
            $.DispatchEvent('MainMenuHideBackgroundMovie', false);
        });
        $.RegisterForUnhandledEvent('MainMenuModeRequestCleanup', () => {
            this.stopMusic();
            $.DispatchEvent('MainMenuHideBackgroundMovie', false);
        });
        $.RegisterForUnhandledEvent('MainMenuAnimatedSwitch', (c) => {
            GameInterfaceAPI.ConsoleCommand('disconnect');
            $.Schedule(0.01, () => {
                $.DispatchEvent('MainMenuSwitchFade', true, true);
                $.Schedule(0.01, () => {
                    $.Msg('BASE MENU: Switching campaign');
                    if (!CampaignAPI.SetActiveCampaign(c)) {
                        $.Warning(`BASE MENU: Failed to set campaign to ${c}!!!!`);
                    }
                });
            });
        });
        $.DispatchEvent('MainMenuSetLogo', 'file://{images}/logo.svg');
        $.DispatchEvent('MainMenuSetLogoSize', CampaignLogoSizePreset.STANDARD);
        const p = $.CreatePanel('Panel', $.GetContextPanel(), 'MenuBackgroundLayer');
        p.SetReadyForDisplay(false);
        p.LoadLayoutSnippet('MenuBackgroundLayer');
        $.DispatchEvent('MainMenuAddBgPanel', p);
        $.DispatchEvent('MainMenuAddBgPanel', this.movie1);
        $.DispatchEvent('MainMenuAddBgPanel', this.movie2);
        const logo = p.FindChildTraverse('ContinueSaveLogo');
        if (logo) {
            this.continueLogo = logo;
        }
        else {
            throw new Error('ContinueSaveLogo could not be found.');
        }
        this.setContinueDetails();
        this.loadBackground();
        $.DispatchEvent('MainMenuSwitchReverse', false);
        const music = `UIPanorama.Music.P2CE.Menu${Math.floor(Math.random() * 8) + 1}`;
        this.music = $.PlaySoundEvent(music);
    }
    static updateBgProgress() {
        if (this.bgMapProgressBar.value >= this.bgMapProgressBar.max) {
            this.loadBackground();
            return;
        }
        this.bgMapProgressBar.value += 0.1;
        this.progressSchedule = $.Schedule(0.1, this.updateBgProgress.bind(this));
    }
    static switchMovieBackgrounds(src) {
        const movie1Visible = this.movie1.visible;
        const activeMovie = movie1Visible ? this.movie1 : this.movie2;
        const nextMovie = movie1Visible ? this.movie2 : this.movie1;
        nextMovie.SetMovie(src);
        activeMovie.style.animation = 'FadeOut 1.5s ease-out 0s 1 normal forwards';
        $.Schedule(1.6, () => {
            activeMovie.visible = false;
            activeMovie.Stop();
        });
        nextMovie.visible = true;
        nextMovie.Play();
        nextMovie.style.animation = 'FadeIn 1.5s ease-out 0s 1 normal forwards';
    }
    static stopMusic() {
        if (this.music)
            $.StopSoundEvent(this.music);
        this.music = undefined;
    }
    static setContinueDetails() {
        var _d, _e;
        this.continueBtnEnabled = false;
        this.continueBtnVisible = false;
        this.continueBox.visible = false;
        $.DispatchEvent('MainMenuSetButtonProps', this.continueBtn, {
            enabled: this.continueBtnEnabled,
            visible: this.continueBtnVisible
        });
        const saves = GameSavesAPI.GetGameSaves().sort((a, b) => Number(b.fileTime) - Number(a.fileTime));
        this.savCampaign = undefined;
        this.savChapter = undefined;
        if (saves.length === 0) {
            return;
        }
        let savCampaign;
        for (const save of saves) {
            savCampaign = (_d = CampaignAPI.FindCampaign(save.mapGroup)) !== null && _d !== void 0 ? _d : undefined;
            if (!savCampaign || isSingleWsCampaign(savCampaign) || isP2WS(savCampaign)) {
                continue;
            }
            else {
                this.latestSave = save;
                break;
            }
        }
        if (!savCampaign || !this.latestSave) {
            return;
        }
        const savChapter = this.latestSave.chapter < savCampaign.campaign.chapters.length
            ? savCampaign.campaign.chapters[this.latestSave.chapter]
            : undefined;
        if (!savChapter) {
            return;
        }
        this.continueImg.SetImage(this.latestSave.screenshotPath);
        const meta = (_e = CampaignAPI.GetCampaignMeta(`${savCampaign.bucket.id}/${savCampaign.campaign.id}`)) !== null && _e !== void 0 ? _e : new Map();
        if (meta.size === 0) {
            $.Warning('BASE MENU: Meta is invalid!');
        }
        this.continueLogo.SetImage(`${getCampaignAssetPath(savCampaign)}${meta.get(CampaignMeta.SQUARE_LOGO)}`);
        const continueText = $.Localize(savCampaign.campaign.title);
        const date = new Date(Number(this.latestSave.fileTime));
        const chapterName = $.Localize(savChapter.title);
        this.continueBoxText.text = `${chapterName.replace('\n', ': ')}\n${convertTime(date, false)}`;
        this.continueBtnEnabled = true;
        this.continueBtnVisible = true;
        $.DispatchEvent('MainMenuSetButtonProps', this.continueBtn, {
            taglineText: continueText,
            enabled: this.continueBtnEnabled,
            visible: this.continueBtnVisible
        });
        this.savCampaign = savCampaign;
        this.savChapter = savChapter;
    }
    static loadBackground() {
        if (this.addonSelection === -1) {
            this.addonSelection = Math.floor(Math.random() * this.featuredAddons.length);
        }
        else {
            this.addonSelection++;
            if (this.addonSelection >= this.featuredAddons.length)
                this.addonSelection = 0;
        }
        const selectedAddon = this.featuredAddons[this.addonSelection];
        const hasAddonLink = selectedAddon.addonLink !== undefined && selectedAddon.addonLink.length > 0;
        this.bgAddonButton.enabled = hasAddonLink;
        this.bgAddonButton.SetPanelEvent('onactivate', () => {
            if (!selectedAddon.addonLink || selectedAddon.addonLink.length === 0)
                return;
            SteamOverlayAPI.OpenURLModal(selectedAddon.addonLink);
        });
        this.bgAddonButton.SetPanelEvent('onmouseover', () => {
            if (this.progressSchedule) {
                $.CancelScheduled(this.progressSchedule);
                this.progressSchedule = undefined;
            }
            if (!selectedAddon.addonLink || selectedAddon.addonLink.length === 0)
                return;
            UiToolkitAPI.ShowTextTooltipOnPanel(this.bgAddonButton, $.Localize('#MainMenu_Addons_ViewOnWS'));
        });
        this.bgAddonButton.SetPanelEvent('onmouseout', () => {
            this.progressSchedule = $.Schedule(0.1, this.updateBgProgress.bind(this));
            UiToolkitAPI.HideTextTooltip();
        });
        this.bgMapDetailsLabel.SetDialogVariable('addonName', selectedAddon.addonName);
        this.bgMapDetailsLabel.SetDialogVariable('authorName', selectedAddon.author.name);
        this.bgMapDetailsLabel.text = $.Localize('#MainMenu_Home_BackgroundCredit', this.bgMapDetailsLabel);
        this.bgMapAuthorImg.SetImage(`file://{images}/menu/featured/author_${selectedAddon.author.name}.png`);
        $.DispatchEvent('MainMenuHideBackgroundMovie', false);
        $.DispatchEvent('MainMenuHideBackgroundImage', true);
        if (!selectedAddon.map || selectedAddon.map.length === 0) {
            $.DispatchEvent('MainMenuSetBackgroundImage', getRandomFallbackImage());
            return;
        }
        if (selectedAddon.mapVideo) {
            this.switchMovieBackgrounds(`file://{videos}/menu/featured/p2ce_background_${selectedAddon.map}.webm`);
        }
        else {
            $.DispatchEvent('MainMenuShowBackgroundImage', `file://{images}/menu/featured/p2ce_background_${selectedAddon.map}.png`, true);
        }
        this.bgMapProgressBar.value = this.bgMapProgressBar.min;
        this.updateBgProgress();
        $.RegisterForUnhandledEvent('MapLoaded', (map, bg) => {
            if (bg) {
                $.Msg('BASE MENU: Background map load detected. Turning off background image/movie.');
                $.DispatchEvent('MainMenuHideBackgroundImage', true);
                $.DispatchEvent('MainMenuHideBackgroundMovie', false);
            }
        });
        $.DispatchEvent('MainBackgroundLoaded');
    }
    static loadLiveBg() {
        $.DispatchEvent('MainMenuSetLoadingIndicatorVisibility', true);
        $.DispatchEvent('MainMenuShowBackgroundImage', undefined, false);
        if (this.bgMapLoad === undefined) {
            this.bgMapLoad = GameInterfaceAPI.RegisterGameEventHandler('map_load_failed', (mapName, isBackgroundMap) => {
                if (!isBackgroundMap || mapName !== `maps\\${this.featuredAddons[this.addonSelection].map}.bsp`)
                    return;
                $.Warning('!!!!! Could not load featured background map !!!!!');
                $.Schedule(0.001, () => {
                    $.DispatchEvent('MainMenuSwitchReverse', false);
                    $.DispatchEvent('MainBackgroundLoaded');
                });
            });
        }
        $.RegisterForUnhandledEvent('MapLoaded', (map, bg) => {
            if (bg && map === `maps\\${this.featuredAddons[this.addonSelection].map}.bsp`) {
                $.DispatchEvent('MainMenuHideBackgroundImage', false);
                $.DispatchEvent('MainMenuSwitchReverse', false);
                $.DispatchEvent('MainBackgroundLoaded');
            }
            else {
                $.Warning(`BASE MENU: Map loaded, but it failed to pass base bg map check. bgLevel = ${this.featuredAddons[this.addonSelection]}, map = ${map}, bg: ${bg}`);
            }
        });
        $.Schedule(0.1, () => {
            GameInterfaceAPI.ConsoleCommand('disconnect');
            GameInterfaceAPI.ConsoleCommand(`map_background "${this.featuredAddons[this.addonSelection].map}"`);
        });
    }
    static showPlaytestConsentPopup() {
        if (!DosaHandler.checkDosa('playtestConsent'))
            UiToolkitAPI.ShowCustomLayoutPopupParameters('', 'file://{resources}/layout/modals/popups/playtest-consent.xml', 'dosaKey=playtestConsent&dosaNameToken=Dosa_PlaytestConsent&cancelAllowed=false');
    }
    static showPrereleaseWarning() {
        if (!DosaHandler.checkDosa('prereleaseAck'))
            UiToolkitAPI.ShowCustomLayoutPopupParameters('', 'file://{resources}/layout/modals/popups/prerelease-warn-dialog.xml', 'dosaKey=prereleaseAck&dosaNameToken=Dosa_PrereleaseAck&cancelAllowed=false');
    }
    static hideContinueDetails() {
        if (!this.isContinueActive)
            return;
        this.isContinueActive = false;
        if (!this.continueBox.IsValid())
            return;
        $.DispatchEvent('MainMenuSetLogo', 'file://{images}/logo.svg');
        $.DispatchEvent('MainMenuSetLogoSize', CampaignLogoSizePreset.STANDARD);
        this.continueBox.visible = false;
        this.continueLogo.RemoveClass('mainmenu__square-logo__anim');
    }
}
_b = BaseMenu;
BaseMenu.buttons = [
    {
        id: 'DevBtn',
        headline: '#MainMenu_Navigation_Developer',
        tagline: '#MainMenu_Navigation_Developer_Tagline',
        dev: true,
        activated: () => {
            $.DispatchEvent('MainMenuOpenNestedPage', 'Dev', 'main-menu/dev/developer', undefined);
        },
        focused: () => {
            _b.hideContinueDetails();
        }
    },
    {
        id: 'PlayBtn',
        headline: '#MainMenu_Navigation_Play',
        tagline: '#MainMenu_Navigation_Play_Tagline',
        activated: () => {
            $.DispatchEvent('MainMenuOpenNestedPage', 'Play', 'main-menu/play/play-menu', undefined);
        },
        focused: () => {
            _b.hideContinueDetails();
        }
    },
    {
        id: 'CampaignContinueBtn',
        headline: '#MainMenu_Campaigns_MM_Resume',
        tagline: '[PH] ????',
        activated: () => {
            const c = _b.savCampaign;
            const id = `${c.bucket.id}/${c.campaign.id}`;
            $.DispatchEvent('LoadingScreenClearLastMap');
            CampaignAPI.ContinueCampaign(id);
        },
        hovered: () => {
            var _d, _e;
            if (_b.isContinueActive)
                return;
            if (!_b.continueBtnEnabled)
                return;
            if (!_b.savCampaign)
                return;
            if (!_b.savChapter)
                return;
            if (!_b.continueBox.IsValid())
                return;
            _b.isContinueActive = true;
            const meta = (_d = CampaignAPI.GetCampaignMeta(`${_b.savCampaign.bucket.id}/${_b.savCampaign.campaign.id}`)) !== null && _d !== void 0 ? _d : new Map();
            if (meta.size === 0) {
                $.Warning('BASE MENU: Meta is invalid!');
            }
            const logoPath = meta.get(CampaignMeta.FULL_LOGO);
            if (logoPath !== undefined) {
                $.DispatchEvent('MainMenuSetLogo', `${getCampaignAssetPath(_b.savCampaign)}${logoPath}`);
                const s = (_e = meta.get(CampaignMeta.LOGO_HEIGHT)) !== null && _e !== void 0 ? _e : CampaignLogoSizePreset.STANDARD;
                $.DispatchEvent('MainMenuSetLogoSize', s);
            }
            else if (!isBucketSingleWsCampaign(_b.savCampaign.bucket)) {
                $.DispatchEvent('MainMenuSetLogo', '');
            }
            _b.continueLogo.AddClass('mainmenu__square-logo__anim');
            _b.continueBox.visible = true;
        },
        unhovered: () => {
            _b.hideContinueDetails();
        },
        additionalClasses: 'mainmenu__nav__btn__no-gradient',
        focusIsHover: true
    },
    {
        id: 'AddonsBtn',
        headline: '#MainMenu_Navigation_Addons',
        tagline: '#MainMenu_Navigation_Addons_Tagline',
        activated: () => {
            $.DispatchEvent('MainMenuOpenNestedPage', 'Content', 'main-menu/addons', undefined);
        },
        focused: () => {
            _b.hideContinueDetails();
        }
    },
    {
        id: 'SettingsKeyboardBtn',
        headline: '#MainMenu_Navigation_Options',
        tagline: '#MainMenu_Navigation_Options_Tagline',
        activated: () => {
            $.DispatchEvent('MainMenuOpenNestedPage', 'Settings', 'main-menu/settings/settings', undefined);
        },
        focused: () => {
            _b.hideContinueDetails();
        }
    },
    {
        id: 'QuitBtn',
        headline: '#MainMenu_Navigation_QuitGame',
        tagline: '#MainMenu_Navigation_QuitGame_Tagline',
        activated: () => {
            UiToolkitAPI.ShowGenericPopupTwoOptionsBgStyle($.Localize('#Action_Quit'), $.Localize('#Action_Quit_Message'), 'warning-popup', $.Localize('#Action_Quit'), () => {
                GameInterfaceAPI.ConsoleCommand('quit');
            }, $.Localize('#Common_Return'), () => { }, 'blur');
        },
        focused: () => {
            _b.hideContinueDetails();
        }
    }
];
BaseMenu.savCampaign = undefined;
BaseMenu.savChapter = undefined;
BaseMenu.isContinueActive = false;
BaseMenu.continueBtnEnabled = false;
BaseMenu.continueBtnVisible = false;
BaseMenu.continueBtn = 'CampaignContinueBtn';
BaseMenu.continueBox = $('#ContinueBox');
BaseMenu.continueBoxText = $('#ContinueSaveTagline');
BaseMenu.continueImg = $('#ContinueSaveThumb');
BaseMenu.bgMapLoad = undefined;
BaseMenu.progressSchedule = undefined;
BaseMenu.bgAddonButton = $('#BgCredit');
BaseMenu.bgMapDetailsLabel = $('#BgMapDetails');
BaseMenu.bgMapAuthorImg = $('#BgAvatar');
BaseMenu.bgMapProgressBar = $('#BgProgressBar');
BaseMenu.movie1 = $('#BaseMenuBackgroundMovie1');
BaseMenu.movie2 = $('#BaseMenuBackgroundMovie2');
BaseMenu.addonSelection = -1;
BaseMenu.featuredAddons = [
    {
        map: 'p1_enhanced',
        mapVideo: true,
        addonName: 'Portal 1: Enhanced',
        addonLink: 'https://steamcommunity.com/sharedfiles/filedetails/?id=3709638047',
        author: {
            name: 'Crazy',
            steamID: '76561198041637425'
        }
    },
    {
        map: 'cat_in_the_box',
        mapVideo: true,
        addonName: 'Cat in the Box',
        addonLink: 'https://steamcommunity.com/sharedfiles/filedetails/?id=3717616848',
        author: {
            name: 'kris',
            steamID: '76561197988301106'
        }
    },
    {
        map: 'goo_and_ball',
        mapVideo: true,
        addonName: 'Goo and Ball',
        addonLink: 'https://steamcommunity.com/sharedfiles/filedetails/?id=3845060008',
        author: {
            name: 'ToxicPoison',
            steamID: '76561198288708747'
        }
    },
    {
        map: 'laser_intro',
        mapVideo: true,
        addonName: 'Laser Intro Clean Style',
        addonLink: undefined,
        author: {
            name: 'pivotman319',
            steamID: '76561198167479229'
        }
    },
];
BaseMenu.music = undefined;
;
