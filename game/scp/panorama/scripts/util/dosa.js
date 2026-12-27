
'use strict';
const PS_OJBECT_KEY = 'dosa';
class DosaHandler {
    static addDosa(key, nameToken) {
        const dosas = __classPrivateFieldGet(this, _c, "m", _DosaHandler_getPSObject).call(this);
        dosas[key] = nameToken;
        __classPrivateFieldGet(this, _c, "m", _DosaHandler_setPSObject).call(this, dosas);
    }
    static removeDosa(key) {
        const dosas = __classPrivateFieldGet(this, _c, "m", _DosaHandler_getPSObject).call(this);
        if (dosas[key]) {
            delete dosas[key];
            __classPrivateFieldGet(this, _c, "m", _DosaHandler_setPSObject).call(this, dosas);
            return true;
        }
        return false;
    }
    static checkDosa(key) {
        const dosas = __classPrivateFieldGet(this, _c, "m", _DosaHandler_getPSObject).call(this);
        return !!dosas[key];
    }
    static getAll() {
        return Object.entries(__classPrivateFieldGet(this, _c, "m", _DosaHandler_getPSObject).call(this)).map(([key, nameToken]) => [key, nameToken]);
    }
    static getNameToken(key) {
        const dosas = __classPrivateFieldGet(this, _c, "m", _DosaHandler_getPSObject).call(this);
        return dosas === null || dosas === void 0 ? void 0 : dosas[key];
    }
    static handleDosaCheckbox(panel, key, nameToken) {
        var _d;
        key !== null && key !== void 0 ? key : (key = panel.GetAttributeString('dosaKey', ''));
        nameToken !== null && nameToken !== void 0 ? nameToken : (nameToken = panel.GetAttributeString('dosaNameToken', ''));
        if (!key || !nameToken)
            throw new Error(`Missing key or nameToken values for DosaHandler: ${{ key, nameToken }}`);
        if (((_d = panel.FindChildTraverse('DontShowAgainCheckbox')) === null || _d === void 0 ? void 0 : _d.checked) && key) {
            this.addDosa(key, nameToken);
            return true;
        }
        return false;
    }
    static handleDosaButton(panel, key, nameToken) {
        key !== null && key !== void 0 ? key : (key = panel.GetAttributeString('dosaKey', ''));
        nameToken !== null && nameToken !== void 0 ? nameToken : (nameToken = panel.GetAttributeString('dosaNameToken', ''));
        if (!key || !nameToken)
            throw new Error(`Missing key or nameToken values for DosaHandler: ${{ key, nameToken }}`);
        if (key) {
            this.addDosa(key, nameToken);
            return true;
        }
        return false;
    }
}
_c = DosaHandler, _DosaHandler_getPSObject = function _DosaHandler_getPSObject() {
    var _d;
    return (_d = $.persistentStorage.getItem(PS_OJBECT_KEY)) !== null && _d !== void 0 ? _d : {};
}, _DosaHandler_setPSObject = function _DosaHandler_setPSObject(obj) {
    return $.persistentStorage.setItem(PS_OJBECT_KEY, obj);
};
class DosaPopup {
    static onSubmit(dosaKey, dosaNameToken) {
        DosaHandler.handleDosaCheckbox($.GetContextPanel(), dosaKey, dosaNameToken);
        UiToolkitAPI.CloseAllVisiblePopups();
    }
    static onButtonClick(dosaKey, dosaNameToken) {
        DosaHandler.handleDosaButton($.GetContextPanel(), dosaKey, dosaNameToken);
        UiToolkitAPI.CloseAllVisiblePopups();
    }
}
;
