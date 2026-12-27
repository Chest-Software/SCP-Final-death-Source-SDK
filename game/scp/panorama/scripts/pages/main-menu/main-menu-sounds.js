
'use strict';
$.RegisterForUnhandledEvent('PopulateLoadingScreen', () => playMapLoadMusic());
$.RegisterForUnhandledEvent('MapLoaded', () => stopMapLoadMusic());
function playMapLoadMusic() {
    $.PlaySoundEvent('UIPanorama.P2CE.MenuFocus');
    $.PlaySoundEvent('UIPanorama.Music.P2CE.Menu3_LOAD');
}
function stopMapLoadMusic() {
    $.PlaySoundEvent('UIPanorama.Music.StopAll');
    $.PlaySoundEvent('UIPanorama.P2CE.MenuAccept');
}
;
