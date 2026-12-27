
'use strict';
class MenuAnimation {
    static init() {
        $.RegisterForUnhandledEvent('MainMenuSetLoadingIndicatorVisibility', (visible) => {
            this.loadingIndicator.visible = visible;
        });
        $.RegisterForUnhandledEvent('MainMenuSwitchFade', this.switchFade.bind(this));
        $.RegisterForUnhandledEvent('MainMenuSwitchReverse', this.switchReverse.bind(this));
        $.RegisterForUnhandledEvent('MainMenuSetBackgroundImage', (img) => {
            this.imgBg.SetImage(img);
        });
        $.RegisterForUnhandledEvent('MainMenuShowBackgroundImage', this.showBgImg.bind(this));
        $.RegisterForUnhandledEvent('MainMenuHideBackgroundImage', this.hideBgImg.bind(this));
        $.RegisterEventHandler('ImageFailedLoad', this.imgBg, () => {
            this.imgBg.SetImage(getRandomFallbackImage());
        });
        $.RegisterForUnhandledEvent('MainMenuShowBackgroundMovie', (src, fadeIn = false) => {
            this.movie.SetMovie(src);
            this.movie.Play();
            this.movie.visible = true;
            if (fadeIn)
                this.movie.style.animation = 'FadeIn 0.5s ease-out 0s 1 normal forwards';
        });
        $.RegisterForUnhandledEvent('MainMenuHideBackgroundMovie', (fadeOut = false) => {
            if (fadeOut) {
                this.movie.style.animation = 'FadeOut 1.5s ease-out 0s 1 normal forwards';
            }
            else {
                this.movie.visible = false;
                this.movie.Stop();
            }
        });
        this.movie.visible = false;
        this.loadingIndicator.visible = false;
    }
    static showBgImg(img, instant) {
        if (img) {
            this.imgBg.SetImage(img);
        }
        if (instant) {
            this.imgBg.style.animation = 'FadeOut 0.01s ease-out 0s 1 reverse forwards';
        }
        else {
            this.imgBg.style.animation = 'FadeOut 0.5s ease-out 0s 1 reverse forwards';
        }
    }
    static hideBgImg(instant) {
        if (instant) {
            this.imgBg.style.animation = 'FadeOut 0.01s linear 0s 1 normal forwards';
        }
        else {
            this.imgBg.style.animation = 'FadeOut 2.0s ease-out 0s 1 normal forwards';
        }
    }
    static switchFade(instantFade, instantMenu) {
        if (this.isBlurred)
            return;
        $('#MenuNav').enabled = false;
        this.switchBlur.RemoveClass('anim-main-menu-switch-reverse');
        this.menuForeground.hittestchildren = false;
        this.menuForeground.enabled = false;
        if (instantMenu) {
            this.menuContent.style.animation = 'FadeOut 0.01s ease-in-out 0s 1 normal forwards';
            this.menuForeground.style.animation = 'FadeOut 0.01s ease-in-out 0s 1 normal forwards';
        }
        else {
            this.menuContent.style.animation = 'FadeOut 0.5s ease-in-out 0s 1 normal forwards';
            this.menuForeground.style.animation = 'FadeOut 0.5s ease-in-out 0s 1 normal forwards';
        }
        if (instantFade) {
            this.switchBlur.AddClass('anim-main-menu-blur');
        }
        else {
            this.switchBlur.AddClass('anim-main-menu-switch');
        }
        this.isBlurred = true;
    }
    static switchReverse() {
        this.loadingIndicator.visible = false;
        if (!this.isBlurred)
            return;
        $('#MenuNav').enabled = true;
        this.menuForeground.hittestchildren = true;
        this.menuForeground.enabled = true;
        this.menuContent.style.animation = 'FadeIn 0.5s ease-in-out 0s 1 normal forwards';
        this.menuForeground.style.animation = 'FadeIn 0.5s ease-in-out 0s 1 normal forwards';
        this.switchBlur.RemoveClass('anim-main-menu-blur');
        this.switchBlur.RemoveClass('anim-main-menu-switch');
        this.switchBlur.AddClass('anim-main-menu-switch-reverse');
        this.pageInsert.RemoveAndDeleteChildren();
        this.isBlurred = false;
    }
}
MenuAnimation.movie = $('#MainMenuMovie');
MenuAnimation.imgBg = $('#MainMenuBackground');
MenuAnimation.menuContent = $('#MenuMainContent');
MenuAnimation.menuForeground = $('#MenuModeForegroundLayer');
MenuAnimation.switchBlur = $('#SwitcherBlur');
MenuAnimation.pageInsert = $('#PageInsert');
MenuAnimation.loadingIndicator = $('#LoadingIndicator');
MenuAnimation.isBlurred = false;
;
