// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Only the compatibility API is built into VGUI. Menu modules live in the mod.
const fs = require('node:fs');
const path = require('node:path');
const ts = require('typescript');
const sass = require('sass');
const postcss = require('postcss');
const {DOMParser} = require('@xmldom/xmldom');
const sdk = path.resolve(__dirname, '../../../..');
const source = require.main === module && process.argv[2] ? path.resolve(process.argv[2]) : path.join(sdk, 'game/scp/panorama');
const entry = 'layout/pages/main-menu/main-menu.xml';
const base = 'layout/pages/main-menu/base-menu.xml';
const pages = 'layout/pages/main-menu/';
// These layouts use host data instead of Strata settings, Workshop or save APIs.
const hostLayouts = new Set(['settings/settings','addons','play/singleplayer/saves-list'].map(n=>pages+n+'.xml'));
const popup = 'layout/modals/popups/generic.xml';
const read = name => fs.readFileSync(path.join(source, name), 'utf8');
const elements = el => Array.from(el.childNodes).filter(n => n.nodeType === 1);
const attributes = el => Object.fromEntries(Array.from(el.attributes, a => [a.name, a.value]));
const tree = el => [el.tagName, attributes(el), elements(el).map(tree)];

function build(get = read) {
    const layouts = {}, scripts = new Set(), sheets = new Set(), handlers = new Set();
    const clickHandlers = new Set();
    for (const name of [entry, base, pages+'pause-menu.xml', pages+'play/play-menu.xml',popup,...hostLayouts]) {
        const xml = new DOMParser().parseFromString(get(name), 'application/xml');
        const layout = layouts[name] = {snippets:{}};
        for (const panel of Array.from(xml.getElementsByTagName('*'))) {
            const code=panel.getAttribute('onactivate');
            if (code && /^(PlayMenu\.\w+|MenuManager\.navigateBack)\(\)$/.test(code)) clickHandlers.add(code);
        }
        for (const el of elements(xml.documentElement)) {
            if (el.tagName === 'scripts' || el.tagName === 'styles') {
                for (const inc of elements(el)) {
                    if (hostLayouts.has(name) && el.tagName==='scripts') continue;
                    const src = inc.getAttribute('src').replace('file://{resources}/','').replace('file://{scripts}/','scripts/');
                    if (!/^(scripts|styles)\/[\w/-]+\.(ts|scss)$/.test(src)) throw Error(src);
                    (el.tagName === 'scripts' ? scripts : sheets).add(src);
                }
            } else if (el.tagName === 'snippets') {
                for (const part of elements(el)) layout.snippets[part.getAttribute('name')] = elements(part).map(tree);
            } else {
                layout.root = tree(el);
                const load = el.getAttribute('onload');
                if (load && !/^\w+\.\w+\(\)$/.test(load)) throw Error(load);
                if (load && !hostLayouts.has(name)) handlers.add(load);
            }
        }
    }
    const localization = Object.fromEntries(Array.from(get('localization/panorama_english.txt')
        .matchAll(/^\s*"([^"]+)"\s+"([^"]*)"/gm), m=>['#'+m[1],m[2]]));
    const strings = Object.fromEntries(Object.entries(localization).filter(([k])=>/^#(MainMenu_|Action_|Common_|Settings_(Audio$|Video$|Interface$|Customization$|Input_Title$))/.test(k)));
    const callbacks = set => [...set].map(h=>`${JSON.stringify(h)}:()=>${h}`).join(',');
    const host = transpile(['runtime.ts','pages.ts'].map(n=>fs.readFileSync(path.join(__dirname,n),'utf8')).join('\n'));
    const program = `const layouts=${JSON.stringify(layouts)}, strings=${JSON.stringify(strings)};\n` +
        `\nconst initHandlers={${callbacks(handlers)}}, clickHandlers={${callbacks(clickHandlers)}};\n` +
        [...scripts].map(name=>`\n;__sourceui_module__("${name.slice(0,-3)}.js");\n${get(name)}`).join('\n') +
        `\n;__sourceui_module__("scripts/sourceui/start.js");\nstartMenu(${JSON.stringify(entry)});`;
    // Transpile together so helper names for static fields are unique across includes.
    const parts = transpile(program).split(/^__sourceui_module__\("([^"]+)"\);$/m);
    if (parts.length !== 2*scripts.size+3) throw Error('Invalid module boundaries');
    const modules = new Map([['scripts/sourceui/layouts.js',parts[0]]]);
    for(let i=1;i<parts.length;i+=2) modules.set(parts[i],parts[i+1]);
    const css = [...sheets].map(s=>sass.compile(path.join(source,s),{logger:sass.Logger.silent}).css).join('\n');
    return {host,modules,js:[host,...modules.values()].join('\n;\n'),css:menuStyles(css)};
}
function transpile(program) {
    const compiled = ts.transpileModule(program, {
        compilerOptions:{target:ts.ScriptTarget.ES2015, module:ts.ModuleKind.None, removeComments:true},
        reportDiagnostics:true
    });
    if (compiled.diagnostics.length) throw Error(compiled.diagnostics[0].messageText);
    return compiled.outputText;
}

// Select menu rules from the global Sass entry point (which also contains all HUDs).
function menuStyles(css) {
    const out = [];
    postcss.parse(css).walkRules(rule=>{
        if (rule.parent.type !== 'root') return;
        const selectors = rule.selectors.filter(s=>/\.mainmenu(__|\b)|\.MainMenuRootPanel|^\.(play-menu__|generic-popup__|settings-nav__item|addons__entry|card__details)|^\.(flow-down|flow-right|vertical-align-center|full)$/.test(s))
            .map(s=>s.replaceAll(':not(:disabled)','').replaceAll('.InputController ','.InputKeyboard '));
        if (!selectors.length) return;
        const props = [];
        rule.walkDecls(d=>{
            if (!/^(width|height|min-width|min-height|max-width|max-height|flow-children|padding(-\w+)?|horizontal-align|vertical-align|color|font-size|font-weight|background-color|visibility|opacity|text-align)$/.test(d.prop)) return;
            // Keep text readable with VGUI font metrics at the 1280x720 reference size.
            const scale = d.prop === 'font-size' ? 1 : 720/1080;
            const val = d.value.replace(/(-?[\d.]+)px/g,(_,n)=>`${Math.round(n*100*scale)/100}dp`)
                .replace(/^gradient\(linear, 0% 0%, 100% 0%, from\(([^)]+)\), to\((.+)\)\)$/,'linear-gradient(to right, $1, $2)');
            props.push(`${d.prop}:${val}`);
        });
        if (props.length) out.push(`${selectors.join(',')}{${props.join(';')}}`);
    });
    out.push(fs.readFileSync(path.join(__dirname,'host.css'),'utf8'));
    return out.join('\n');
}

function emit(data) {
    // Separate literals stay below MSVC's per-string size limit.
    return data.replace(/[^\x00-\x7f]/g,c=>'\\u'+c.charCodeAt(0).toString(16).padStart(4,'0'))
        .match(/[\s\S]{1,4000}/g).map(part=>JSON.stringify(part)+',').join('\n');
}
if (require.main === module) {
    const {host,modules,css} = build();
    const output = source;
    function write(name,text) {
        const file=path.join(output,name);
        fs.mkdirSync(path.dirname(file),{recursive:true});
        fs.writeFileSync(file,text);
    }
    for(const [name,code] of modules) write(name,code);
    write('styles/sourceui.css',css);
    write('scripts/sourceui/menu.txt',[...modules.keys()].join('\n')+'\n');
    const dest = path.join(sdk,'src/vgui2/vgui_controls/DocumentP2CE.generated.inl');
    const header=`// Generated SourceUI compatibility API only. Game scripts are loaded from MOD.\n`+
        `static const char* const panoramaAPI[]={\n${emit(host)}\n};\n`;
    if(!fs.existsSync(dest) || fs.readFileSync(dest,'utf8')!==header) fs.writeFileSync(dest,header);
    console.log('Wrote',modules.size,'modules to',output);
}
module.exports={build,read,entry,base};
// ---> Chest-Software
